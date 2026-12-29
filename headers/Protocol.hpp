#pragma once
#include <cstdint>
#include <string>
#include <string_view>

constexpr std::size_t MaxFile = 5 * 1024 * 1024;
constexpr std::size_t MaxText = 4096;
constexpr std::size_t MaxPacket = MaxFile + 512;

// После четырёх табуляций идут произвольные байты, включая нули.
struct Packet {
    std::string type, from, to, filename, data;
};

std::string encode(const Packet &packet);
uint32_t packetSize(const char *header);
Packet decode(std::string_view payload);
bool validUser(const std::string &name);
bool validFilename(const std::string &name);
