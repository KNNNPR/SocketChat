#include "Room.hpp"
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sys/socket.h>

Room::Room() : log("chat.log", std::ios::app) {
    if (!log)
        throw std::runtime_error("Cannot open chat.log");
}

void Room::record(const std::string &line) {
    auto now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    log << std::put_time(&local, "%Y-%m-%d %H:%M:%S") << ' ' << line << std::endl;
    if (!log)
        std::cerr << "Cannot write to chat.log\n";
}

void Room::enqueue(Peer &peer, const Frame &frame) {
    if (peer.bytes + frame->size() > 3 * MaxPacket || peer.pending.size() >= 256) {
        shutdown(peer.fd, SHUT_RDWR);
        return;
    }
    peer.pending.push_back(frame);
    peer.bytes += frame->size();
}

void Room::updateUsers() {
    std::string list;
    for (const auto &entry : online)
        list += entry.first + "\n";
    auto frame = std::make_shared<std::string>(encode({"USERS", "", "", "", list}));
    for (auto &entry : online)
        enqueue(entry.second, frame);
}

bool Room::join(const std::string &user, int fd) {
    std::lock_guard<std::mutex> guard(mutex);
    if (!online.emplace(user, Peer{fd, {}, 0}).second)
        return false;
    record("JOIN " + user);
    updateUsers();
    return true;
}

void Room::leave(const std::string &user) {
    std::lock_guard<std::mutex> guard(mutex);
    online.erase(user);
    record("LEAVE " + user);
    updateUsers();
}

Room::Frame Room::next(const std::string &user) {
    std::lock_guard<std::mutex> guard(mutex);
    auto &peer = online.at(user);
    if (peer.pending.empty())
        return {};
    auto frame = peer.pending.front();
    peer.pending.pop_front();
    peer.bytes -= frame->size();
    return frame;
}

void Room::deliver(const std::string &sender, Packet &p) {
    p.from = sender; // Отправителя определяет сервер по авторизованному соединению.
    const bool file = p.type == "FILE";
    bool valid = file ? validFilename(p.filename) && p.data.size() <= MaxFile
                      : p.type == "TEXT" && p.filename.empty() && !p.data.empty() &&
                            p.data.size() <= MaxText && p.data.find('\0') == std::string::npos;

    std::lock_guard<std::mutex> guard(mutex);
    auto &author = online.at(sender);
    if (!valid || (!p.to.empty() && !online.count(p.to))) {
        const auto error = valid ? "OFFLINE" : "INVALID_MESSAGE";
        enqueue(author, std::make_shared<std::string>(encode({"ERROR", "", "", "", error})));
        return;
    }

    auto frame = std::make_shared<std::string>(encode(p));
    if (p.to.empty()) {
        for (auto &entry : online)
            enqueue(entry.second, frame);
    } else {
        enqueue(author, frame);
        if (p.to != sender)
            enqueue(online.at(p.to), frame);
    }

    // В журнал попадает текст общего чата. Личная переписка и содержимое файлов не сохраняются.
    std::string event = p.type + " " + sender + " -> " + (p.to.empty() ? "ALL" : p.to);
    if (file)
        event += " " + std::to_string(p.data.size()) + " bytes";
    if (!file && p.to.empty()) {
        event += " ";
        for (unsigned char c : p.data)
            event += (c < 32 || c == 127) ? ' ' : c;
    }
    record(event);
}
