// Servidor, pareamento, sessões, notificações, área de transferência e descoberta.
#include "Backend.h"
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QGuiApplication>
#include <QClipboard>
#include <QImageReader>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QPointer>
#include <QPainter>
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
static constexpr qint64 kSilenceMs = 35000;   // sem nenhum sinal por isso tudo = caiu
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
    m_clock.start();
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
    loadMuted();
    publishMdns();

    // Notificações (D-Bus)
    auto bus = QDBusConnection::sessionBus();
    QDBusInterface ni(kNotifSvc, kNotifPath, kNotifSvc, bus);
    QDBusReply<QStringList> caps = ni.call("GetCapabilities");
    m_inlineReply = caps.isValid() && caps.value().contains("inline-reply");
    m_bodyMarkup = caps.isValid() && caps.value().contains("body-markup");
    bus.connect(kNotifSvc, kNotifPath, kNotifSvc, "ActionInvoked", this, SLOT(onNotifActionInvoked(uint,QString)));
    bus.connect(kNotifSvc, kNotifPath, kNotifSvc, "NotificationReplied", this, SLOT(onNotifReplied(uint,QString)));
    bus.connect(kNotifSvc, kNotifPath, kNotifSvc, "NotificationClosed", this, SLOT(onNotifClosed(uint,uint)));

    // Área de transferência (texto e imagem, inclusive no Wayland)
    connect(KSystemClipboard::instance(), &KSystemClipboard::changed, this, [this](QClipboard::Mode mode) {
        if (mode == QClipboard::Clipboard) onClipboardChanged();
    });
    m_pump.setInterval(5);
    connect(&m_pump, &QTimer::timeout, this, &Backend::pumpTransfers);
    connect(&m_heartbeat, &QTimer::timeout, this, &Backend::heartbeat);
    QDBusConnection::sessionBus().connect("org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell",
                                          "wallpaperChanged", this, SLOT(onWallpaperChanged(uint)));
    m_heartbeat.start(10000);
    connect(&m_usbTimer, &QTimer::timeout, this, &Backend::pollUsb);
    m_usbTimer.start(3000);
    return true;
}

// ---------- imagem do cartão ----------
QString Backend::wallpaperPath(const QString &name, const char *kind) const {
    return m_cfgDir + "/wallpapers/" + name + "-" + kind + ".png";
}

// recorte central já com os cantos redondos: dispensa módulos de efeitos no QML
static QImage rounded(const QImage &src, const QSize &size, int radius) {
    const QImage full = src.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QBrush(full.copy((full.width() - size.width()) / 2, (full.height() - size.height()) / 2,
                                size.width(), size.height())));
    p.drawRoundedRect(out.rect(), radius, radius);
    return out;
}

void Backend::removeWallpaper(Device &d) {
    if (d.wallpaper.isEmpty()) return;
    QFile::remove(wallpaperPath(d.wallpaper, "card"));
    QFile::remove(wallpaperPath(d.wallpaper, "dot"));
    d.wallpaper.clear();
}

void Backend::setWallpaper(Device &d, const QByteArray &data) {
    // o nome não usa o id cru (vem do aparelho) e muda com a imagem, para o QML não mostrar a antiga
    const auto hex = [](const QByteArray &b) {
        return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha1).toHex().left(16));
    };
    const QString name = data.isEmpty() ? QString() : hex(d.id.toUtf8()) + "-" + hex(data);
    if (name == d.wallpaper) return;
    QImage img;
    if (!data.isEmpty()) {
        QBuffer buf;
        buf.setData(data);
        QImageReader reader(&buf);
        const QSize s = reader.size();
        if (!s.isValid() || s.width() > 4096 || s.height() > 8192 || !reader.read(&img)) return;
    }
    removeWallpaper(d);
    if (!img.isNull()) {
        QDir().mkpath(m_cfgDir + "/wallpapers");
        // o dobro do tamanho na tela, para telas com escala
        if (rounded(img, {432, 256}, 36).save(wallpaperPath(name, "card"))
                && rounded(img, {48, 48}, 24).save(wallpaperPath(name, "dot")))
            d.wallpaper = name;
    }
    saveDevices();
    emit devicesChanged();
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
        d.wallpaper = o["wallpaper"].toString();
        if (!d.id.isEmpty()) m_devices.insert(d.id, d);
    }
    emit devicesChanged();
}

