// Transferência de arquivos, fotos, SMS, chamadas, espelhamento, segunda tela e cabo.
#include "Backend.h"
#include "VirtualMonitor.h"
#include "MirrorReceiver.h"
#include <QVideoSink>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QtEndian>

static constexpr qint64 kChunk = 256 * 1024;
static constexpr qint64 kMaxFile = 8LL * 1024 * 1024 * 1024;
static constexpr qint64 kMaxClip = 25 * 1024 * 1024;

// ---------- transferências ----------
QString Backend::downloadDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + "/LinuxLink";
}

// Onde ficam os arquivos do "Só copiar": colar um arquivo exige que ele exista em disco.
static QString copiedDir() {
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/copied";
}

static QString uniquePath(const QString &dir, QString name) {
    name = QFileInfo(name).fileName();
    while (name.startsWith('.')) name.remove(0, 1);
    if (name.isEmpty()) name = "file";
    const QFileInfo fi(name);
    QString path = dir + "/" + name;
    for (int i = 1; QFile::exists(path) || QFile::exists(path + ".part"); ++i)
        path = QString("%1/%2 (%3)%4").arg(dir, fi.completeBaseName()).arg(i)
                   .arg(fi.suffix().isEmpty() ? QString() : "." + fi.suffix());
    return path;
}

void Backend::setTransfer(const QString &key, const QString &devId, const QString &name, bool incoming,
                          double progress, const QString &state, const QString &path) {
    const bool active = state == "queued" || state == "sending" || state == "receiving";
    const QString label = state == "queued" ? tr("Queued") : state == "sending" ? tr("Sending")
        : state == "receiving" ? tr("Receiving") : state == "failed" ? tr("Failed")
        : state == "sent" ? tr("Sent") : state == "received" ? tr("Received") : tr("Cancelled");
    const QVariantMap m{{"uid", key}, {"devId", devId}, {"device", deviceName(devId)}, {"name", name},
                        {"incoming", incoming}, {"progress", progress}, {"state", label}, {"failed", state == "failed"}, {"path", path},
                        {"active", active}};
    for (int i = 0; i < m_transfers.size(); ++i)
        if (m_transfers[i].toMap()["uid"].toString() == key) { m_transfers[i] = m; emit transfersChanged(); return; }
    m_transfers.prepend(m);
    while (m_transfers.size() > 50) m_transfers.removeLast();
    emit transfersChanged();
}

QVariantList Backend::transfers() const {
    QVariantList l;
    for (const auto &v : m_transfers)
        if (inScope(v.toMap()["devId"].toString())) l << v;
    return l;
}

void Backend::startIncoming(const QString &devId, const QJsonObject &o) {
    Incoming in;
    in.name = o["name"].toString();
    in.purpose = o["purpose"].toString();
    in.size = qint64(o["size"].toDouble(-1));
    const bool clip = in.purpose == "clipboard";
    if (in.size < 0 || in.size > (clip ? kMaxClip : kMaxFile)) return;
    const QString key = devId + "|" + QString::number(o["tid"].toInt());
    if (!clip) {
        QString dir = downloadDir();
        if (in.purpose == "copy") {
            in.batch = qint64(o["batch"].toDouble());
            // limpa o que foi copiado há mais de um dia
            const auto old = QDir(copiedDir()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QFileInfo &d : old)
                if (d.lastModified().daysTo(QDateTime::currentDateTime()) >= 1) QDir(d.filePath()).removeRecursively();
            dir = copiedDir() + "/" + QString::number(in.batch);
        }
        QDir().mkpath(dir);
        in.path = uniquePath(dir, in.name);
        in.file = std::make_shared<QFile>(in.path + ".part");
        if (!in.file->open(QIODevice::WriteOnly)) { emit info(tr("Could not save %1").arg(in.name)); return; }
        setTransfer("in" + key, devId, QFileInfo(in.path).fileName(), true, 0, "receiving");
    }
    m_incoming.insert(key, in);
}

