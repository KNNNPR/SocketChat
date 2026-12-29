#include "ChatWindow.hpp"
#include <QApplication>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QHostAddress>
#include <QSaveFile>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTime>

static QLabel *label(const QString &text, const char *style) {
    auto result = new QLabel(text);
    result->setObjectName(style);
    return result;
}

static QString explain(const std::string &code) {
    if (code == "NAME_TAKEN")
        return "Это имя уже занято. Войдите или выберите другое.";
    if (code == "ALREADY_ONLINE")
        return "Этот пользователь уже в сети.";
    if (code == "BAD_CREDENTIALS")
        return "Неверное имя или пароль.";
    if (code == "OFFLINE")
        return "Получатель вышел. Сообщение не доставлено.";
    if (code == "INVALID_MESSAGE")
        return "Проверьте длину сообщения или имя файла.";
    return "Не удалось выполнить запрос. Проверьте сервер.";
}

ChatWindow::ChatWindow(const QString &ip, int number, const QString &cert) {
    setWindowTitle("SocketChat");
    resize(920, 680);
    host->setText(ip);
    port->setRange(1, 65535);
    port->setValue(number);
    certificate->setText(cert);
    addWidget(loginPage());
    addWidget(chatPage());
    connect(&connection, &Connection::received, this, &ChatWindow::handle);
    connect(&connection, &Connection::closed, this, &ChatWindow::showLogin);
    login->setFocus();
}

QWidget *ChatWindow::loginPage() {
    auto page = new QWidget;
    auto layout = new QVBoxLayout(page);
    auto card = new QFrame;
    card->setObjectName("card");
    card->setFixedWidth(466);
    auto form = new QVBoxLayout(card);
    form->setContentsMargins(30, 26, 30, 24);
    form->setSpacing(10);
    auto header = new QHBoxLayout;
    auto icon = new QLabel;
    icon->setPixmap(qApp->windowIcon().pixmap(38, 38));
    header->addWidget(icon);
    header->addWidget(label("SocketChat", "heading"));
    header->addStretch();
    form->addLayout(header);
    form->addWidget(label("Подключение к чату в локальной сети", "muted"));
    form->addSpacing(8);

    auto address = new QGridLayout;
    address->addWidget(new QLabel("IP-адрес сервера"), 0, 0);
    address->addWidget(new QLabel("Порт"), 0, 1);
    address->addWidget(host, 1, 0);
    address->addWidget(port, 1, 1);
    address->setColumnStretch(0, 1);
    port->setButtonSymbols(QAbstractSpinBox::NoButtons);
    port->setMinimumWidth(110);
    form->addLayout(address);
    form->addWidget(new QLabel("Сертификат сервера"));
    auto browse = new QPushButton("Выбрать");
    auto row = new QHBoxLayout;
    row->addWidget(certificate, 1);
    row->addWidget(browse);
    form->addLayout(row);
    connect(browse, &QPushButton::clicked, this, [this] {
        auto path =
            QFileDialog::getOpenFileName(this, "Сертификат сервера", {}, "TLS (*.crt *.pem)");
        if (!path.isEmpty())
            certificate->setText(path);
    });

    login->setMaxLength(24);
    login->setPlaceholderText("Латинские буквы, цифры, дефис или _");
    password->setEchoMode(QLineEdit::Password);
    password->setPlaceholderText("От 8 до 128 байт");
    password->setMaxLength(128);
    form->addWidget(new QLabel("Имя пользователя"));
    form->addWidget(login);
    form->addWidget(new QLabel("Пароль"));
    form->addWidget(password);
    error->setObjectName("error");
    error->setMinimumHeight(22);
    error->setWordWrap(true);
    form->addWidget(error);
    enter->setObjectName("primary");
    form->addWidget(enter);
    form->addWidget(signup);
    layout->addWidget(card, 0, Qt::AlignCenter);
    connect(enter, &QPushButton::clicked, this, [this] { authenticate(false); });
    connect(signup, &QPushButton::clicked, this, [this] { authenticate(true); });
    connect(password, &QLineEdit::returnPressed, enter, &QPushButton::click);
    return page;
}