void Backend::saveDevices() const {
    QJsonArray a;
    for (const auto &d : m_devices)
        a.append(QJsonObject{{"id", d.id}, {"name", d.name}, {"model", d.model}, {"secret", d.secret},
                             {"wallpaper", d.wallpaper}});
    QSaveFile f(m_cfgDir + "/devices.json");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(a).toJson());
    f.commit();
}

QVariantList Backend::devices() const {
    QList<Device> sorted = m_devices.values();
    std::sort(sorted.begin(), sorted.end(), [](const Device &a, const Device &b) {
        return a.name == b.name ? a.id < b.id : a.name.localeAwareCompare(b.name) < 0;
    });
    const auto url = [this](const Device &d, const char *kind) {
        return d.wallpaper.isEmpty() ? QString() : QUrl::fromLocalFile(wallpaperPath(d.wallpaper, kind)).toString();
    };
    QVariantList l;
    for (const auto &d : std::as_const(sorted))
        l << QVariantMap{{"id", d.id}, {"name", d.name}, {"online", d.online},
                         {"usb", viaUsb(d)}, {"battery", d.battery}, {"charging", d.charging},
                         {"wallpaper", url(d, "card")}, {"thumb", url(d, "dot")}};
    return l;
}

void Backend::setScope(const QString &id) {
    if (id == m_scope || (!id.isEmpty() && !m_devices.contains(id))) return;
    m_scope = id;
    closeThread();
    emit scopeChanged();
    emit notificationsChanged();
    emit transfersChanged();
    emit photosChanged();
    emit threadsChanged();
}

bool Backend::online(const QString &devId) const {
    const auto it = m_devices.constFind(devId);
    return it != m_devices.constEnd() && it->online;
}

QStringList Backend::targets() const {
    QStringList l;
    for (const auto &d : m_devices)
        if (d.online && inScope(d.id)) l << d.id;
    return l;
}

void Backend::forgetDevice(const QString &id) {
    auto it = m_devices.find(id);
    if (it == m_devices.end()) return;
    QWebSocket *s = it->sock;
    if (s) send(s, {{"type", "unpaired"}});
    dropSession(id);
    it = m_devices.find(id);
    it->sock = nullptr;
    it->online = false;
    for (int i = m_notifs.size() - 1; i >= 0; --i)
        if (m_notifs[i].toMap()["devId"].toString() == id) removeNotification(m_notifs[i].toMap()["full"].toString());
    m_photos.remove(id); m_photoNext.remove(id); m_threads.remove(id);
    removeWallpaper(m_devices[id]);
    m_devices.remove(id);
    if (s) s->close();
    if (id == m_usedTokenDevice) m_usedToken.clear();
    saveDevices();
    if (m_scope == id) setScope({});
    emit photosChanged(); emit threadsChanged();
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
    emit firewallChanged();   // relê o estado do ufw ao abrir o pareamento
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
    connect(s, &QWebSocket::pong, this, [this, s] { s->setProperty("seen", m_clock.elapsed()); });
    s->setProperty("devId", QString());
    s->setProperty("seen", m_clock.elapsed());
    QTimer::singleShot(10000, s, [s] { if (s->property("devId").toString().isEmpty()) s->close(); });
}

// Sem isto o PC só descobre que o celular saiu da rede quando o TCP desiste.
void Backend::heartbeat() {
    QList<QWebSocket *> dead;
    for (const auto &d : std::as_const(m_devices)) {
        if (!d.online || !d.sock) continue;
        if (m_clock.elapsed() - d.sock->property("seen").toLongLong() > kSilenceMs) dead << d.sock;
        else d.sock->ping();
    }
    for (QWebSocket *s : std::as_const(dead)) {
        qInfo() << "sem resposta, encerrando conexao";
        s->abort();
    }
}