void Backend::onBinary(const QByteArray &data) {
    auto *s = qobject_cast<QWebSocket *>(sender());
    const QString devId = s ? s->property("devId").toString() : QString();
    if (devId.isEmpty() || data.size() < 4 || m_devices.value(devId).sock != s) return;
    s->setProperty("seen", m_clock.elapsed());
    const qint32 tid = qFromBigEndian<qint32>(data.constData());
    if (tid == 0) {   // vídeo do espelhamento
        const auto cast = m_casts.constFind(devId);
        if (cast != m_casts.constEnd()) cast->receiver->push(data.mid(4));
        return;
    }
    const QString key = devId + "|" + QString::number(tid);
    auto it = m_incoming.find(key);
    if (it == m_incoming.end()) return;
    const QByteArray chunk = data.mid(4);
    if (chunk.isEmpty()) return;
    const QString name = QFileInfo(it->path).fileName();
    const bool overflow = it->got + chunk.size() > it->size;
    if (overflow || (it->file && it->file->write(chunk) != chunk.size())) {
        if (it->file) {
            it->file->remove();
            setTransfer("in" + key, devId, name, true, 0, "failed");
            if (!overflow) emit info(tr("Not enough space to save %1").arg(name));
        }
        m_incoming.erase(it);
        send(s, {{"type", "file_cancel"}, {"tid", tid}});
        return;
    }
    const int before = int(it->got * 50 / it->size);
    it->got += chunk.size();
    if (!it->file) it->buffer += chunk;
    else if (int(it->got * 50 / it->size) != before)
        setTransfer("in" + key, devId, name, true, double(it->got) / it->size, "receiving");
}

void Backend::finishIncoming(const QString &devId, int tid) {
    const QString key = devId + "|" + QString::number(tid);
    auto it = m_incoming.find(key);
    if (it == m_incoming.end()) return;
    const Incoming in = *it;
    m_incoming.erase(it);
    if (in.purpose == "clipboard") { if (in.got == in.size) applyClipboardImage(in.buffer); return; }
    const bool flushed = in.file->flush();
    in.file->close();
    const QString name = QFileInfo(in.path).fileName();
    if (!flushed || in.got != in.size || !in.file->rename(in.path)) {
        in.file->remove();
        setTransfer("in" + key, devId, name, true, 0, "failed");
        return;
    }
    setTransfer("in" + key, devId, name, true, 1, "received", in.path);
    if (in.purpose == "copy") {
        copyFiles(devId, in.batch, in.path);
        emit info(tr("Copied: %1").arg(name));
        return;
    }
    emit info((in.purpose == "photo" ? tr("Photo saved: %1") : tr("File received: %1")).arg(name));
}

void Backend::queueData(const QString &devId, const QString &name, const QString &mime, const QString &purpose,
                        const QString &path, const QByteArray &data) {
    Outgoing out;
    out.devId = devId; out.name = name; out.mime = mime; out.purpose = purpose; out.path = path;
    out.tid = m_nextTid++;
    out.key = "out" + QString::number(out.tid);
    if (path.isEmpty()) { out.data = data; out.size = data.size(); }
    else {
        out.file = std::make_shared<QFile>(path);
        if (!out.file->open(QIODevice::ReadOnly)) { emit info(tr("Could not read %1").arg(name)); return; }
        out.size = out.file->size();
        setTransfer(out.key, devId, name, false, 0, "queued", path);
    }
    m_outgoing.append(out);
    m_pump.start();
}

void Backend::sendFiles(const QList<QUrl> &urls) {
    const QStringList to = targets();
    if (to.isEmpty()) { emit info(tr("No device connected")); return; }
    QMimeDatabase db;
    for (const QUrl &u : urls) {
        const QFileInfo fi(u.toLocalFile());
        if (!fi.isFile()) { emit info(tr("Only files can be sent (not folders)")); continue; }
        for (const QString &id : to)
            queueData(id, fi.fileName(), db.mimeTypeForFile(fi).name(), "file", fi.absoluteFilePath(), {});
    }
}

