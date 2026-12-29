#pragma once
#include "Protocol.hpp"
#include <QSslSocket>
#include <QTimer>

class Connection : public QObject {
    Q_OBJECT
  public:
    Connection();
    void open(const QString &host, quint16 port, const QString &certificate, const Packet &request);
    bool send(const Packet &packet);
    void close(const QString &reason = {});

  signals:
    void received(const Packet &packet);
    void closed(const QString &reason);

  private:
    QSslSocket *socket = nullptr;
    QTimer timeout;
    QByteArray buffer;
    void readAvailable();
};