void Backend::send(QWebSocket *s, const QJsonObject &o) {
    if (s) s->sendTextMessage(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

bool Backend::sendTo(const QString &devId, const QJsonObject &o) {
    if (!online(devId)) { emit info(tr("The device is offline")); return false; }
    send(m_devices[devId].sock, o);
    return true;
}

void Backend::onText(const QString &msg) {
    auto *s = qobject_cast<QWebSocket *>(sender());
    if (!s || msg.size() > 4000000) return;
    s->setProperty("seen", m_clock.elapsed());
    const auto o = QJsonDocument::fromJson(msg.toUtf8()).object();
    const QString id = s->property("devId").toString();
    if (id.isEmpty()) {
        if (o["type"].toString() == "hello") handleHello(s, o); else s->close();
        return;
    }
    auto it = m_devices.find(id);
    if (it != m_devices.end() && it->sock == s) handleMessage(*it, o);
}

void Backend::handleHello(QWebSocket *s, const QJsonObject &o) {
    const QString id = o["id"].toString(), name = o["name"].toString();
    const QString token = o["token"].toString(), secret = o["secret"].toString();
    if (id.isEmpty() || id.size() > 64 || id.contains('|')) { s->close(); return; }

    QWebSocket *old = m_devices.value(id).sock;

    if (!token.isEmpty() && !m_token.isEmpty() && constEq(token, m_token)
        && QDateTime::currentDateTimeUtc() < m_tokenExpiry) {
        Device d; d.id = id; d.name = name.left(64); d.secret = randomHex(32);
        if (old) dropSession(id);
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
    // conexão nova no lugar de uma que ainda parecia viva: o que estava em andamento morre com ela
    if (old && old != s) {
        dropSession(id);
        m_devices[id].sock = nullptr;
        m_devices[id].online = false;
        old->close();
    }
    Device &d = m_devices[id];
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
    sendPcWallpaper(s);
    emit devicesChanged();
}

// ---------- papel de parede do PC no aparelho ----------

// "Image" do Plasma é um arquivo ou a pasta de um pacote de papel de parede
static QString wallpaperFile(const QString &value) {
    const QString path = value.startsWith("file:") ? QUrl(value).toLocalFile() : value;
    if (!QFileInfo(path).isDir()) return path;
    for (const char *sub : {"/contents/images_dark", "/contents/images"}) {
        const auto files = QDir(path + sub).entryInfoList(QDir::Files, QDir::Size);
        if (!files.isEmpty()) return files.first().filePath();
    }
    return {};
}

void Backend::sendPcWallpaper(QWebSocket *s) {
    auto call = QDBusMessage::createMethodCall("org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "wallpaper");
    call << uint(0);   // tela principal
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, sock = QPointer<QWebSocket>(s)] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *w;
        if (!sock || reply.isError()) return;   // sem Plasma não há o que mandar
        QImageReader reader(wallpaperFile(reply.value().value("Image").toString()));
        reader.setAutoTransform(true);
        QSize size = reader.size();
        if (size.width() > 960) reader.setScaledSize(size.scaled(960, 960 * 4, Qt::KeepAspectRatio));
        QByteArray jpeg;
        QImage img;
        if (size.isValid() && reader.read(&img)) {
            QBuffer buf(&jpeg);
            img.save(&buf, "JPEG", 82);
        }
        // vazia (cor lisa, outro plugin) = o aparelho apaga a que tinha
        send(sock, {{"type", "pc_wallpaper"}, {"image", QString::fromLatin1(jpeg.toBase64())}});
    });
}

void Backend::onWallpaperChanged(uint screen) {
    if (screen != 0) return;
    for (const auto &d : std::as_const(m_devices))
        if (d.online && d.sock) sendPcWallpaper(d.sock);
}

// Tudo que depende da conexão atual de um aparelho.
void Backend::dropSession(const QString &devId) {
    abortTransfers(devId);
    endCast(devId);
    if (devId == m_monitorDev) stopMonitor();
    clearCall(devId);
}

void Backend::onDisconnected() {
    auto *s = qobject_cast<QWebSocket *>(sender());
    const QString id = s->property("devId").toString();
    const auto found = m_devices.constFind(id);
    if (found != m_devices.constEnd() && found->sock == s) {
        qInfo() << "desconectado:" << found->name << s->closeCode() << s->errorString();
        m_devices[id].online = false;
        m_devices[id].sock = nullptr;
        dropSession(id);
        emit devicesChanged();
    }
    s->deleteLater();
}

void Backend::handleMessage(Device &d, const QJsonObject &o) {
    const QString t = o["type"].toString();
    if (handleFeature(d, o)) return;
    if (t == "battery") {
        d.battery = o["level"].toInt(-1); d.charging = o["charging"].toBool();
        emit devicesChanged();
    } else if (t == "wallpaper") {
        const QByteArray b64 = o["image"].toString().toLatin1();
        if (o.contains("image") && b64.size() <= 2000000) setWallpaper(d, QByteArray::fromBase64(b64));
    } else if (t == "notif") {
        const QString action = o["action"].toString();
        if (action == "remove") removeNotification(d.id + "|" + o["key"].toString());
        else if (action == "active") {   // ao reconectar: some o que já foi dispensado no celular
            QStringList keys;
            for (const auto &k : o["keys"].toArray()) keys << d.id + "|" + k.toString();
            for (int i = m_notifs.size() - 1; i >= 0; --i) {
                const auto n = m_notifs[i].toMap();
                if (n["devId"].toString() == d.id && !keys.contains(n["full"].toString()))
                    removeNotification(n["full"].toString());
            }
        } else postNotification(d, o);
    } else if (t == "clipboard") {
        applyClipboard(o["text"].toString());
    } else if (t == "ping") {
        send(d.sock, {{"type", "pong"}});
    }
}

// ---------- notificações ----------
void Backend::loadMuted() {
    QFile f(m_cfgDir + "/muted.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    for (const auto &v : QJsonDocument::fromJson(f.readAll()).array()) m_muted << v.toString();
    emit mutedChanged();
}

void Backend::saveMuted() const {
    QSaveFile f(m_cfgDir + "/muted.json");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonArray::fromStringList(m_muted)).toJson());
    f.commit();
}