// Um bloco por aparelho a cada passada, para os envios andarem em paralelo.
void Backend::pumpTransfers() {
    if (m_outgoing.isEmpty()) { m_pump.stop(); return; }
    QSet<QString> served;
    for (int i = 0; i < m_outgoing.size(); ++i) {
        Outgoing &o = m_outgoing[i];
        if (served.contains(o.devId)) continue;
        served.insert(o.devId);
        const auto fail = [&] {
            if (o.file) setTransfer(o.key, o.devId, o.name, false, 0, "failed", o.path);
            m_outgoing.removeAt(i--);
        };
        if (!online(o.devId)) { fail(); continue; }
        QWebSocket *s = m_devices[o.devId].sock;
        if (s->bytesToWrite() > 2 * 1024 * 1024) continue;   // espera a rede escoar
        if (!o.started) {
            send(s, {{"type", "file_start"}, {"tid", o.tid}, {"name", o.name}, {"mime", o.mime},
                     {"purpose", o.purpose}, {"size", double(o.size)}});
            o.started = true;
        }
        if (o.sent < o.size) {
            const QByteArray chunk = o.file ? o.file->read(kChunk) : o.data.mid(o.sent, kChunk);
            if (chunk.isEmpty()) {   // o arquivo encolheu no meio do caminho
                send(s, {{"type", "file_end"}, {"tid", o.tid}});
                fail();
                continue;
            }
            QByteArray frame(4, 0);
            qToBigEndian<qint32>(o.tid, frame.data());
            s->sendBinaryMessage(frame + chunk);
            const int before = int(o.sent * 50 / o.size);
            o.sent += chunk.size();
            if (o.file && int(o.sent * 50 / o.size) != before)
                setTransfer(o.key, o.devId, o.name, false, double(o.sent) / o.size, "sending", o.path);
        }
        if (o.sent >= o.size) {
            send(s, {{"type", "file_end"}, {"tid", o.tid}});
            if (o.file) setTransfer(o.key, o.devId, o.name, false, 1, "sent", o.path);
            m_outgoing.removeAt(i--);
        }
    }
}

void Backend::cancelTransfer(const QString &key) {
    for (int i = 0; i < m_outgoing.size(); ++i) {
        const Outgoing o = m_outgoing[i];
        if (o.key != key) continue;
        // o celular descarta o que recebeu porque o tamanho não confere
        if (o.started && online(o.devId)) send(m_devices[o.devId].sock, {{"type", "file_end"}, {"tid", o.tid}});
        m_outgoing.removeAt(i);
        setTransfer(key, o.devId, o.name, false, 0, "cancelled", o.path);
        return;
    }
    if (!key.startsWith("in")) return;
    const auto it = m_incoming.find(key.mid(2));
    if (it == m_incoming.end() || !it->file) return;
    const QString devId = it.key().section('|', 0, 0);
    const int tid = it.key().section('|', 1).toInt();
    const QString name = QFileInfo(it->path).fileName();
    it->file->remove();
    m_incoming.erase(it);
    if (online(devId)) send(m_devices[devId].sock, {{"type", "file_cancel"}, {"tid", tid}});
    setTransfer(key, devId, name, true, 0, "cancelled");
}

void Backend::abortTransfers(const QString &devId) {
    for (auto it = m_incoming.begin(); it != m_incoming.end();) {
        if (!it.key().startsWith(devId + "|")) { ++it; continue; }
        if (it->file) {
            it->file->remove();
            setTransfer("in" + it.key(), devId, QFileInfo(it->path).fileName(), true, 0, "failed");
        }
        it = m_incoming.erase(it);
    }
    for (int i = m_outgoing.size() - 1; i >= 0; --i) {
        const Outgoing o = m_outgoing[i];
        if (o.devId != devId) continue;
        m_outgoing.removeAt(i);
        if (o.file) setTransfer(o.key, devId, o.name, false, 0, "failed", o.path);
    }
}

