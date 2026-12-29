#include "Connection.hpp"
#include <QFile>
#include <QSslConfiguration>

Connection::Connection() {
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] { close("Сервер не ответил за 15 секунд."); });
}

void Connection::open(const QString &host, quint16 port, const QString &certificate,
                      const Packet &request) {
    QFile file(certificate);
    if (!file.open(QIODevice::ReadOnly)) {
        emit closed("Не удалось открыть сертификат сервера.");
        return;
    }
    const QSslCertificate trusted(&file);
    if (trusted.isNull() || !QSslSocket::supportsSsl()) {
        emit closed("Проверьте сертификат и поддержку TLS в Qt.");
        return;
    }
    socket = new QSslSocket(this);
    auto config = socket->sslConfiguration();
    config.setCaCertificates({trusted});
    config.setProtocol(QSsl::TlsV1_2OrLater);
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);
    socket->setSslConfiguration(config);
    socket->setReadBufferSize(MaxPacket + 4);
    // Пароль уходит только после проверки цепочки, имени и самого сертификата.
    connect(
        socket, &QSslSocket::encrypted, this,
        [this, trusted, request]() {
            if (socket->peerCertificate() != trusted) {
                close("Сертификат сервера не совпадает с выбранным.");
                return;
            }
            send(request);
        },
        Qt::SingleShotConnection);
    connect(socket, &QSslSocket::readyRead, this, &Connection::readAvailable);
    connect(socket, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError code) {
        if (code == QAbstractSocket::SslHandshakeFailedError)
            close("Ошибка TLS. Проверьте сертификат сервера.");
        else if (code == QAbstractSocket::RemoteHostClosedError)
            close("Сервер закрыл соединение.");
        else
            close("Не удалось подключиться. Проверьте IP-адрес и порт.");
    });
    connect(socket, &QSslSocket::disconnected, this,
            [this] { close("Связь с сервером потеряна."); });
    timeout.start(15000);
    socket->connectToHostEncrypted(host, port, "socketchat.local");
}

bool Connection::send(const Packet &packet) {
    if (!socket || !socket->isEncrypted() || socket->bytesToWrite() > qint64(2 * MaxPacket))
        return false;
    const auto frame = encode(packet);
    if (socket->write(frame.data(), frame.size()) != qint64(frame.size())) {
        close("Не удалось отправить данные.");
        return false;
    }
    return true;
}

void Connection::readAvailable() {
    buffer += socket->readAll();
    try {
        while (socket && buffer.size() >= 4) {
            const auto size = packetSize(buffer.constData());
            if (size < 4 || size > MaxPacket)
                throw std::runtime_error("Invalid size");
            if (buffer.size() < 4 + size)
                return;
            auto packet = decode(std::string_view(buffer.constData() + 4, size));
            buffer.remove(0, 4 + size);
            if (packet.type == "WELCOME")
                timeout.stop();
            emit received(packet);
        }
    } catch (const std::exception &) {
        close("Сервер прислал некорректный пакет.");
    }
}

void Connection::close(const QString &reason) {
    timeout.stop();
    if (socket) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        socket = nullptr;
    }
    buffer.clear();
    emit closed(reason);
}
