#pragma once
#include <QObject>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QVariantList>
#include <QWebSocketServer>
#include <QWebSocket>
#include <QDateTime>
#include <QFile>
#include <QUrl>
#include <QTimer>
#include <memory>
#include "VirtualInput.h"

class VirtualMonitor;
class MirrorReceiver;
class QVideoSink;

// Núcleo do LinuxLink no desktop: servidor WSS, pareamento, dispositivos,
// notificações (D-Bus) e área de transferência (Klipper/QClipboard).
// "scope" é o seletor de aparelhos da janela: vazio = todos.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString scope READ scope WRITE setScope NOTIFY scopeChanged)
    Q_PROPERTY(QVariantList notifications READ notifications NOTIFY notificationsChanged)
    Q_PROPERTY(QStringList mutedApps READ mutedApps NOTIFY mutedChanged)
    Q_PROPERTY(QString pairingUri READ pairingUri NOTIFY pairingChanged)
    Q_PROPERTY(QVariantList transfers READ transfers NOTIFY transfersChanged)
    Q_PROPERTY(QVariantList photos READ photos NOTIFY photosChanged)
    Q_PROPERTY(QVariantMap preview READ preview NOTIFY previewChanged)
    Q_PROPERTY(QVariantList threads READ threads NOTIFY threadsChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(QVariantList calls READ calls NOTIFY callsChanged)
    Q_PROPERTY(QString downloadDir READ downloadDir CONSTANT)
    Q_PROPERTY(QString monitorDevice READ monitorDevice NOTIFY monitorChanged)
    Q_PROPERTY(QStringList castIds READ castIds NOTIFY castIdsChanged)
    Q_PROPERTY(QVariantMap casts READ casts NOTIFY castsChanged)
    Q_PROPERTY(int port READ port CONSTANT)
    Q_PROPERTY(bool listening READ listening CONSTANT)
    Q_PROPERTY(bool firewallPending READ firewallPending NOTIFY firewallChanged)
    Q_PROPERTY(bool firewallBusy READ firewallBusy NOTIFY firewallChanged)
public:
    explicit Backend(QObject *parent = nullptr);
    bool start();
    ~Backend() override;

    QVariantList devices() const;
    QString scope() const { return m_scope; }
    void setScope(const QString &id);
    QVariantList notifications() const;
    QStringList mutedApps() const { return m_muted; }
    QString pairingUri() const { return m_pairingUri; }
    QVariantList transfers() const;
    QVariantList photos() const;
    QVariantMap preview() const { return m_preview; }
    QVariantList threads() const;
    QVariantList messages() const { return m_messages; }
    QVariantList calls() const;
    QString downloadDir() const;
    QString monitorDevice() const { return m_monitorDev; }
    QStringList castIds() const { return m_castOrder; }
    QVariantMap casts() const;
    int port() const { return m_server ? m_server->serverPort() : 0; }
    bool listening() const { return m_server && m_server->isListening(); }
    bool firewallPending() const;   // ufw ligado e, até onde dá para ver, sem liberar a porta
    bool firewallBusy() const { return m_firewallBusy; }
    Q_INVOKABLE void allowFirewall();

    Q_INVOKABLE void startPairing();
    Q_INVOKABLE void cancelPairing();
    Q_INVOKABLE void forgetDevice(const QString &id);
    Q_INVOKABLE void sendFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void cancelTransfer(const QString &key);
    Q_INVOKABLE void openPath(const QString &path);
    Q_INVOKABLE void requestPhotos(bool more);
    Q_INVOKABLE void previewPhoto(const QString &devId, const QString &photoId);
    Q_INVOKABLE void fetchPhoto(const QString &devId, const QString &photoId);
    Q_INVOKABLE void requestThreads();
    Q_INVOKABLE void openThread(const QString &devId, const QString &thread);
    Q_INVOKABLE void closeThread();
    // devolvem false se o aparelho está offline (a tela mantém o texto digitado)
    Q_INVOKABLE bool sendSms(const QString &devId, const QString &address, const QString &body);
    Q_INVOKABLE bool replyNotification(const QString &full, const QString &text);
    Q_INVOKABLE void dial(const QString &devId, const QString &number);
    Q_INVOKABLE void callAction(const QString &devId, const QString &action);
    Q_INVOKABLE void dismissNotification(const QString &full);
    Q_INVOKABLE void muteApp(const QString &app);
    Q_INVOKABLE void unmuteApp(const QString &app);
    // segunda tela
    Q_INVOKABLE void openMonitor(const QString &devId);
    Q_INVOKABLE void closeMonitor();
    // espelhamento
    Q_INVOKABLE void startCast();
    Q_INVOKABLE void stopCast(const QString &devId);
    Q_INVOKABLE void stopAllCasts();
    Q_INVOKABLE void setCastSink(const QString &devId, QVideoSink *sink);
    Q_INVOKABLE void castGesture(const QString &devId, const QVariantList &points, int ms);
    Q_INVOKABLE void castAction(const QString &devId, const QString &action);
    Q_INVOKABLE void castText(const QString &devId, const QString &text);

signals:
    void devicesChanged();
    void scopeChanged();
    void notificationsChanged();
    void mutedChanged();
    void pairingChanged();
    void firewallChanged();
    void transfersChanged();
    void photosChanged();
    void previewChanged();
    void threadsChanged();
    void messagesChanged();
    void callsChanged();
    void monitorChanged();
    void castIdsChanged();
    void castsChanged();
    void info(const QString &text);
    void showWindowRequested();
    void pairingSucceeded(const QString &name);

public slots:
    void onClipboardChanged();
    void onNotifActionInvoked(uint id, const QString &action);
    void onNotifReplied(uint id, const QString &text);
    void onNotifClosed(uint id, uint reason);

private slots:
    void onWallpaperChanged(uint screen);
    void onNewConnection();
    void onText(const QString &msg);
    void onDisconnected();
    void onBinary(const QByteArray &data);
    void pumpTransfers();
    void heartbeat();

private:
    bool m_firewallBusy = false;
    bool m_firewallAllowed = false;
    struct Device {
        QString id, name, secret;
        QString model;   // ro.product.model, para reconhecer o aparelho no USB
        QString wallpaper;   // nome da imagem do cartão em wallpapers/, sem o sufixo
        bool online = false;
        int battery = -1;
        bool charging = false;
        QWebSocket *sock = nullptr;
    };
    struct Incoming {
        std::shared_ptr<QFile> file;
        QByteArray buffer;
        QString name, purpose, path;
        qint64 size = 0, got = 0, batch = 0;
    };
    struct Outgoing {
        QString devId, name, mime, purpose, path, key;
        std::shared_ptr<QFile> file;
        QByteArray data;
        qint64 size = 0, sent = 0;
        int tid = 0;
        bool started = false;
    };
    struct Cast {
        MirrorReceiver *receiver = nullptr;
        QVariantMap info;
    };
    struct Call {
        QString state, who;
        uint notif = 0;
    };

    bool ensureCert();
    QString wallpaperPath(const QString &name, const char *kind) const;
    void setWallpaper(Device &d, const QByteArray &data);
    void removeWallpaper(Device &d);
    void loadDevices();
    void saveDevices() const;
    void loadMuted();
    void saveMuted() const;
    void handleHello(QWebSocket *s, const QJsonObject &o);
    void handleMessage(Device &d, const QJsonObject &o);
    void dropSession(const QString &devId);
    void send(QWebSocket *s, const QJsonObject &o);
    void sendPcWallpaper(QWebSocket *s);
    bool sendTo(const QString &devId, const QJsonObject &o);
    bool online(const QString &devId) const;
    bool inScope(const QString &devId) const { return m_scope.isEmpty() || m_scope == devId; }
    QStringList targets() const;   // online e dentro do seletor
    QString deviceName(const QString &devId) const { return m_devices.value(devId).name; }
    QStringList localAddresses() const;
    void postNotification(Device &d, const QJsonObject &o);
    void removeNotification(const QString &full);
    void applyClipboard(const QString &text);
    void applyClipboardImage(const QByteArray &data);
    void copyFiles(const QString &devId, qint64 batch, const QString &path);
    void queueData(const QString &devId, const QString &name, const QString &mime, const QString &purpose,
                   const QString &path, const QByteArray &data);
    void startIncoming(const QString &devId, const QJsonObject &o);
    void finishIncoming(const QString &devId, int tid);
    void abortTransfers(const QString &devId);
    void setTransfer(const QString &key, const QString &devId, const QString &name, bool incoming, double progress,
                     const QString &state, const QString &path = {});
    void handleCall(Device &d, const QJsonObject &o);
    void clearCall(const QString &devId);
    bool handleFeature(Device &d, const QJsonObject &o);
    void startMonitor(const QString &devId, int width, int height);
    void stopMonitor(const QString &reason = {});
    void pollUsb();
    void setupUsb(const QString &serial);
    bool viaUsb(const Device &d) const;
    bool busy(const QString &devId) const;
    void beginCast(const QString &devId, const QJsonObject &o);
    void endCast(const QString &devId);
    void publishMdns();

    QWebSocketServer *m_server = nullptr;
    QHash<QString, Device> m_devices;
    QString m_scope;
    QString m_cfgDir, m_fingerprint;
    QString m_token;
    QDateTime m_tokenExpiry;
    // Token já usado: o MESMO celular pode repeti-lo (se a resposta se perdeu).
    QString m_usedToken, m_usedTokenDevice;
    QDateTime m_usedTokenExpiry;
    QString m_pairingUri;
    QTimer m_heartbeat;
    QElapsedTimer m_clock;

    QVariantList m_notifs;
    QStringList m_muted;
    QHash<uint, QString> m_dbusToKey;     // id D-Bus -> "dev|key"
    QHash<QString, uint> m_keyToDbus;
    bool m_inlineReply = false, m_bodyMarkup = false;

    QByteArray m_clipHash;
    QDateTime m_ignoreClipUntil;

    QHash<QString, Incoming> m_incoming;   // "dev|tid"
    QList<Outgoing> m_outgoing;
    // "Só copiar": os arquivos do mesmo envio vão juntos para a área de transferência
    QHash<QString, QPair<qint64, QList<QUrl>>> m_copied;   // aparelho -> envio e arquivos
    QVariantList m_transfers;
    QTimer m_pump;
    int m_nextTid = 1;

    QHash<QString, QVariantList> m_photos, m_threads;   // por aparelho
    QHash<QString, int> m_photoNext;
    QString m_openDev, m_openThread;
    QVariantList m_messages;
    QVariantMap m_preview;
    QHash<QString, Call> m_calls;

    VirtualMonitor *m_monitor = nullptr;
    VirtualInput m_input;
    QString m_monitorDev;
    bool m_waitKeyframe = false;

    QHash<QString, Cast> m_casts;
    QStringList m_castOrder;

    QTimer m_usbTimer;
    QHash<QString, QString> m_usb;   // serial adb -> modelo, já com o túnel criado
    QStringList m_usbBusy, m_usbAsked;   // asked: já pediu a troca desde que o cabo entrou
    bool m_usbPolling = false;
    QString m_mdnsGroup;
};
