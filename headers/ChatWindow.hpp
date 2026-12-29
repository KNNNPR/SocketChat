#pragma once
#include "Connection.hpp"
#include <QCache>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTextBrowser>

class ChatWindow : public QStackedWidget {
  public:
    ChatWindow(const QString &ip, int number, const QString &cert);

  private:
    struct Message {
        QString sender, time, text;
        int fileId = 0;
        int size = 0;
    };

    Connection connection;
    QLineEdit *host = new QLineEdit;
    QSpinBox *port = new QSpinBox;
    QLineEdit *certificate = new QLineEdit;
    QLineEdit *login = new QLineEdit;
    QLineEdit *password = new QLineEdit;
    QPushButton *enter = new QPushButton("Войти");
    QPushButton *signup = new QPushButton("Создать аккаунт");
    QLabel *error = new QLabel;
    QLabel *identity = new QLabel;
    QListWidget *rooms = new QListWidget;
    QLabel *title = new QLabel;
    QLabel *subtitle = new QLabel;
    QCheckBox *colors = new QCheckBox("Цветные имена");
    QTextBrowser *history = new QTextBrowser;
    QLineEdit *input = new QLineEdit;
    QPushButton *attach = new QPushButton("Файл");
    QPushButton *send = new QPushButton("Отправить");
    QLabel *status = new QLabel;

    QString me, target;
    QStringList online;
    QMap<QString, QList<Message>> messages;
    QMap<QString, int> unread;
    QCache<int, QByteArray> files{32 * 1024 * 1024};
    int lastFile = 0;

    QWidget *loginPage();
    QWidget *chatPage();
    void authenticate(bool registration);
    void handle(const Packet &packet);
    void showLogin(const QString &reason);
    void updateRooms();
    void render();
    void sendText();
    void sendFile();
    void saveFile(int id);
};
