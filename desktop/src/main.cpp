#include <QApplication>
#include <QIcon>
#include <QMenu>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSystemTrayIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include "Backend.h"
#include "QrProvider.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("linuxlink");
    app.setApplicationDisplayName("LinuxLink");
    app.setDesktopFileName("linuxlink");
    app.setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle("Basic");
    app.setWindowIcon(QIcon::fromTheme("linuxlink", QIcon::fromTheme("phone")));

    // Instância única: se já existe uma, pede para ela mostrar a janela e sai.
    const QString sockName = "linuxlink-ui";
    {
        QLocalSocket probe;
        probe.connectToServer(sockName);
        if (probe.waitForConnected(300)) { probe.write("show"); probe.flush(); probe.waitForBytesWritten(300); return 0; }
    }
    QLocalServer::removeServer(sockName);
    QLocalServer single;
    single.listen(sockName);
    const bool minimized = app.arguments().contains("--minimized");

    Backend backend;
    if (!backend.start()) return 1;

    if (app.arguments().contains("--print-pairing")) {
        backend.startPairing();
        fprintf(stdout, "%s\n", backend.pairingUri().toUtf8().constData());
        fflush(stdout);
    }

    QQmlApplicationEngine engine;
    engine.addImageProvider("qr", new QrProvider);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.loadFromModule("LinuxLink", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());

    QSystemTrayIcon tray(QIcon::fromTheme("linuxlink", QIcon::fromTheme("phone")));
    QMenu menu;
    menu.addAction("Abrir LinuxLink", win, [win] { win->show(); win->raise(); win->requestActivate(); });
    menu.addAction("Sair", &app, &QApplication::quit);
    tray.setContextMenu(&menu);
    tray.setToolTip("LinuxLink");
    QObject::connect(&tray, &QSystemTrayIcon::activated, win, [win](auto r) {
        if (r == QSystemTrayIcon::Trigger) { win->isVisible() ? win->hide() : win->show(); }
    });
    tray.show();
    QObject::connect(&backend, &Backend::showWindowRequested, win, [win] { win->show(); win->raise(); win->requestActivate(); });
    QObject::connect(&single, &QLocalServer::newConnection, win, [&single, win] {
        while (auto *c = single.nextPendingConnection()) c->deleteLater();
        win->show(); win->raise(); win->requestActivate();
    });
    if (!minimized) win->show();
    return app.exec();
}
