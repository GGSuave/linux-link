#pragma once
#include <QObject>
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
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList notifications READ notifications NOTIFY notificationsChanged)
    Q_PROPERTY(QString pairingUri READ pairingUri NOTIFY pairingChanged)
    Q_PROPERTY(QString currentDevice READ currentDevice WRITE setCurrentDevice NOTIFY currentChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList transfers READ transfers NOTIFY transfersChanged)
    Q_PROPERTY(QVariantList photos READ photos NOTIFY photosChanged)
    Q_PROPERTY(QVariantMap preview READ preview NOTIFY previewChanged)
    Q_PROPERTY(QVariantList threads READ threads NOTIFY threadsChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(QVariantMap call READ call NOTIFY callChanged)
    Q_PROPERTY(QString downloadDir READ downloadDir CONSTANT)
    Q_PROPERTY(QString monitorDevice READ monitorDevice NOTIFY monitorChanged)
    Q_PROPERTY(QVariantMap cast READ cast NOTIFY castChanged)
    Q_PROPERTY(int port READ port CONSTANT)
    Q_PROPERTY(bool listening READ listening CONSTANT)
public:
    explicit Backend(QObject *parent = nullptr);
    bool start();
    ~Backend() override;

    QVariantList devices() const;
    QVariantList notifications() const { return m_notifs; }
    QString pairingUri() const { return m_pairingUri; }
    QString currentDevice() const { return m_current; }
    void setCurrentDevice(const QString &id);
    QVariantMap current() const;
    QVariantList transfers() const { return m_transfers; }
    QVariantList photos() const { return m_photos; }
    QVariantMap preview() const { return m_preview; }
    Q_INVOKABLE void previewPhoto(const QString &photoId);
    QVariantList threads() const { return m_threads; }
    QVariantList messages() const { return m_messages; }
    QVariantMap call() const { return m_call; }
    QString downloadDir() const;
    QString monitorDevice() const { return m_monitorDev; }
    Q_INVOKABLE void openMonitor();
    Q_INVOKABLE void closeMonitor();
    // espelhamento sem fio (sem depuração)
    QVariantMap cast() const { return m_cast; }
    Q_INVOKABLE void setCastSink(QVideoSink *sink);
    Q_INVOKABLE void startCast();
    Q_INVOKABLE void stopCast();
    Q_INVOKABLE void castGesture(const QVariantList &points, int ms);
    Q_INVOKABLE void castAction(const QString &action);
    Q_INVOKABLE void castText(const QString &text);
    int port() const { return m_server ? m_server->serverPort() : 0; }
    bool listening() const { return m_server && m_server->isListening(); }

    Q_INVOKABLE void startPairing();
    Q_INVOKABLE void cancelPairing();
    Q_INVOKABLE void forgetDevice(const QString &id);
    Q_INVOKABLE void sendFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void openPath(const QString &path);
    Q_INVOKABLE void requestPhotos(bool more);
    Q_INVOKABLE void fetchPhoto(const QString &photoId);
    Q_INVOKABLE void requestThreads();
    Q_INVOKABLE void openThread(const QString &thread);
    Q_INVOKABLE void sendSms(const QString &address, const QString &body);
    Q_INVOKABLE void dial(const QString &number);
    Q_INVOKABLE void callAction(const QString &action);
    Q_INVOKABLE void mirror(bool separateDisplay);
    Q_INVOKABLE void replyNotification(const QString &key, const QString &text);
    Q_INVOKABLE void dismissNotification(const QString &key);

signals:
    void devicesChanged();
    void notificationsChanged();
    void pairingChanged();
    void currentChanged();
    void transfersChanged();
    void photosChanged();
    void previewChanged();
    void threadsChanged();
    void messagesChanged();
    void callChanged();
    void monitorChanged();
    void castChanged();
    void info(const QString &text);
    void showWindowRequested();
    void pairingSucceeded(const QString &name);

public slots:
    void onClipboardChanged();
    void onNotifActionInvoked(uint id, const QString &action);
    void onNotifReplied(uint id, const QString &text);
    void onNotifClosed(uint id, uint reason);

private slots:
    void onNewConnection();
    void onText(const QString &msg);
    void onDisconnected();
    void onBinary(const QByteArray &data);
    void pumpTransfers();

private:
    struct Device {
        QString id, name, secret;
        QString model;   // ro.product.model, para reconhecer o aparelho no USB
        bool online = false;
        int battery = -1;
        bool charging = false;
        QWebSocket *sock = nullptr;
    };
    bool ensureCert();
    void loadDevices();
    void saveDevices() const;
    void handleHello(QWebSocket *s, const QJsonObject &o);
    void handleMessage(Device &d, const QJsonObject &o);
    void send(QWebSocket *s, const QJsonObject &o);
    void broadcast(const QJsonObject &o, const QString &exceptId = {});
    QStringList localAddresses() const;
    void postNotification(Device &d, const QJsonObject &o);
    void removeNotification(const QString &devId, const QString &key);
    void applyClipboard(const QString &text);
    void applyClipboardImage(const QByteArray &data);
    void queueData(const QString &devId, const QString &name, const QString &mime, const QString &purpose,
                   const QString &path, const QByteArray &data);
    void startIncoming(const QString &devId, const QJsonObject &o);
    void finishIncoming(const QString &devId, int tid);
    void abortTransfers(const QString &devId);
    void setTransfer(const QString &key, const QString &name, bool incoming, double progress,
                     const QString &state, const QString &path = {});
    bool handleFeature(Device &d, const QJsonObject &o);
    void sendCurrent(const QJsonObject &o);
    void pickCurrent();
    void runScrcpy(const QStringList &args);
    void startMonitor(const QString &devId, int width, int height);
    void stopMonitor(const QString &reason = {});
    void pollUsb();
    void beginCast(const QString &devId, const QJsonObject &o);
    void endCast();
    void sendCast(const QJsonObject &o);
    void setupUsb(const QString &serial);
    bool viaUsb(const Device &d) const;
    QString usbSerial(const QString &model) const;
    void publishMdns();

    QWebSocketServer *m_server = nullptr;
    QHash<QString, Device> m_devices;
    QString m_cfgDir, m_fingerprint;
    QString m_token;
    QDateTime m_tokenExpiry;
    // Token já usado: o MESMO celular pode repeti-lo (se a resposta se perdeu).
    QString m_usedToken, m_usedTokenDevice;
    QDateTime m_usedTokenExpiry;
    QString m_pairingUri;
    QVariantList m_notifs;
    QHash<uint, QString> m_dbusToKey;     // id D-Bus -> "dev|key"
    QHash<QString, uint> m_keyToDbus;
    QByteArray m_clipHash;
    QDateTime m_ignoreClipUntil;

    struct Incoming {
        std::shared_ptr<QFile> file;
        QByteArray buffer;
        QString name, purpose, path;
        qint64 size = 0, got = 0;
    };
    struct Outgoing {
        QString devId, name, mime, purpose, path, key;
        std::shared_ptr<QFile> file;
        QByteArray data;
        qint64 size = 0, sent = 0;
        int tid = 0;
        bool started = false;
    };
    QHash<QString, Incoming> m_incoming;   // "dev|tid"
    QList<Outgoing> m_outgoing;
    QTimer m_pump;
    int m_nextTid = 1;

    QString m_current;
    QVariantList m_transfers, m_photos, m_threads, m_messages;
    QString m_openThread;
    QVariantMap m_preview;
    QVariantMap m_call;
    uint m_callNotif = 0;

    VirtualMonitor *m_monitor = nullptr;
    VirtualInput m_input;
    QString m_monitorDev;
    bool m_waitKeyframe = false;

    MirrorReceiver *m_mirror = nullptr;
    QString m_castDev;
    QVariantMap m_cast;

    QTimer m_usbTimer;
    QHash<QString, QString> m_usb;   // serial adb -> modelo, já com o túnel criado
    QStringList m_usbBusy, m_usbAsked;   // asked: já pediu a troca desde que o cabo entrou
    bool m_usbPolling = false;
    bool m_inlineReply = false;
    QString m_mdnsGroup;
};
