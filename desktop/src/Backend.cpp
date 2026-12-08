#include "Backend.h"
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QClipboard>
#include <QBuffer>
#include <QImage>
#include <QMimeData>
#include <KSystemClipboard>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QProcess>
#include <QRandomGenerator>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QStandardPaths>
#include <QTimer>

static constexpr quint16 kPort = 48484;
static const char *kNotifSvc = "org.freedesktop.Notifications";
static const char *kNotifPath = "/org/freedesktop/Notifications";

static QString randomHex(int bytes) {
    QByteArray b(bytes, 0);
    for (auto &c : b) c = char(QRandomGenerator::system()->bounded(256));
    return QString::fromLatin1(b.toHex());
}

static bool constEq(const QString &a, const QString &b) {
    const QByteArray x = a.toUtf8(), y = b.toUtf8();
    if (x.size() != y.size() || x.isEmpty()) return false;
    int r = 0;
    for (int i = 0; i < x.size(); ++i) r |= x[i] ^ y[i];
    return r == 0;
}

Backend::Backend(QObject *parent) : QObject(parent) {
    m_cfgDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(m_cfgDir);
}

bool Backend::ensureCert() {
    const QString crt = m_cfgDir + "/cert.pem", key = m_cfgDir + "/key.pem";
    if (!QFile::exists(crt) || !QFile::exists(key)) {
        QProcess p;
        p.start("openssl", {"req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
                            "-nodes", "-keyout", key, "-out", crt, "-days", "3650", "-subj", "/CN=linuxlink"});
        if (!p.waitForFinished(20000) || p.exitCode() != 0) {
            qWarning() << "openssl falhou:" << p.readAllStandardError();
            return false;
        }
        QFile::setPermissions(key, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    return true;
}

bool Backend::start() {
    if (!ensureCert()) return false;
    QFile cf(m_cfgDir + "/cert.pem"), kf(m_cfgDir + "/key.pem");
    if (!cf.open(QIODevice::ReadOnly) || !kf.open(QIODevice::ReadOnly)) return false;
    const QSslCertificate cert(&cf, QSsl::Pem);
    const QSslKey key(&kf, QSsl::Ec, QSsl::Pem);
    if (cert.isNull() || key.isNull()) { qWarning() << "cert/chave invalidos"; return false; }
    m_fingerprint = QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex());

    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setLocalCertificate(cert);
    ssl.setPrivateKey(key);
    ssl.setProtocol(QSsl::TlsV1_2OrLater);
    ssl.setPeerVerifyMode(QSslSocket::VerifyNone);

    m_server = new QWebSocketServer("LinuxLink", QWebSocketServer::SecureMode, this);
    m_server->setSslConfiguration(ssl);
    connect(m_server, &QWebSocketServer::newConnection, this, &Backend::onNewConnection);
    if (!m_server->listen(QHostAddress::Any, kPort) && !m_server->listen(QHostAddress::Any, 0)) {
        qWarning() << "nao consegui escutar:" << m_server->errorString();
        return false;
    }
    qInfo() << "LinuxLink escutando na porta" << m_server->serverPort();
    loadDevices();
    publishMdns();

    // Notificações (D-Bus)
    auto bus = QDBusConnection::sessionBus();
    QDBusInterface ni(kNotifSvc, kNotifPath, kNotifSvc, bus);
    QDBusReply<QStringList> caps = ni.call("GetCapabilities");
    m_inlineReply = caps.isValid() && caps.value().contains("inline-reply");
    bus.connect(kNotifSvc, kNotifPath, kNotifSvc, "ActionInvoked", this, SLOT(onNotifActionInvoked(uint,QString)));
    bus.connect(kNotifSvc, kNotifPath, kNotifSvc, "NotificationReplied", this, SLOT(onNotifReplied(uint,QString)));
    bus.connect(kNotifSvc, kNotifPath, kNotifSvc, "NotificationClosed", this, SLOT(onNotifClosed(uint,uint)));

    // Área de transferência (texto e imagem, inclusive no Wayland)
    connect(KSystemClipboard::instance(), &KSystemClipboard::changed, this, [this](QClipboard::Mode mode) {
        if (mode == QClipboard::Clipboard) onClipboardChanged();
    });
    m_pump.setInterval(5);
    connect(&m_pump, &QTimer::timeout, this, &Backend::pumpTransfers);
    connect(&m_usbTimer, &QTimer::timeout, this, &Backend::pollUsb);
    m_usbTimer.start(3000);
    return true;
}

// ---------- dispositivos ----------
void Backend::loadDevices() {
    QFile f(m_cfgDir + "/devices.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    for (const auto &v : QJsonDocument::fromJson(f.readAll()).array()) {
        const auto o = v.toObject();
        Device d;
        d.id = o["id"].toString(); d.name = o["name"].toString(); d.secret = o["secret"].toString();
        d.model = o["model"].toString();
        if (!d.id.isEmpty()) m_devices.insert(d.id, d);
    }
    emit devicesChanged();
}

void Backend::saveDevices() const {
    QJsonArray a;
    for (const auto &d : m_devices)
        a.append(QJsonObject{{"id", d.id}, {"name", d.name}, {"model", d.model}, {"secret", d.secret}});
    QFile f(m_cfgDir + "/devices.json");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(a).toJson());
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

QVariantList Backend::devices() const {
    QVariantList l;
    for (const auto &d : m_devices)
        l << QVariantMap{{"id", d.id}, {"name", d.name}, {"online", d.online},
                         {"usb", viaUsb(d)}, {"battery", d.battery}, {"charging", d.charging}};
    return l;
}

void Backend::forgetDevice(const QString &id) {
    auto it = m_devices.find(id);
    if (it == m_devices.end()) return;
    if (it->sock) { send(it->sock, {{"type", "unpaired"}}); it->sock->close(); }
    m_devices.erase(it);
    if (id == m_usedTokenDevice) m_usedToken.clear();
    saveDevices();
    pickCurrent();
    emit devicesChanged();
}

QStringList Backend::localAddresses() const {
    QStringList out;
    for (const auto &a : QNetworkInterface::allAddresses()) {
        if (a.protocol() != QAbstractSocket::IPv4Protocol || a.isLoopback()) continue;
        out << a.toString();
    }
    return out;
}

void Backend::startPairing() {
    m_token = randomHex(16);
    m_tokenExpiry = QDateTime::currentDateTimeUtc().addSecs(300);
    m_pairingUri = QString("linuxlink://pair?h=%1&p=%2&f=%3&t=%4&n=%5")
        .arg(localAddresses().join(','))
        .arg(m_server->serverPort())
        .arg(m_fingerprint, m_token, QString::fromUtf8(QUrl::toPercentEncoding(QHostInfo::localHostName())));
    emit pairingChanged();
    QTimer::singleShot(300000, this, [this] { if (QDateTime::currentDateTimeUtc() >= m_tokenExpiry) cancelPairing(); });
}

void Backend::cancelPairing() {
    m_token.clear();
    m_pairingUri.clear();
    emit pairingChanged();
}

// ---------- conexões ----------
void Backend::onNewConnection() {
    QWebSocket *s = m_server->nextPendingConnection();
    s->setMaxAllowedIncomingMessageSize(8 * 1024 * 1024);
    s->setMaxAllowedIncomingFrameSize(8 * 1024 * 1024);
    connect(s, &QWebSocket::textMessageReceived, this, &Backend::onText);
    connect(s, &QWebSocket::binaryMessageReceived, this, &Backend::onBinary);
    connect(s, &QWebSocket::disconnected, this, &Backend::onDisconnected);
    s->setProperty("devId", QString());
    QTimer::singleShot(10000, s, [s] { if (s->property("devId").toString().isEmpty()) s->close(); });
}

void Backend::send(QWebSocket *s, const QJsonObject &o) {
    if (s) s->sendTextMessage(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

void Backend::broadcast(const QJsonObject &o, const QString &exceptId) {
    for (auto &d : m_devices)
        if (d.online && d.id != exceptId) send(d.sock, o);
}

void Backend::onText(const QString &msg) {
    auto *s = qobject_cast<QWebSocket *>(sender());
    if (!s || msg.size() > 4000000) return;
    const auto o = QJsonDocument::fromJson(msg.toUtf8()).object();
    const QString id = s->property("devId").toString();
    if (id.isEmpty()) {
        if (o["type"].toString() == "hello") handleHello(s, o); else s->close();
        return;
    }
    auto it = m_devices.find(id);
    if (it != m_devices.end()) handleMessage(*it, o);
}

void Backend::handleHello(QWebSocket *s, const QJsonObject &o) {
    const QString id = o["id"].toString(), name = o["name"].toString();
    const QString token = o["token"].toString(), secret = o["secret"].toString();
    if (id.isEmpty() || id.size() > 64) { s->close(); return; }

    if (!token.isEmpty() && !m_token.isEmpty() && constEq(token, m_token)
        && QDateTime::currentDateTimeUtc() < m_tokenExpiry) {
        Device d; d.id = id; d.name = name.left(64); d.secret = randomHex(32);
        m_devices.insert(id, d);
        saveDevices();
        m_usedToken = token; m_usedTokenDevice = id; m_usedTokenExpiry = m_tokenExpiry;
        qInfo() << "pareado:" << d.name;
        send(s, {{"type", "paired"}, {"secret", d.secret}, {"name", QHostInfo::localHostName()}});
        cancelPairing();
        emit pairingSucceeded(d.name);
    } else if (!token.isEmpty() && id == m_usedTokenDevice && constEq(token, m_usedToken)
               && QDateTime::currentDateTimeUtc() < m_usedTokenExpiry && m_devices.contains(id)) {
        qInfo() << "pareamento repetido:" << m_devices[id].name;
        send(s, {{"type", "paired"}, {"secret", m_devices[id].secret}, {"name", QHostInfo::localHostName()}});
    } else if (m_devices.contains(id) && constEq(secret, m_devices[id].secret)) {
        qInfo() << "reconectado:" << m_devices[id].name;
        send(s, {{"type", "welcome"}, {"name", QHostInfo::localHostName()}});
    } else {
        qInfo() << "recusado:" << name << (token.isEmpty() ? "(segredo invalido)" : "(token invalido/expirado)");
        send(s, {{"type", "error"}, {"reason", "auth"}});
        s->close();
        return;
    }
    Device &d = m_devices[id];
    if (d.sock && d.sock != s) { if (id == m_castDev) endCast(); if (id == m_monitorDev) stopMonitor(); d.sock->close(); }
    d.sock = s; d.online = true;
    // apps antigos não mandam "model": o próprio nome era o modelo
    const QString model = o["model"].toString(name).left(64);
    const QString newName = name.isEmpty() ? d.name : name.left(64);
    if (newName != d.name || model != d.model) {
        d.name = newName;
        d.model = model;
        saveDevices();
    }
    s->setProperty("devId", id);
    pickCurrent();
    emit devicesChanged();
}

void Backend::onDisconnected() {
    auto *s = qobject_cast<QWebSocket *>(sender());
    const QString id = s->property("devId").toString();
    auto it = m_devices.find(id);
    if (it != m_devices.end() && it->sock == s) { qInfo() << "desconectado:" << it->name << s->closeCode() << s->errorString(); it->online = false; it->sock = nullptr; abortTransfers(id); if (id == m_castDev) endCast(); if (id == m_monitorDev) stopMonitor(); pickCurrent(); emit devicesChanged(); }
    s->deleteLater();
}

void Backend::handleMessage(Device &d, const QJsonObject &o) {
    const QString t = o["type"].toString();
    if (handleFeature(d, o)) return;
    if (t == "battery") {
        d.battery = o["level"].toInt(-1); d.charging = o["charging"].toBool();
        emit devicesChanged();
    } else if (t == "notif") {
        if (o["action"].toString() == "remove") removeNotification(d.id, o["key"].toString());
        else postNotification(d, o);
    } else if (t == "clipboard") {
        applyClipboard(o["text"].toString());
    } else if (t == "ping") {
        send(d.sock, {{"type", "pong"}});
    }
}

// ---------- notificações ----------
void Backend::postNotification(Device &d, const QJsonObject &o) {
    const QString key = o["key"].toString();
    const QString full = d.id + "|" + key;
    const QString app = o["app"].toString(), title = o["title"].toString(), text = o["text"].toString();
    const bool replyable = o["replyable"].toBool();

    QStringList actions{"default", ""};
    if (replyable && m_inlineReply) actions << "inline-reply" << "Responder";
    QVariantMap hints{{"desktop-entry", "linuxlink"}};
    QDBusInterface ni(kNotifSvc, kNotifPath, kNotifSvc, QDBusConnection::sessionBus());
    QDBusReply<uint> r = ni.call("Notify", QString("%1 · %2").arg(app, d.name),
                                 m_keyToDbus.value(full, 0u), "phone", title.isEmpty() ? app : title,
                                 text, actions, hints, -1);
    if (r.isValid()) { m_keyToDbus[full] = r.value(); m_dbusToKey[r.value()] = full; }

    for (int i = 0; i < m_notifs.size(); ++i)
        if (m_notifs[i].toMap()["full"].toString() == full) { m_notifs.removeAt(i); break; }
    m_notifs.prepend(QVariantMap{{"full", full}, {"key", key}, {"device", d.name}, {"app", app},
                                 {"title", title}, {"text", text}, {"replyable", replyable},
                                 {"time", QDateTime::currentDateTime().toString("HH:mm")}});
    while (m_notifs.size() > 100) m_notifs.removeLast();
    emit notificationsChanged();
}

void Backend::removeNotification(const QString &devId, const QString &key) {
    const QString full = devId + "|" + key;
    if (m_keyToDbus.contains(full)) {
        const uint id = m_keyToDbus.take(full);
        m_dbusToKey.remove(id);
        QDBusInterface ni(kNotifSvc, kNotifPath, kNotifSvc, QDBusConnection::sessionBus());
        ni.call(QDBus::NoBlock, "CloseNotification", id);
    }
    for (int i = 0; i < m_notifs.size(); ++i)
        if (m_notifs[i].toMap()["full"].toString() == full) { m_notifs.removeAt(i); break; }
    emit notificationsChanged();
}

void Backend::dismissNotification(const QString &full) {
    const int sep = full.indexOf('|');
    if (sep < 0) return;
    const QString devId = full.left(sep), key = full.mid(sep + 1);
    if (m_devices.contains(devId)) send(m_devices[devId].sock, {{"type", "notif_dismiss"}, {"key", key}});
    removeNotification(devId, key);
}

void Backend::replyNotification(const QString &full, const QString &text) {
    const int sep = full.indexOf('|');
    if (sep < 0 || text.trimmed().isEmpty()) return;
    const QString devId = full.left(sep);
    if (m_devices.contains(devId))
        send(m_devices[devId].sock, {{"type", "notif_reply"}, {"key", full.mid(sep + 1)}, {"text", text}});
}

void Backend::onNotifActionInvoked(uint id, const QString &action) {
    if (id == m_callNotif && (action == "answer" || action == "reject")) { callAction(action); return; }
    if (m_dbusToKey.contains(id) && action == "default") emit showWindowRequested();
}
void Backend::onNotifReplied(uint id, const QString &text) {
    if (m_dbusToKey.contains(id)) replyNotification(m_dbusToKey[id], text);
}
void Backend::onNotifClosed(uint id, uint reason) {
    // reason 2 = dispensada pelo usuário -> dispensa também no celular
    if (reason == 2 && m_dbusToKey.contains(id)) {
        const QString full = m_dbusToKey.take(id);
        m_keyToDbus.remove(full);
        dismissNotification(full);
    }
}

// ---------- área de transferência ----------
static QByteArray textHash(const QString &t) {
    return QCryptographicHash::hash("t" + t.toUtf8(), QCryptographicHash::Sha1);
}
static QByteArray imageHash(const QImage &img) {
    const QImage n = img.convertToFormat(QImage::Format_RGBA8888);
    QCryptographicHash h(QCryptographicHash::Sha1);
    h.addData(QByteArray::number(n.width()) + "x" + QByteArray::number(n.height()));
    h.addData(QByteArrayView(reinterpret_cast<const char *>(n.constBits()), n.sizeInBytes()));
    return h.result();
}

void Backend::onClipboardChanged() {
    if (QDateTime::currentDateTimeUtc() < m_ignoreClipUntil) return;
    const QMimeData *m = KSystemClipboard::instance()->mimeData(QClipboard::Clipboard);
    if (!m) return;
    // gerenciadores de senha marcam o conteúdo como secreto: não sai do PC
    if (m->data("x-kde-passwordManagerHint") == "secret") return;
    if (m->hasUrls() && !m->urls().isEmpty() && m->urls().first().isLocalFile()) return;

    if (m->hasImage()) {
        const QImage img = qvariant_cast<QImage>(m->imageData());
        if (img.isNull()) return;
        const QByteArray hash = imageHash(img);
        if (hash == m_clipHash) return;
        m_clipHash = hash;
        QByteArray png;
        QBuffer buf(&png);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");
        if (png.size() > 25 * 1024 * 1024) return;
        for (const auto &d : std::as_const(m_devices))
            if (d.online) queueData(d.id, "clipboard.png", "image/png", "clipboard", {}, png);
    } else if (m->hasText()) {
        const QString text = m->text();
        if (text.isEmpty() || text.size() > 500000 || textHash(text) == m_clipHash) return;
        m_clipHash = textHash(text);
        broadcast({{"type", "clipboard"}, {"text", text}});
    }
}

void Backend::applyClipboard(const QString &text) {
    if (text.isEmpty() || textHash(text) == m_clipHash) return;
    m_clipHash = textHash(text);
    m_ignoreClipUntil = QDateTime::currentDateTimeUtc().addMSecs(800);
    auto *mime = new QMimeData;
    mime->setText(text);
    KSystemClipboard::instance()->setMimeData(mime, QClipboard::Clipboard);
}

void Backend::applyClipboardImage(const QByteArray &data) {
    const QImage img = QImage::fromData(data);
    if (img.isNull() || imageHash(img) == m_clipHash) return;
    m_clipHash = imageHash(img);
    m_ignoreClipUntil = QDateTime::currentDateTimeUtc().addMSecs(1500);
    auto *mime = new QMimeData;
    mime->setImageData(img);
    KSystemClipboard::instance()->setMimeData(mime, QClipboard::Clipboard);
}

// ---------- descoberta mDNS (Avahi via D-Bus) ----------
void Backend::publishMdns() {
    qDBusRegisterMetaType<QList<QByteArray>>();
    auto bus = QDBusConnection::systemBus();
    QDBusInterface server("org.freedesktop.Avahi", "/", "org.freedesktop.Avahi.Server", bus);
    if (!server.isValid()) { qWarning() << "Avahi indisponivel: sem anuncio mDNS"; return; }
    QDBusReply<QDBusObjectPath> g = server.call("EntryGroupNew");
    if (!g.isValid()) return;
    m_mdnsGroup = g.value().path();
    QDBusInterface grp("org.freedesktop.Avahi", m_mdnsGroup, "org.freedesktop.Avahi.EntryGroup", bus);
    QByteArrayList txt{QByteArray("fp=") + m_fingerprint.left(16).toLatin1()};
    QDBusMessage r = grp.call("AddService", qint32(-1), qint32(-1), quint32(0),
                              QString("LinuxLink-%1").arg(QHostInfo::localHostName()),
                              QString("_linuxlink._tcp"), QString(), QString(),
                              QVariant::fromValue<quint16>(m_server->serverPort()), QVariant::fromValue(txt));
    if (r.type() == QDBusMessage::ErrorMessage) { qWarning() << "mDNS AddService:" << r.errorMessage(); return; }
    grp.call("Commit");
    qInfo() << "mDNS anunciado: _linuxlink._tcp";
}

Backend::~Backend() {
    if (!m_mdnsGroup.isEmpty()) {
        QDBusInterface grp("org.freedesktop.Avahi", m_mdnsGroup, "org.freedesktop.Avahi.EntryGroup", QDBusConnection::systemBus());
        grp.call("Free");
    }
}
