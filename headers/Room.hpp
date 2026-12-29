#pragma once
#include "Protocol.hpp"
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>

// Сетевой поток клиента сам отправляет данные из своей очереди.
// Медленное соединение не задерживает запись другим участникам.
class Room {
    using Frame = std::shared_ptr<const std::string>;
    struct Peer {
        int fd;
        std::deque<Frame> pending;
        std::size_t bytes = 0;
    };
    std::map<std::string, Peer> online;
    std::ofstream log;
    std::mutex mutex;

    void enqueue(Peer &peer, const Frame &frame);
    void updateUsers();
    void record(const std::string &line);

  public:
    Room();
    bool join(const std::string &user, int fd);
    void leave(const std::string &user);
    void deliver(const std::string &sender, Packet &packet);
    Frame next(const std::string &user);
};