void Backend::muteApp(const QString &app) {
    if (app.isEmpty() || m_muted.contains(app)) return;
    m_muted << app;
    saveMuted();
    // some só do PC; no celular continuam lá
    for (int i = m_notifs.size() - 1; i >= 0; --i)
        if (m_notifs[i].toMap()["app"].toString() == app) removeNotification(m_notifs[i].toMap()["full"].toString());
    emit mutedChanged();
}

void Backend::unmuteApp(const QString &app) {
    if (!m_muted.removeAll(app)) return;
    saveMuted();
    emit mutedChanged();
}

QVariantList Backend::notifications() const {
    QVariantList l;
    for (const auto &v : m_notifs)
        if (inScope(v.toMap()["devId"].toString())) l << v;
    return l;
}

void Backend::postNotification(Device &d, const QJsonObject &o) {
    const QString key = o["key"].toString();
    const QString full = d.id + "|" + key;
    const QString app = o["app"].toString(), title = o["title"].toString(), text = o["text"].toString();
    const bool replyable = o["replyable"].toBool();
    const bool silent = o["silent"].toBool();   // reenvio ao reconectar: só entra na lista
    if (m_muted.contains(app)) return;

    if (!silent) {
        QStringList actions{"default", ""};
        if (replyable && m_inlineReply) actions << "inline-reply" << tr("Reply");
        QVariantMap hints{{"desktop-entry", "linuxlink"}};
        QDBusInterface ni(kNotifSvc, kNotifPath, kNotifSvc, QDBusConnection::sessionBus());
        // o corpo aceita marcação: sem escapar, quem manda a mensagem poderia injetar links
        QDBusReply<uint> r = ni.call("Notify", QString("%1 · %2").arg(app, d.name),
                                     m_keyToDbus.value(full, 0u), "phone", title.isEmpty() ? app : title,
                                     m_bodyMarkup ? text.toHtmlEscaped() : text, actions, hints, -1);
        if (r.isValid()) { m_keyToDbus[full] = r.value(); m_dbusToKey[r.value()] = full; }
    }

    const QVariantMap entry{{"uid", full}, {"full", full}, {"devId", d.id}, {"device", d.name}, {"app", app},
                            {"title", title}, {"text", text}, {"replyable", replyable},
                            {"time", QDateTime::currentDateTime().toString("HH:mm")}};
    int at = -1;
    for (int i = 0; i < m_notifs.size(); ++i)
        if (m_notifs[i].toMap()["full"].toString() == full) { at = i; break; }
    if (at >= 0 && silent) {
        QVariantMap kept = entry;
        kept["time"] = m_notifs[at].toMap()["time"];
        m_notifs[at] = kept;
    } else {
        if (at >= 0) m_notifs.removeAt(at);
        m_notifs.prepend(entry);
    }
    while (m_notifs.size() > 100) m_notifs.removeLast();
    emit notificationsChanged();
}

void Backend::removeNotification(const QString &full) {
    if (m_keyToDbus.contains(full)) {
        const uint id = m_keyToDbus.take(full);
        m_dbusToKey.remove(id);
        QDBusInterface ni(kNotifSvc, kNotifPath, kNotifSvc, QDBusConnection::sessionBus());
        ni.call(QDBus::NoBlock, "CloseNotification", id);
    }
    for (int i = 0; i < m_notifs.size(); ++i)
        if (m_notifs[i].toMap()["full"].toString() == full) {
            m_notifs.removeAt(i);
            emit notificationsChanged();
            break;
        }
}

