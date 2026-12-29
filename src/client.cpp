#include "ChatWindow.hpp"
#include <QApplication>
#include <QDir>
#include <QPainter>

static QIcon logo() {
    QPixmap image(64, 64);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#3257cc"));
    p.drawRoundedRect(image.rect(), 16, 16);
    p.setBrush(Qt::white);
    p.drawRoundedRect(11, 14, 42, 31, 10, 10);
    p.drawPolygon(QPolygon{{18, 38}, {18, 53}, {32, 42}});
    p.setBrush(QColor("#3257cc"));
    for (int x : {22, 32, 42})
        p.drawEllipse(QPoint(x, 30), 3, 3);
    return QIcon(image);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setWindowIcon(logo());
    app.setStyle("Fusion");
    app.setStyleSheet(R"(
        QWidget { color:#1b2c4c; font-size:14px; font-family:"DejaVu Sans"; }
        QStackedWidget { background:#f0f4fb; }
        #card, #panel { background:white; border:1px solid #dce4ef; border-radius:14px; }
        #heading { font-size:23px; font-weight:700; }
        #muted { color:#536681; font-size:13px; }
        #error { color:#a0332c; font-size:13px; }
        QLineEdit,QSpinBox { background:#f8faff; border:1px solid #cad6e7; border-radius:7px;
                             padding:9px; selection-background-color:#335ad3; }
        QLineEdit:focus,QSpinBox:focus { border:1px solid #365dd1; }
        QPushButton { background:#edf2ff; color:#274bb4; padding:10px 15px; border:0;
                      border-radius:7px; font-weight:600; }
        QPushButton:hover { background:#dfe8ff; }
        QPushButton#primary { color:white; background:#3257cc; }
        QPushButton#primary:hover { background:#2647b4; }
        QPushButton:disabled, QPushButton#primary:disabled { background:#e9edf4; color:#8593a8; }
        QListWidget,QTextBrowser { background:white; border:0; outline:0; }
        QListWidget::item { padding:12px 9px; border-radius:7px; }
        QListWidget::item:selected { background:#e8efff; color:#254abd; font-weight:600; }
        QListWidget::item:hover:!selected { background:#f4f6fb; }
        QCheckBox { color:#495e79; font-size:13px; }
        QToolTip { color:#1b2c4c; background:white; }
    )");
    auto args = app.arguments();
    ChatWindow window(args.value(1, "127.0.0.1"), args.value(2, "45454").toInt(),
                      args.value(3, QDir::current().filePath("data/server.crt")));
    window.show();
    return app.exec();
}
