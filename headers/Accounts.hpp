#pragma once
#include "Protocol.hpp"
#include <mutex>

// В users.db хранятся только логины и солёные хеши Argon2id.
class Accounts {
    std::mutex mutex;

  public:
    std::string authenticate(const Packet &request);
};