QWidget *ChatWindow::chatPage() {
    auto page = new QWidget;
    auto layout = new QHBoxLayout(page);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);
    auto side = new QFrame;
    side->setObjectName("panel");
    side->setFixedWidth(236);
    auto nav = new QVBoxLayout(side);
    nav->setContentsMargins(14, 20, 14, 14);
    nav->setSpacing(14);
    auto brand = new QHBoxLayout;
    auto icon = new QLabel;
    icon->setPixmap(qApp->windowIcon().pixmap(32, 32));
    brand->addWidget(icon);
    brand->addWidget(label("SocketChat", "heading"));
    brand->addStretch();
    nav->addLayout(brand);
    identity->setStyleSheet("color:#10725b; font-weight:600");
    nav->addWidget(identity);
    nav->addWidget(label("Чаты и участники", "muted"));
    nav->addWidget(rooms, 1);
    auto logout = new QPushButton("Выйти из чата");
    nav->addWidget(logout);
    layout->addWidget(side);

    auto panel = new QFrame;
    panel->setObjectName("panel");
    auto body = new QVBoxLayout(panel);
    body->setContentsMargins(22, 20, 22, 18);
    body->setSpacing(9);
    auto top = new QHBoxLayout;
    title->setObjectName("heading");
    top->addWidget(title, 1);
    colors->setChecked(true);
    top->addWidget(colors);
    body->addLayout(top);
    subtitle->setObjectName("muted");
    body->addWidget(subtitle);
    history->setOpenLinks(false);
    history->setOpenExternalLinks(false);
    body->addWidget(history, 1);
    status->setObjectName("error");
    status->setWordWrap(true);
    body->addWidget(status);
    input->setPlaceholderText("Написать сообщение…");
    input->setMaxLength(MaxText);
    send->setObjectName("primary");
    auto composer = new QHBoxLayout;
    composer->addWidget(attach);
    composer->addWidget(input, 1);
    composer->addWidget(send);
    body->addLayout(composer);
    layout->addWidget(panel, 1);

    connect(logout, &QPushButton::clicked, this, [this] { connection.close(); });
    connect(colors, &QCheckBox::toggled, this, &ChatWindow::render);
    connect(rooms, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        if (!item)
            return;
        target = item->data(Qt::UserRole).toString();
        unread.remove(target);
        item->setText(item->data(Qt::UserRole + 1).toString());
        input->clear();
        status->clear();
        render();
        history->verticalScrollBar()->setValue(history->verticalScrollBar()->maximum());
        input->setFocus();
    });
    connect(send, &QPushButton::clicked, this, &ChatWindow::sendText);
    connect(input, &QLineEdit::returnPressed, this, &ChatWindow::sendText);
    connect(attach, &QPushButton::clicked, this, &ChatWindow::sendFile);
    connect(history, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme() == "attachment")
            saveFile(url.path().toInt());
    });
    return page;
}

void ChatWindow::authenticate(bool registration) {
    auto user = login->text().trimmed().toStdString();
    auto secret = password->text().toStdString();
    if (QHostAddress(host->text().trimmed()).protocol() != QAbstractSocket::IPv4Protocol)
        return error->setText("Введите IPv4-адрес сервера.");
    if (!validUser(user))
        return error->setText("Имя от 1 до 24 символов. Допустимы A–Z, a–z, 0–9, _ и -.");
    if (secret.size() < 8 || secret.size() > 128)
        return error->setText("Пароль должен занимать от 8 до 128 байт UTF-8.");
    enter->setEnabled(false);
    signup->setEnabled(false);
    error->setText("Подключение…");
    password->clear();
    connection.open(host->text().trimmed(), port->value(), certificate->text(),
                    {registration ? "REGISTER" : "LOGIN", user, "", "", secret});
}

void ChatWindow::showLogin(const QString &reason) {
    setWindowTitle("SocketChat");
    me.clear();
    target.clear();
    messages.clear();
    files.clear();
    unread.clear();
    online.clear();
    rooms->clear();
    history->clear();
    input->clear();
    status->clear();
    setCurrentIndex(0);
    enter->setEnabled(true);
    signup->setEnabled(true);
    error->setText(reason);
    password->setFocus();
}

void ChatWindow::handle(const Packet &p) {
    if (p.type == "ERROR") {
        if (me.isEmpty())
            connection.close(explain(p.data));
        else
            status->setText(explain(p.data));
        return;
    }
    if (p.type == "WELCOME") {
        me = QString::fromStdString(p.from);
        identity->setText("●  " + me);
        setWindowTitle(me + " · SocketChat");
        setCurrentIndex(1);
        input->setFocus();
        return;
    }
    if (p.type == "USERS") {
        online = QString::fromStdString(p.data).split('\n', Qt::SkipEmptyParts);
        updateRooms();
        render();
        return;
    }
    if (p.type != "TEXT" && p.type != "FILE")
        return;
    auto sender = QString::fromStdString(p.from);
    auto chat = QString::fromStdString(p.to);
    if (!chat.isEmpty() && sender != me)
        chat = sender;
    Message msg{sender, QTime::currentTime().toString("HH:mm"), {}};
    if (p.type == "FILE") {
        if (!validFilename(p.filename) || p.data.size() > MaxFile)
            return;
        msg.fileId = ++lastFile;
        msg.text = QString::fromStdString(p.filename);
        msg.size = p.data.size();
        files.insert(msg.fileId, new QByteArray(p.data.data(), msg.size), msg.size + 1);
    } else {
        msg.text = QString::fromStdString(p.data);
    }
    auto &list = messages[chat];
    list.append(msg);
    if (list.size() > 200)
        list.removeFirst();
    if (chat == target)
        render();
    else {
        ++unread[chat];
        updateRooms();
    }
}

