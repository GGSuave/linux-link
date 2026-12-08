#include <QApplication>
#include <QFileInfo>
#include <QLocale>
#include <QTranslator>
#include <QTimer>
#include <algorithm>
#include <functional>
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
    // Inglês no código; português e espanhol conforme o idioma do sistema.
    QTranslator translator;
    if (translator.load(QLocale(), "linuxlink", "_", ":/i18n")) app.installTranslator(&translator);
    QQuickStyle::setStyle("Basic");
    app.setWindowIcon(QIcon::fromTheme("linuxlink", QIcon::fromTheme("phone")));

    // "--send arquivos…" vem do menu de contexto do gerenciador de arquivos.
    QStringList toSend;
    if (const int i = app.arguments().indexOf("--send"); i >= 0)
        for (const QString &a : app.arguments().mid(i + 1)) toSend << QFileInfo(a).absoluteFilePath();

    // Instância única: se já existe uma, passa o pedido para ela e sai.
    const QString sockName = "linuxlink-ui";
    {
        QLocalSocket probe;
        probe.connectToServer(sockName);
        if (probe.waitForConnected(300)) {
            probe.write(toSend.isEmpty() ? QByteArray("show") : "send\n" + toSend.join(QChar(0)).toUtf8());
            probe.waitForBytesWritten(1000);
            probe.disconnectFromServer();
            return 0;
        }
    }
    QLocalServer::removeServer(sockName);
    QLocalServer single;
    single.listen(sockName);
    const bool minimized = app.arguments().contains("--minimized") || !toSend.isEmpty();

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
    menu.addAction(QCoreApplication::translate("main", "Open LinuxLink"), win, [win] { win->show(); win->raise(); win->requestActivate(); });
    menu.addAction(QCoreApplication::translate("main", "Quit"), &app, &QApplication::quit);
    tray.setContextMenu(&menu);
    tray.setToolTip("LinuxLink");
    QObject::connect(&tray, &QSystemTrayIcon::activated, win, [win](auto r) {
        if (r == QSystemTrayIcon::Trigger) { win->isVisible() ? win->hide() : win->show(); }
    });
    tray.show();
    QObject::connect(&backend, &Backend::showWindowRequested, win, [win] { win->show(); win->raise(); win->requestActivate(); });

    // Se o app acabou de abrir, o aparelho ainda está reconectando: espera um pouco.
    std::function<void(QStringList, int)> sendFromMenu = [&](const QStringList &paths, int tries) {
        const auto devices = backend.devices();
        const bool ready = std::any_of(devices.begin(), devices.end(), [&](const QVariant &v) {
            const QVariantMap d = v.toMap();
            return d["online"].toBool() && (backend.scope().isEmpty() || d["id"].toString() == backend.scope());
        });
        if (!ready) {
            if (tries > 0) QTimer::singleShot(1000, &app, [&sendFromMenu, paths, tries] { sendFromMenu(paths, tries - 1); });
            else tray.showMessage("LinuxLink", QCoreApplication::translate("main", "No device connected: nothing was sent"));
            return;
        }
        QList<QUrl> urls;
        for (const QString &p : paths) urls << QUrl::fromLocalFile(p);
        backend.sendFiles(urls);
        tray.showMessage("LinuxLink", paths.size() == 1 ? QCoreApplication::translate("main", "Sending %1").arg(QFileInfo(paths.first()).fileName())
                                                        : QCoreApplication::translate("main", "Sending %1 files").arg(paths.size()));
    };
    if (!toSend.isEmpty()) sendFromMenu(toSend, 20);

    QObject::connect(&single, &QLocalServer::newConnection, win, [&single, &sendFromMenu, win] {
        while (auto *c = single.nextPendingConnection()) {
            QObject::connect(c, &QLocalSocket::disconnected, win, [c, &sendFromMenu, win] {
                const QByteArray msg = c->readAll();
                c->deleteLater();
                if (msg.startsWith("send\n")) sendFromMenu(QString::fromUtf8(msg.mid(5)).split(QChar(0)), 5);
                else if (msg == "show") { win->show(); win->raise(); win->requestActivate(); }
            });
        }
    });
    if (!minimized) win->show();
    return app.exec();
}
