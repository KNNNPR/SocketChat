#include "Protocol.hpp"
#include <arpa/inet.h>
#include <cstring>
#include <stdexcept>

std::string encode(const Packet &p) {
    auto body = p.type + '\t' + p.from + '\t' + p.to + '\t' + p.filename + '\t' + p.data;
    if (body.size() > MaxPacket)
        throw std::runtime_error("Packet too large");
    // TCP передаёт поток байтов. Длина в сетевом порядке задаёт границу пакета.
    const uint32_t length = htonl(body.size());
    return std::string(reinterpret_cast<const char *>(&length), 4) + body;
}

uint32_t packetSize(const char *header) {
    uint32_t size;
    std::memcpy(&size, header, 4);
    return ntohl(size);
}

Packet decode(std::string_view payload) {
    Packet p;
    for (auto *field : {&p.type, &p.from, &p.to, &p.filename}) {
        auto sep = payload.find('\t');
        if (sep == std::string_view::npos || sep > 255)
            throw std::runtime_error("Invalid packet header");
        *field = payload.substr(0, sep);
        payload.remove_prefix(sep + 1);
    }
    p.data = payload;
    return p;
}

bool validUser(const std::string &name) {
    return !name.empty() && name.size() <= 24 &&
           name.find_first_not_of(
               "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
               std::string::npos;
}

bool validFilename(const std::string &name) {
    if (name.empty() || name.size() > 200 || name == "." || name == "..")
        return false;
    for (unsigned char c : name)
        if (c < 32 || c == 127 || c == '/' || c == '\\')
            return false;
    return true;
}
