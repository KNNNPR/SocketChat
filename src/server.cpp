#include "Accounts.hpp"
#include "Room.hpp"
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <csignal>
#include <fcntl.h>
#include <filesystem>
#include <future>
#include <iostream>
#include <openssl/ssl.h>
#include <poll.h>
#include <sodium.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

static_assert(std::atomic<bool>::is_always_lock_free);
static std::atomic<bool> stopping{false};
static void stop(int) {
    stopping = true;
}

struct Socket {
    int fd;
    ~Socket() {
        if (fd >= 0)
            close(fd);
    }
};

// Даже один заголовок может прийти несколькими чтениями TCP.
static void readAll(SSL *tls, char *out, int size) {
    while (size > 0) {
        int n = SSL_read(tls, out, size);
        if (n <= 0)
            throw std::runtime_error("Connection closed while reading");
        out += n;
        size -= n;
    }
}

static Packet receive(SSL *tls, uint32_t limit = MaxPacket) {
    char header[4];
    readAll(tls, header, 4);
    const auto size = packetSize(header);
    if (size < 4 || size > limit)
        throw std::runtime_error("Invalid packet size");
    std::string body(size, '\0');
    readAll(tls, body.data(), size);
    auto packet = decode(body);
    if (packet.type == "LOGIN" || packet.type == "REGISTER")
        sodium_memzero(body.data(), body.size());
    return packet;
}

static void sendFrame(SSL *tls, const std::string &frame) {
    std::size_t sent = 0;
    while (sent < frame.size()) {
        int n = SSL_write(tls, frame.data() + sent, frame.size() - sent);
        if (n <= 0)
            throw std::runtime_error("Write failed");
        sent += n;
    }
}

static void serve(int fd, SSL_CTX *context, Accounts &accounts, Room &room) {
    Socket client{fd};
    timeval timeout{10, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    std::unique_ptr<SSL, decltype(&SSL_free)> tls(SSL_new(context), SSL_free);
    if (!tls || SSL_set_fd(tls.get(), fd) != 1 || SSL_accept(tls.get()) != 1)
        return;

    std::string user;
    try {
        auto request = receive(tls.get(), 512);
        auto error = accounts.authenticate(request);
        sodium_memzero(request.data.data(), request.data.size());
        if (error.empty() && !room.join(request.from, fd))
            error = "ALREADY_ONLINE";
        if (!error.empty()) {
            sendFrame(tls.get(), encode({"ERROR", "", "", "", error}));
            SSL_shutdown(tls.get());
            return;
        }

        user = request.from;
        sendFrame(tls.get(), encode({"WELCOME", user, "", "", ""}));
        while (!stopping) {
            // Только этот поток обращается к SSL своего клиента.
            while (auto frame = room.next(user))
                sendFrame(tls.get(), *frame);
            pollfd input{fd, POLLIN, 0};
            if (!SSL_pending(tls.get())) {
                int ready = poll(&input, 1, 50);
                if (ready == 0)
                    continue;
                if (ready < 0 || !(input.revents & POLLIN))
                    break;
            }
            auto message = receive(tls.get());
            room.deliver(user, message);
        }
    } catch (const std::exception &error) {
        if (!stopping && !SSL_get_shutdown(tls.get()))
            std::cerr << error.what() << '\n';
    }
    if (!user.empty())
        room.leave(user);
    SSL_shutdown(tls.get());
}

int main(int argc, char **argv) {
    if (argc > 4) {
        std::cerr << "Usage: chat-server [IPv4] [port] [data directory]\n";
        return 1;
    }
    umask(0077);
    std::signal(SIGPIPE, SIG_IGN);
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    try {
        const char *host = argc > 1 ? argv[1] : "127.0.0.1";
        std::string port = argc > 2 ? argv[2] : "45454";
        if (port.empty() || port.find_first_not_of("0123456789") != std::string::npos ||
            std::stoul(port) > 65535)
            throw std::runtime_error("Invalid port");
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(std::stoul(port));
        if (inet_pton(AF_INET, host, &address.sin_addr) != 1)
            throw std::runtime_error("Invalid IPv4 address");

        std::filesystem::current_path(argc > 3 ? argv[3] : "data");
        if (sodium_init() < 0)
            throw std::runtime_error("Cannot initialize libsodium");
        Socket database{open("users.db", O_CREAT | O_RDWR, 0600)};
        if (database.fd < 0 || flock(database.fd, LOCK_EX | LOCK_NB) < 0)
            throw std::runtime_error("Account file unavailable or already in use");

        std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> tls(SSL_CTX_new(TLS_server_method()),
                                                              SSL_CTX_free);
        if (!tls || !SSL_CTX_set_min_proto_version(tls.get(), TLS1_2_VERSION) ||
            SSL_CTX_use_certificate_file(tls.get(), "server.crt", SSL_FILETYPE_PEM) != 1 ||
            SSL_CTX_use_PrivateKey_file(tls.get(), "server.key", SSL_FILETYPE_PEM) != 1 ||
            SSL_CTX_check_private_key(tls.get()) != 1)
            throw std::runtime_error("Check server.crt and server.key");

        Socket listener{socket(AF_INET, SOCK_STREAM, 0)};
        if (listener.fd < 0)
            throw std::system_error(errno, std::generic_category(), "socket");
        int reuse = 1;
        setsockopt(listener.fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        auto *addr = reinterpret_cast<sockaddr *>(&address);
        if (bind(listener.fd, addr, sizeof(address)) < 0 || listen(listener.fd, 32) < 0)
            throw std::system_error(errno, std::generic_category(), "Cannot listen");
        socklen_t len = sizeof(address);
        getsockname(listener.fd, addr, &len);
        Accounts accounts;
        Room room;
        std::vector<std::future<void>> workers;
        std::cout << "Listening on " << host << ":" << ntohs(address.sin_port) << std::endl;
        while (!stopping) {
            pollfd input{listener.fd, POLLIN, 0};
            if (poll(&input, 1, 250) <= 0)
                continue;
            const int fd = accept(listener.fd, nullptr, nullptr);
            if (fd < 0)
                continue;
            workers.erase(std::remove_if(workers.begin(), workers.end(),
                                         [](auto &task) {
                                             return task.wait_for(std::chrono::seconds(0)) ==
                                                    std::future_status::ready;
                                         }),
                          workers.end());
            if (workers.size() >= 32) {
                close(fd);
                continue;
            }
            workers.emplace_back(std::async(std::launch::async, serve, fd, tls.get(),
                                            std::ref(accounts), std::ref(room)));
        }
        // Деструкторы future дождутся потоков до уничтожения комнаты и контекста TLS.
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
