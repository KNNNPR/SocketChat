#include "Accounts.hpp"
#include <fstream>
#include <sodium.h>

std::string Accounts::authenticate(const Packet &p) {
    if (p.type != "LOGIN" && p.type != "REGISTER")
        return "AUTH_REQUIRED";
    if (!validUser(p.from) || p.data.size() < 8 || p.data.size() > 128)
        return "BAD_CREDENTIALS";

    // Не даём двум потокам одновременно зарегистрировать одно имя.
    std::lock_guard<std::mutex> guard(mutex);
    std::ifstream input("users.db");
    if (!input)
        return "STORAGE";
    std::string name, hash;
    while (input >> name >> hash) {
        if (name != p.from)
            continue;
        if (p.type == "REGISTER")
            return "NAME_TAKEN";
        return crypto_pwhash_str_verify(hash.c_str(), p.data.data(), p.data.size()) == 0
                   ? ""
                   : "BAD_CREDENTIALS";
    }
    if (!input.eof())
        return "STORAGE";
    if (p.type == "LOGIN")
        return "BAD_CREDENTIALS";

    char encoded[crypto_pwhash_STRBYTES];
    if (crypto_pwhash_str(encoded, p.data.data(), p.data.size(), crypto_pwhash_OPSLIMIT_INTERACTIVE,
                          crypto_pwhash_MEMLIMIT_INTERACTIVE) != 0)
        return "STORAGE";
    std::ofstream output("users.db", std::ios::app);
    output << p.from << ' ' << encoded << std::endl;
    return output ? "" : "STORAGE";
}