void Backend::openPath(const QString &path) {
    if (!path.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// ---------- fotos ----------
// Junta as listas dos aparelhos selecionados, mais recentes primeiro.
static QVariantList merged(const QHash<QString, QVariantList> &byDevice, const QString &scope) {
    QVariantList l;
    QStringList ids = byDevice.keys();
    ids.sort();
    for (const QString &id : std::as_const(ids))
        if (scope.isEmpty() || scope == id) l += byDevice[id];
    std::stable_sort(l.begin(), l.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["date"].toDouble() > b.toMap()["date"].toDouble();
    });
    return l;
}

QVariantList Backend::photos() const { return merged(m_photos, m_scope); }
QVariantList Backend::threads() const { return merged(m_threads, m_scope); }

void Backend::requestPhotos(bool more) {
    const QStringList to = targets();
    if (to.isEmpty()) { emit info(tr("No device connected")); return; }
    for (const QString &id : to) {
        if (!more) { m_photos.remove(id); m_photoNext.remove(id); }
        send(m_devices[id].sock, {{"type", "photos_request"}, {"offset", m_photoNext.value(id)}, {"limit", 40}});
    }
    if (!more) emit photosChanged();
}

void Backend::previewPhoto(const QString &devId, const QString &photoId) {
    m_preview = {{"uid", devId + "|" + photoId}, {"data", ""}, {"name", ""}, {"size", 0}};
    emit previewChanged();
    sendTo(devId, {{"type", "photo_preview"}, {"id", photoId}});
}

void Backend::fetchPhoto(const QString &devId, const QString &photoId) {
    if (sendTo(devId, {{"type", "photo_get"}, {"id", photoId}})) emit info(tr("Downloading photo…"));
}

// ---------- SMS e chamadas ----------
void Backend::requestThreads() {
    for (const QString &id : targets()) send(m_devices[id].sock, {{"type", "sms_threads_request"}});
}

void Backend::openThread(const QString &devId, const QString &thread) {
    m_openDev = devId;
    m_openThread = thread;
    m_messages.clear(); emit messagesChanged();
    sendTo(devId, {{"type", "sms_messages_request"}, {"thread", thread}});
}

void Backend::closeThread() {
    m_openDev.clear();
    m_openThread.clear();
    m_messages.clear();
    emit messagesChanged();
}

bool Backend::sendSms(const QString &devId, const QString &address, const QString &body) {
    if (address.trimmed().isEmpty() || body.trimmed().isEmpty()) return false;
    return sendTo(devId, {{"type", "sms_send"}, {"address", address.trimmed()}, {"body", body}});
}

void Backend::dial(const QString &devId, const QString &number) {
    if (!number.trimmed().isEmpty()) sendTo(devId, {{"type", "dial"}, {"number", number.trimmed()}});
}

void Backend::callAction(const QString &devId, const QString &action) {
    sendTo(devId, {{"type", "call_action"}, {"action", action}});
}

QVariantList Backend::calls() const {
    QVariantList l;
    for (auto it = m_calls.constBegin(); it != m_calls.constEnd(); ++it)
        l << QVariantMap{{"device", it.key()}, {"deviceName", deviceName(it.key())}, {"state", it->state}, {"who", it->who}};
    return l;
}

void Backend::clearCall(const QString &devId) {
    const auto it = m_calls.find(devId);
    if (it == m_calls.end()) return;
    if (it->notif) {
        QDBusInterface ni("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                          "org.freedesktop.Notifications", QDBusConnection::sessionBus());
        ni.call(QDBus::NoBlock, "CloseNotification", it->notif);
    }
    m_calls.erase(it);
    emit callsChanged();
}

void Backend::handleCall(Device &d, const QJsonObject &o) {
    const QString state = o["state"].toString();
    if (state == "idle") { clearCall(d.id); return; }
    const QString who = o["name"].toString().isEmpty() ? o["number"].toString() : o["name"].toString();
    Call &c = m_calls[d.id];
    c.state = state;
    c.who = who.isEmpty() ? tr("Unknown number") : who;
    QStringList actions;
    if (state == "ringing") actions = {"answer", tr("Answer"), "reject", tr("Decline")};
    else actions = {"reject", tr("Hang up")};
    QDBusInterface ni("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                      "org.freedesktop.Notifications", QDBusConnection::sessionBus());
    QDBusReply<uint> r = ni.call("Notify", "LinuxLink · " + d.name, c.notif, "call-start",
        state == "ringing" ? tr("Incoming call") : tr("On a call"), m_bodyMarkup ? c.who.toHtmlEscaped() : c.who, actions,
        QVariantMap{{"desktop-entry", "linuxlink"}, {"urgency", QVariant::fromValue<uchar>(2)}}, 0);
    if (r.isValid()) c.notif = r.value();
    emit callsChanged();
}

bool Backend::handleFeature(Device &d, const QJsonObject &o) {
    const QString t = o["type"].toString();
    if (t == "cast_start") beginCast(d.id, o);
    else if (t == "cast_stop") endCast(d.id);
    else if (t == "mon_start") startMonitor(d.id, o["width"].toInt(), o["height"].toInt());
    else if (t == "mon_stop") { if (d.id == m_monitorDev) stopMonitor(); }
    else if (t == "mon_input") { if (d.id == m_monitorDev) m_input.handle(o); }
    else if (t == "file_start") startIncoming(d.id, o);
    else if (t == "file_end") finishIncoming(d.id, o["tid"].toInt());
    else if (t == "photos") {
        const int offset = o["offset"].toInt();
        if (offset != m_photoNext.value(d.id)) return true;   // resposta de um pedido antigo
        QVariantList &list = m_photos[d.id];
        QSet<QString> have;
        for (const auto &v : std::as_const(list)) have.insert(v.toMap()["id"].toString());
        const QJsonArray items = o["items"].toArray();
        for (const auto &v : items) {
            QVariantMap m = v.toObject().toVariantMap();
            const QString id = m["id"].toString();
            if (have.contains(id)) continue;
            m["uid"] = d.id + "|" + id;
            m["devId"] = d.id;
            m["device"] = d.name;
            m["date"] = m["date"].toDouble();
            list << m;
        }
        m_photoNext[d.id] = o["next"].toInt(offset + int(items.size()));
        emit photosChanged();
    } else if (t == "photo_preview") {
        if (m_preview.value("uid").toString() != d.id + "|" + o["id"].toString()) return true;
        QVariantMap m = o.toVariantMap();
        m["uid"] = m_preview.value("uid");
        m_preview = m;
        emit previewChanged();
    } else if (t == "sms_threads") {
        QVariantList list;
        for (const auto &v : o["items"].toArray()) {
            QVariantMap m = v.toObject().toVariantMap();
            m["uid"] = d.id + "|" + m["thread"].toString();
            m["devId"] = d.id;
            m["device"] = d.name;
            m["date"] = m["date"].toDouble();
            list << m;
        }
        m_threads[d.id] = list;
        emit threadsChanged();
    } else if (t == "sms_messages") {
        if (d.id != m_openDev || o["thread"].toString() != m_openThread) return true;
        m_messages = o["items"].toArray().toVariantList();
        emit messagesChanged();
    } else if (t == "sms_changed") {
        if (!m_threads.contains(d.id)) return true;
        send(d.sock, {{"type", "sms_threads_request"}});
        if (d.id == m_openDev && !m_openThread.isEmpty())
            send(d.sock, {{"type", "sms_messages_request"}, {"thread", m_openThread}});
    } else if (t == "unavailable") {
        emit info(d.name + ": " + o["message"].toString(tr("Missing permission on the phone")));
    } else if (t == "call") {
        handleCall(d, o);
    } else {
        return false;
    }
    return true;
}

// ---------- monitor virtual ----------
void Backend::openMonitor(const QString &devId) { sendTo(devId, {{"type", "mon_open"}}); }
void Backend::closeMonitor() { stopMonitor(tr("Stopped on the PC")); }

void Backend::startMonitor(const QString &devId, int width, int height) {
    // o mesmo aparelho pedindo de novo (tela recriada) não é motivo de aviso
    if (m_monitorDev == devId) { m_monitorDev.clear(); if (m_monitor) m_monitor->stop(); m_input.destroy(); }
    else stopMonitor(tr("Another device took over the second screen"));
    if (!m_monitor) {
        const QString cfg = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        m_monitor = new VirtualMonitor(cfg + "/screencast.token", this);
        connect(m_monitor, &VirtualMonitor::screenReady, this, [this](const QString &name) {
            if (m_input.create()) m_input.mapTo(name);
            else emit info(tr("No access to /dev/uinput: touch and pen disabled"));
        });
        connect(m_monitor, &VirtualMonitor::ready, this, [this](int w, int h) {
            if (!m_devices.contains(m_monitorDev)) return;
            m_waitKeyframe = true;
            send(m_devices[m_monitorDev].sock, {{"type", "mon_ready"}, {"width", w}, {"height", h}});
        });
        connect(m_monitor, &VirtualMonitor::frame, this, [this](const QByteArray &data, bool key) {
            const auto it = m_devices.constFind(m_monitorDev);
            if (it == m_devices.constEnd() || !it->online) return;
            // rede atrasada: descarta quadros e recomeça no próximo quadro-chave
            if (it->sock->bytesToWrite() > 3 * 1024 * 1024) m_waitKeyframe = true;
            if (m_waitKeyframe && (!key || it->sock->bytesToWrite() > 1024 * 1024)) return;
            m_waitKeyframe = false;
            it->sock->sendBinaryMessage(QByteArray(4, 0) + data);   // tid 0 = vídeo
        });
        connect(m_monitor, &VirtualMonitor::failed, this, [this](const QString &why) { stopMonitor(why); });
    }
    m_monitorDev = devId;
    emit monitorChanged();
    // formato do celular, em múltiplos de 8, no máximo 2400 de largura
    width = qBound(640, width, 3840);
    height = qBound(360, height, 2160);
    if (width > 2400) { height = height * 2400 / width; width = 2400; }
    // pelo cabo há banda de sobra: imagem mais nítida
    m_monitor->start(QSize(width & ~7, height & ~7), viaUsb(m_devices[devId]) ? 35000 : 14000);
    emit info(tr("Creating the second screen… confirm the Plasma dialog if it appears"));
}

void Backend::stopMonitor(const QString &reason) {
    if (m_monitorDev.isEmpty()) return;
    const QString dev = m_monitorDev;
    m_monitorDev.clear();
    if (m_monitor) m_monitor->stop();
    m_input.destroy();
    if (online(dev)) send(m_devices[dev].sock, {{"type", "mon_stopped"}, {"reason", reason}});
    if (!reason.isEmpty()) emit info(reason);
    emit monitorChanged();
}

// ---------- cabo USB (opcional: só age se o aparelho já estiver com depuração ligada) ----------
bool Backend::viaUsb(const Device &d) const {
    return d.online && d.sock && d.sock->peerAddress().isLoopback();
}

// Trocar de conexão derruba o que está em andamento: melhor esperar.
bool Backend::busy(const QString &devId) const {
    if (devId == m_monitorDev || m_casts.contains(devId) || m_calls.contains(devId)) return true;
    for (const auto &o : m_outgoing)
        if (o.devId == devId) return true;
    for (auto it = m_incoming.constBegin(); it != m_incoming.constEnd(); ++it)
        if (it.key().startsWith(devId + "|")) return true;
    return false;
}

void Backend::pollUsb() {
    if (m_usbPolling) return;
    m_usbPolling = true;
    auto *p = new QProcess(this);
    connect(p, &QProcess::errorOccurred, this, [this, p] { m_usbPolling = false; m_usbTimer.stop(); p->deleteLater(); });
    connect(p, &QProcess::finished, this, [this, p] {
        m_usbPolling = false;
        QStringList present;
        for (const QString &line : QString::fromUtf8(p->readAllStandardOutput()).split('\n')) {
            const QString serial = line.section('\t', 0, 0);
            // seriais com ':' ou "._adb" são conexões pela rede
            if (line.endsWith("\tdevice") && !serial.contains(':') && !serial.contains("._adb")) present << serial;
        }
        p->deleteLater();
        for (const QString &s : m_usb.keys())
            if (!present.contains(s)) { m_usb.remove(s); m_usbAsked.removeAll(s); }
        for (const QString &s : present) {
            if (!m_usb.contains(s)) { setupUsb(s); continue; }
            // túnel pronto: pede para o celular trocar o Wi-Fi pelo cabo
            if (m_usbAsked.contains(s)) continue;
            for (const auto &d : std::as_const(m_devices))
                if (d.online && d.model == m_usb[s] && !viaUsb(d) && !busy(d.id)) {
                    m_usbAsked << s;
                    send(d.sock, {{"type", "use_usb"}});
                }
        }
    });
    p->start("adb", {"devices"});
}

void Backend::setupUsb(const QString &serial) {
    if (m_usbBusy.contains(serial)) return;
    m_usbBusy << serial;
    const QString port = "tcp:" + QString::number(m_server->serverPort());
    auto *rev = new QProcess(this);
    connect(rev, &QProcess::finished, this, [this, rev, serial](int code) {
        rev->deleteLater();
        if (code != 0) { m_usbBusy.removeAll(serial); return; }
        auto *model = new QProcess(this);
        connect(model, &QProcess::finished, this, [this, model, serial] {
            const QString name = QString::fromUtf8(model->readAllStandardOutput()).trimmed();
            model->deleteLater();
            m_usbBusy.removeAll(serial);
            m_usb.insert(serial, name);
            qInfo() << "USB pronto:" << name;
        });
        model->start("adb", {"-s", serial, "shell", "getprop", "ro.product.model"});
    });
    rev->start("adb", {"-s", serial, "reverse", port, port});
}

// ---------- espelhamento sem fio ----------
QVariantMap Backend::casts() const {
    QVariantMap m;
    for (auto it = m_casts.constBegin(); it != m_casts.constEnd(); ++it) m.insert(it.key(), it->info);
    return m;
}

void Backend::setCastSink(const QString &devId, QVideoSink *sink) {
    const auto it = m_casts.constFind(devId);
    if (it != m_casts.constEnd()) it->receiver->setSink(sink);
}

void Backend::startCast() {
    const QStringList to = targets();
    if (to.isEmpty()) { emit info(tr("No device connected")); return; }
    for (const QString &id : to)
        if (!m_casts.contains(id)) send(m_devices[id].sock, {{"type", "cast_request"}});
    emit info(tr("Confirm the broadcast on the device screen"));
}

void Backend::beginCast(const QString &devId, const QJsonObject &o) {
    const bool isNew = !m_casts.contains(devId);
    Cast &c = m_casts[devId];
    if (isNew) {
        c.receiver = new MirrorReceiver(this);
        c.receiver->start();
    }
    // repetido quando o celular gira ou o controle fica pronto
    c.info = {{"name", deviceName(devId)}, {"width", o["width"].toInt()},
              {"height", o["height"].toInt()}, {"control", o["control"].toBool()}};
    emit castsChanged();
    if (isNew) { m_castOrder << devId; emit castIdsChanged(); }
}

void Backend::endCast(const QString &devId) {
    const auto it = m_casts.find(devId);
    if (it == m_casts.end()) return;
    it->receiver->stop();
    it->receiver->deleteLater();
    m_casts.erase(it);
    m_castOrder.removeAll(devId);
    emit castIdsChanged();
    emit castsChanged();
}

void Backend::stopCast(const QString &devId) {
    if (!m_casts.contains(devId)) return;
    if (online(devId)) send(m_devices[devId].sock, {{"type", "cast_end"}});
    endCast(devId);
}

void Backend::stopAllCasts() {
    const QStringList ids = m_castOrder;
    for (const QString &id : ids)
        if (inScope(id)) stopCast(id);
}

void Backend::castGesture(const QString &devId, const QVariantList &points, int ms) {
    if (m_casts.contains(devId) && online(devId))
        send(m_devices[devId].sock, {{"type", "cast_input"}, {"k", "gesture"}, {"p", QJsonArray::fromVariantList(points)}, {"ms", ms}});
}
void Backend::castAction(const QString &devId, const QString &action) {
    if (m_casts.contains(devId) && online(devId)) send(m_devices[devId].sock, {{"type", "cast_input"}, {"k", action}});
}
void Backend::castText(const QString &devId, const QString &text) {
    if (m_casts.contains(devId) && online(devId))
        send(m_devices[devId].sock, {{"type", "cast_input"}, {"k", "text"}, {"text", text}});
}