void Backend::dismissNotification(const QString &full) {
    const int sep = full.indexOf('|');
    if (sep < 0) return;
    const QString devId = full.left(sep);
    if (online(devId)) send(m_devices[devId].sock, {{"type", "notif_dismiss"}, {"key", full.mid(sep + 1)}});
    removeNotification(full);
}

bool Backend::replyNotification(const QString &full, const QString &text) {
    const int sep = full.indexOf('|');
    if (sep < 0 || text.trimmed().isEmpty()) return false;
    return sendTo(full.left(sep), {{"type", "notif_reply"}, {"key", full.mid(sep + 1)}, {"text", text}});
}

void Backend::onNotifActionInvoked(uint id, const QString &action) {
    if (action == "answer" || action == "reject") {
        for (auto it = m_calls.constBegin(); it != m_calls.constEnd(); ++it)
            if (it->notif == id) { callAction(it.key(), action); return; }
    }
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
        for (const auto &d : std::as_const(m_devices))
            if (d.online) send(d.sock, {{"type", "clipboard"}, {"text", text}});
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

void Backend::copyFiles(const QString &devId, qint64 batch, const QString &path) {
    auto &copied = m_copied[devId];
    if (copied.first != batch) copied = {batch, {}};
    copied.second << QUrl::fromLocalFile(path);
    auto *mime = new QMimeData;
    mime->setUrls(copied.second);
    // uma imagem sozinha também cola direto em editores e conversas
    if (copied.second.size() == 1) {
        const QImage img(path);
        if (!img.isNull()) mime->setImageData(img);
    }
    m_ignoreClipUntil = QDateTime::currentDateTimeUtc().addMSecs(1500);
    m_clipHash.clear();
    KSystemClipboard::instance()->setMimeData(mime, QClipboard::Clipboard);
}

// ---------- firewall (ufw) ----------

// Faixas de rede local: assim trocar de roteador não volta a bloquear o aparelho.
static const QStringList kLocalNets{"192.168.0.0/16", "10.0.0.0/8", "172.16.0.0/12"};

static QString ufwPath() {
    return QStandardPaths::findExecutable("ufw", {"/usr/bin", "/usr/sbin", "/bin", "/sbin"});
}

bool Backend::firewallPending() const {
    if (m_firewallAllowed || ufwPath().isEmpty()) return false;
    QFile conf("/etc/ufw/ufw.conf");
    if (!conf.open(QIODevice::ReadOnly) || !conf.readAll().toLower().contains("\nenabled=yes")) return false;
    // Em muitas distribuições só o root lê as regras; aí oferece mesmo assim.
    QFile rules("/etc/ufw/user.rules");
    if (!rules.open(QIODevice::ReadOnly)) return true;
    const QByteArray all = rules.readAll();
    for (const QString &net : kLocalNets) {
        const QString tuple = QString("### tuple ### allow tcp %1 0.0.0.0/0 any %2 in").arg(port()).arg(net);
        if (!all.contains(tuple.toUtf8())) return true;
    }
    return false;
}

void Backend::allowFirewall() {
    if (m_firewallBusy) return;
    auto *p = new QProcess(this);
    auto done = [this, p](bool ok) {
        p->deleteLater();
        m_firewallBusy = false;
        m_firewallAllowed = ok;
        emit firewallChanged();
        emit info(ok ? tr("Port allowed in the firewall") : tr("The firewall was not changed"));
    };
    connect(p, &QProcess::finished, this, [done](int code, QProcess::ExitStatus st) {
        done(st == QProcess::NormalExit && code == 0);
    });
    connect(p, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) done(false);   // sem pkexec; os outros erros chegam em finished
    });
    m_firewallBusy = true;
    emit firewallChanged();
    // um pedido de senha só para as três regras
    const QString script = "ufw=$1; port=$2; shift 2; for net; do "
                           "\"$ufw\" allow from \"$net\" to any port \"$port\" proto tcp comment LinuxLink || exit 1; done";
    p->start("pkexec", QStringList{"/bin/sh", "-c", script, "sh", ufwPath(), QString::number(port())} + kLocalNets);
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
    // os sockets são filhos do servidor: desliga os sinais antes de destruir o resto
    for (const auto &d : std::as_const(m_devices))
        if (d.sock) d.sock->disconnect(this);
}