void ChatWindow::updateRooms() {
    // Пустой адрес означает общий чат. История личного диалога остаётся после выхода собеседника.
    QSignalBlocker block(rooms);
    rooms->clear();
    QStringList names = online;
    names.removeAll(me);
    for (const auto &name : messages.keys())
        if (!name.isEmpty() && !names.contains(name))
            names.append(name);
    names.prepend(QString());
    for (const auto &name : names) {
        QString text = name.isEmpty() ? "#  Общий чат" : name;
        if (!name.isEmpty() && !online.contains(name))
            text += " · вышел";
        auto item = new QListWidgetItem(text, rooms);
        item->setData(Qt::UserRole, name);
        item->setData(Qt::UserRole + 1, text);
        if (unread.value(name))
            item->setText(text + QString("  (%1)").arg(unread[name]));
        if (name == target)
            rooms->setCurrentItem(item);
    }
}

void ChatWindow::render() {
    bool group = target.isEmpty();
    bool enabled = group || online.contains(target);
    title->setText(group ? "Общий чат" : target);
    subtitle->setText(group ? QString("В сети: %1  ·  TLS").arg(online.size())
                            : (enabled ? "Личная переписка  ·  TLS" : "Пользователь не в сети"));
    for (QWidget *widget : QList<QWidget *>{input, attach, send})
        widget->setEnabled(enabled);
    const auto &list = messages[target];
    QString html;
    if (list.empty())
        html = "<p style='color:#63748e'>Здесь пока нет сообщений. Напишите первым.</p>";
    static const QStringList palette{"#2759bb", "#00765d", "#9b3d19",
                                     "#7732ac", "#ba2860", "#176f90"};
    QMap<QString, QString> authors;
    for (const auto &msg : list) {
        if (!authors.contains(msg.sender))
            authors.insert(msg.sender, palette[authors.size() % palette.size()]);
        const auto color = colors->isChecked() ? authors.value(msg.sender) : "#203450";
        QString text = msg.text.toHtmlEscaped();
        if (msg.fileId) {
            if (files.contains(msg.fileId))
                text = "<a href='attachment:" + QString::number(msg.fileId) + "'>Сохранить · " +
                       text + "</a>";
            else
                text += " (файл больше не в памяти)";
            text += "  ·  " + QString::number(msg.size) + " Б";
        }
        html += "<p style='margin:10px 0 16px 0'><b style='color:" + color + "'>" +
                msg.sender.toHtmlEscaped() + (msg.sender == me ? " (вы)" : "") +
                "</b> &nbsp; <span style='color:#65758a;font-size:12px'>" + msg.time +
                "</span><br><span style='white-space:pre-wrap'>" + text + "</span></p>";
    }
    auto bar = history->verticalScrollBar();
    int old = bar->value();
    bool end = old >= bar->maximum() - 3;
    history->setHtml(html);
    bar->setValue(end ? bar->maximum() : old);
}

void ChatWindow::sendText() {
    const auto text = input->text().trimmed().toStdString();
    if (text.empty())
        return;
    if (text.size() > MaxText)
        return status->setText("Максимум 4096 байт на сообщение.");
    if (!connection.send({"TEXT", "", target.toStdString(), "", text}))
        return status->setText("Не удалось отправить. Повторите позже.");
    input->clear();
    status->clear();
    input->setFocus();
}

void ChatWindow::sendFile() {
    auto path = QFileDialog::getOpenFileName(this, "Отправить файл до 5 МиБ");
    if (path.isEmpty() || me.isEmpty())
        return;
    QFile file(path);
    auto name = QFileInfo(path).fileName().toStdString();
    if (!validFilename(name) || !file.open(QIODevice::ReadOnly))
        return status->setText("Не удалось открыть файл. Проверьте имя и права.");
    auto data = file.read(MaxFile + 1);
    if (file.error() != QFileDevice::NoError)
        return status->setText("Ошибка чтения файла.");
    if (data.size() > qint64(MaxFile))
        return status->setText("Размер файла превышает 5 МиБ.");
    if (!connection.send({"FILE", "", target.toStdString(), name, data.toStdString()}))
        return status->setText("Не удалось отправить файл. Повторите позже.");
    status->clear();
}

void ChatWindow::saveFile(int id) {
    auto cached = files.object(id);
    if (!cached)
        return status->setText("Файл больше не в памяти.");
    const auto data = *cached;
    for (const auto &msg : messages.value(target)) {
        if (msg.fileId != id)
            continue;
        auto path = QFileDialog::getSaveFileName(this, "Сохранить файл", msg.text);
        if (path.isEmpty())
            return;
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
            return status->setText("Не удалось сохранить файл.");
        status->clear();
        return;
    }
}
