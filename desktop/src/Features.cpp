// Transferência de arquivos, fotos, SMS, chamadas, espelhamento e seleção de aparelho.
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
#include <QStandardPaths>
#include <QtEndian>

static constexpr qint64 kChunk = 256 * 1024;
static constexpr qint64 kMaxFile = 8LL * 1024 * 1024 * 1024;
static constexpr qint64 kMaxClip = 25 * 1024 * 1024;

// ---------- aparelho atual ----------
void Backend::setCurrentDevice(const QString &id) {
    if (id == m_current) return;
    m_current = id;
    m_photos.clear(); m_threads.clear(); m_messages.clear(); m_openThread.clear();
    emit currentChanged(); emit devicesChanged();
    emit photosChanged(); emit threadsChanged(); emit messagesChanged();
}

void Backend::pickCurrent() {
    if (m_devices.contains(m_current) && m_devices[m_current].online) return;
    for (const auto &d : std::as_const(m_devices))
        if (d.online) { setCurrentDevice(d.id); return; }
    if (!m_devices.contains(m_current))
        setCurrentDevice(m_devices.isEmpty() ? QString() : m_devices.begin()->id);
}

QVariantMap Backend::current() const {
    const auto it = m_devices.constFind(m_current);
    if (it == m_devices.constEnd()) return {{"id", ""}, {"name", ""}, {"online", false}, {"battery", -1}, {"charging", false}, {"usb", false}};
    return {{"id", it->id}, {"name", it->name}, {"online", it->online}, {"battery", it->battery}, {"charging", it->charging}, {"usb", viaUsb(*it)}};
}

void Backend::sendCurrent(const QJsonObject &o) {
    const auto it = m_devices.constFind(m_current);
    if (it != m_devices.constEnd() && it->online) send(it->sock, o);
    else emit info("O celular está offline");
}

// ---------- transferências ----------
QString Backend::downloadDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + "/LinuxLink";
}

static QString uniquePath(const QString &dir, QString name) {
    name = QFileInfo(name).fileName();
    while (name.startsWith('.')) name.remove(0, 1);
    if (name.isEmpty()) name = "arquivo";
    const QFileInfo fi(name);
    QString path = dir + "/" + name;
    for (int i = 1; QFile::exists(path); ++i)
        path = QString("%1/%2 (%3)%4").arg(dir, fi.completeBaseName()).arg(i)
                   .arg(fi.suffix().isEmpty() ? QString() : "." + fi.suffix());
    return path;
}

void Backend::setTransfer(const QString &key, const QString &name, bool incoming, double progress,
                          const QString &state, const QString &path) {
    const QVariantMap m{{"key", key}, {"name", name}, {"incoming", incoming}, {"progress", progress},
                        {"state", state}, {"path", path}};
    for (int i = 0; i < m_transfers.size(); ++i)
        if (m_transfers[i].toMap()["key"].toString() == key) { m_transfers[i] = m; emit transfersChanged(); return; }
    m_transfers.prepend(m);
    while (m_transfers.size() > 50) m_transfers.removeLast();
    emit transfersChanged();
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
        QDir().mkpath(downloadDir());
        in.path = uniquePath(downloadDir(), in.name);
        in.file = std::make_shared<QFile>(in.path + ".part");
        if (!in.file->open(QIODevice::WriteOnly)) { emit info("Não consegui salvar " + in.name); return; }
        setTransfer("in" + key, QFileInfo(in.path).fileName(), true, 0, "Recebendo");
    }
    m_incoming.insert(key, in);
}

void Backend::onBinary(const QByteArray &data) {
    auto *s = qobject_cast<QWebSocket *>(sender());
    const QString devId = s ? s->property("devId").toString() : QString();
    if (devId.isEmpty() || data.size() < 4) return;
    const qint32 tid = qFromBigEndian<qint32>(data.constData());
    if (tid == 0) {   // vídeo do espelhamento
        if (devId == m_castDev && m_mirror) m_mirror->push(data.mid(4));
        return;
    }
    const QString key = devId + "|" + QString::number(tid);
    auto it = m_incoming.find(key);
    if (it == m_incoming.end()) return;
    const QByteArray chunk = data.mid(4);
    if (it->got + chunk.size() > it->size) { if (it->file) it->file->remove(); m_incoming.erase(it); return; }
    const int before = it->size ? int(it->got * 50 / it->size) : 0;
    it->got += chunk.size();
    if (it->file) it->file->write(chunk); else it->buffer += chunk;
    if (it->file && int(it->got * 50 / it->size) != before)
        setTransfer("in" + key, QFileInfo(it->path).fileName(), true, double(it->got) / it->size, "Recebendo");
}

void Backend::finishIncoming(const QString &devId, int tid) {
    const QString key = devId + "|" + QString::number(tid);
    auto it = m_incoming.find(key);
    if (it == m_incoming.end()) return;
    const Incoming in = *it;
    m_incoming.erase(it);
    if (in.purpose == "clipboard") { if (in.got == in.size) applyClipboardImage(in.buffer); return; }
    in.file->close();
    const QString name = QFileInfo(in.path).fileName();
    if (in.got != in.size || !in.file->rename(in.path)) {
        in.file->remove();
        setTransfer("in" + key, name, true, 0, "Falhou");
        return;
    }
    setTransfer("in" + key, name, true, 1, "Recebido", in.path);
    emit info((in.purpose == "photo" ? "Foto salva: " : "Arquivo recebido: ") + name);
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
        if (!out.file->open(QIODevice::ReadOnly)) { emit info("Não consegui ler " + name); return; }
        out.size = out.file->size();
        setTransfer(out.key, name, false, 0, "Na fila", path);
    }
    m_outgoing.append(out);
    m_pump.start();
}

void Backend::sendFiles(const QList<QUrl> &urls) {
    if (!current()["online"].toBool()) { emit info("O celular está offline"); return; }
    QMimeDatabase db;
    for (const QUrl &u : urls) {
        const QFileInfo fi(u.toLocalFile());
        if (!fi.isFile()) { emit info("Só dá para enviar arquivos (não pastas)"); continue; }
        queueData(m_current, fi.fileName(), db.mimeTypeForFile(fi).name(), "file", fi.absoluteFilePath(), {});
    }
}

void Backend::pumpTransfers() {
    if (m_outgoing.isEmpty()) { m_pump.stop(); return; }
    Outgoing &o = m_outgoing.first();
    const auto dev = m_devices.constFind(o.devId);
    if (dev == m_devices.constEnd() || !dev->online) {
        if (o.file) setTransfer(o.key, o.name, false, 0, "Falhou", o.path);
        m_outgoing.removeFirst();
        return;
    }
    QWebSocket *s = dev->sock;
    if (s->bytesToWrite() > 2 * 1024 * 1024) return;   // espera a rede escoar
    if (!o.started) {
        send(s, {{"type", "file_start"}, {"tid", o.tid}, {"name", o.name}, {"mime", o.mime},
                 {"purpose", o.purpose}, {"size", double(o.size)}});
        o.started = true;
    }
    if (o.sent < o.size) {
        const QByteArray chunk = o.file ? o.file->read(kChunk) : o.data.mid(o.sent, kChunk);
        if (chunk.isEmpty()) { m_outgoing.removeFirst(); return; }
        QByteArray frame(4, 0);
        qToBigEndian<qint32>(o.tid, frame.data());
        s->sendBinaryMessage(frame + chunk);
        const int before = int(o.sent * 50 / o.size);
        o.sent += chunk.size();
        if (o.file && int(o.sent * 50 / o.size) != before)
            setTransfer(o.key, o.name, false, double(o.sent) / o.size, "Enviando", o.path);
    }
    if (o.sent >= o.size) {
        send(s, {{"type", "file_end"}, {"tid", o.tid}});
        if (o.file) setTransfer(o.key, o.name, false, 1, "Enviado", o.path);
        m_outgoing.removeFirst();
    }
}

void Backend::abortTransfers(const QString &devId) {
    for (auto it = m_incoming.begin(); it != m_incoming.end();) {
        if (!it.key().startsWith(devId + "|")) { ++it; continue; }
        if (it->file) {
            it->file->remove();
            setTransfer("in" + it.key(), QFileInfo(it->path).fileName(), true, 0, "Falhou");
        }
        it = m_incoming.erase(it);
    }
}

void Backend::openPath(const QString &path) {
    if (!path.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// ---------- fotos, SMS, chamadas ----------
void Backend::requestPhotos(bool more) {
    if (!more) { m_photos.clear(); emit photosChanged(); }
    sendCurrent({{"type", "photos_request"}, {"offset", int(m_photos.size())}, {"limit", 40}});
}
void Backend::previewPhoto(const QString &photoId) {
    m_preview = {{"id", photoId}, {"data", ""}, {"name", ""}, {"size", 0}};
    emit previewChanged();
    sendCurrent({{"type", "photo_preview"}, {"id", photoId}});
}
void Backend::fetchPhoto(const QString &photoId) {
    sendCurrent({{"type", "photo_get"}, {"id", photoId}});
    emit info("Baixando foto…");
}
void Backend::requestThreads() { sendCurrent({{"type", "sms_threads_request"}}); }
void Backend::openThread(const QString &thread) {
    m_openThread = thread;
    m_messages.clear(); emit messagesChanged();
    sendCurrent({{"type", "sms_messages_request"}, {"thread", thread}});
}
void Backend::sendSms(const QString &address, const QString &body) {
    if (address.trimmed().isEmpty() || body.trimmed().isEmpty()) return;
    sendCurrent({{"type", "sms_send"}, {"address", address.trimmed()}, {"body", body}});
}
void Backend::dial(const QString &number) {
    if (!number.trimmed().isEmpty()) sendCurrent({{"type", "dial"}, {"number", number.trimmed()}});
}
void Backend::callAction(const QString &action) {
    const QString id = m_call.value("device").toString();
    if (m_devices.contains(id)) send(m_devices[id].sock, {{"type", "call_action"}, {"action", action}});
}

bool Backend::handleFeature(Device &d, const QJsonObject &o) {
    const QString t = o["type"].toString();
    if (t == "cast_start") beginCast(d.id, o);
    else if (t == "cast_stop") { if (d.id == m_castDev) endCast(); }
    else if (t == "mon_start") startMonitor(d.id, o["width"].toInt(), o["height"].toInt());
    else if (t == "mon_stop") { if (d.id == m_monitorDev) stopMonitor(); }
    else if (t == "mon_input") { if (d.id == m_monitorDev) m_input.handle(o); }
    else if (t == "file_start") startIncoming(d.id, o);
    else if (t == "file_end") finishIncoming(d.id, o["tid"].toInt());
    else if (t == "photos") {
        if (d.id != m_current || o["offset"].toInt() > m_photos.size()) return true;
        if (o["offset"].toInt() == m_photos.size()) {
            for (const auto &v : o["items"].toArray()) m_photos << v.toObject().toVariantMap();
            emit photosChanged();
        }
    } else if (t == "photo_preview") {
        if (d.id != m_current || o["id"].toString() != m_preview.value("id").toString()) return true;
        m_preview = o.toVariantMap();
        emit previewChanged();
    } else if (t == "sms_threads") {
        if (d.id != m_current) return true;
        m_threads = o["items"].toArray().toVariantList();
        emit threadsChanged();
    } else if (t == "sms_messages") {
        if (d.id != m_current || o["thread"].toString() != m_openThread) return true;
        m_messages = o["items"].toArray().toVariantList();
        emit messagesChanged();
    } else if (t == "sms_changed") {
        if (d.id != m_current || m_threads.isEmpty()) return true;
        send(d.sock, {{"type", "sms_threads_request"}});
        if (!m_openThread.isEmpty()) send(d.sock, {{"type", "sms_messages_request"}, {"thread", m_openThread}});
    } else if (t == "unavailable") {
        emit info(o["message"].toString("Falta permissão no celular"));
    } else if (t == "call") {
        const QString state = o["state"].toString();
        QDBusInterface ni("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                          "org.freedesktop.Notifications", QDBusConnection::sessionBus());
        if (state == "idle") {
            m_call.clear();
            if (m_callNotif) ni.call(QDBus::NoBlock, "CloseNotification", m_callNotif);
            m_callNotif = 0;
        } else {
            const QString who = o["name"].toString().isEmpty() ? o["number"].toString() : o["name"].toString();
            m_call = {{"state", state}, {"who", who.isEmpty() ? QString("Número desconhecido") : who},
                      {"device", d.id}, {"deviceName", d.name}};
            QStringList actions;
            if (state == "ringing") actions = {"answer", "Atender", "reject", "Recusar"};
            else actions = {"reject", "Desligar"};
            QDBusReply<uint> r = ni.call("Notify", "LinuxLink", m_callNotif, "call-start",
                state == "ringing" ? "Chamada recebida" : "Em chamada", m_call["who"].toString(), actions,
                QVariantMap{{"desktop-entry", "linuxlink"}, {"urgency", QVariant::fromValue<uchar>(2)}}, 0);
            if (r.isValid()) m_callNotif = r.value();
        }
        emit callChanged();
    } else {
        return false;
    }
    return true;
}

// ---------- espelhamento (scrcpy) ----------
void Backend::mirror(bool separateDisplay) {
    const auto it = m_devices.constFind(m_current);
    if (it == m_devices.constEnd() || !it->online) { emit info("O celular está offline"); return; }
    QString ip = it->sock->peerAddress().toString();
    ip.remove("::ffff:");
    QStringList extra{"--window-title", "LinuxLink · " + it->name};
    if (separateDisplay) extra << "--new-display" << "--stay-awake";

    emit info("Abrindo a tela do celular…");
    const QString serial = usbSerial(it->model);
    if (!serial.isEmpty()) { runScrcpy(QStringList{"-s", serial} + extra); return; }

    auto *adb = new QProcess(this);
    connect(adb, &QProcess::finished, this, [this, adb, ip, extra] {
        const QString out = QString::fromUtf8(adb->readAllStandardOutput());
        adb->deleteLater();
        if (out.contains("connected to")) runScrcpy(QStringList{"-s", ip + ":5555"} + extra);
        else emit info("Ligue o cabo USB com a Depuração USB ativada");
    });
    adb->start("adb", {"connect", ip + ":5555"});
}

void Backend::runScrcpy(const QStringList &args) {
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        if (code != 0) {
            qWarning() << "scrcpy:" << p->readAllStandardError();
            emit info("O scrcpy encerrou com erro (veja o registro)");
        }
        p->deleteLater();
    });
    p->start("scrcpy", args);
}

// ---------- monitor virtual ----------
void Backend::openMonitor() { sendCurrent({{"type", "mon_open"}}); }
void Backend::closeMonitor() { stopMonitor("Encerrado no PC"); }

void Backend::startMonitor(const QString &devId, int width, int height) {
    stopMonitor("Outro aparelho assumiu a segunda tela");
    if (!m_monitor) {
        const QString cfg = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        m_monitor = new VirtualMonitor(cfg + "/screencast.token", this);
        connect(m_monitor, &VirtualMonitor::screenReady, this, [this](const QString &name) {
            if (m_input.create()) m_input.mapTo(name);
            else emit info("Sem acesso a /dev/uinput: toque e caneta desativados");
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
    emit info("Criando a segunda tela… confirme a janela do Plasma, se aparecer");
}

void Backend::stopMonitor(const QString &reason) {
    if (m_monitorDev.isEmpty()) return;
    const QString dev = m_monitorDev;
    m_monitorDev.clear();
    if (m_monitor) m_monitor->stop();
    m_input.destroy();
    if (m_devices.contains(dev) && m_devices[dev].online)
        send(m_devices[dev].sock, {{"type", "mon_stopped"}, {"reason", reason}});
    if (!reason.isEmpty()) emit info(reason);
    emit monitorChanged();
}

// ---------- conexão pelo cabo USB (adb reverse) ----------
bool Backend::viaUsb(const Device &d) const {
    return d.online && d.sock && d.sock->peerAddress().isLoopback();
}

QString Backend::usbSerial(const QString &model) const {
    for (auto it = m_usb.constBegin(); it != m_usb.constEnd(); ++it)
        if (it.value() == model) return it.key();
    return {};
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
            // túnel pronto: pede para o celular trocar o Wi-Fi pelo cabo (sem interromper a segunda tela)
            if (m_usbAsked.contains(s)) continue;
            for (const auto &d : std::as_const(m_devices))
                if (d.online && d.model == m_usb[s] && !viaUsb(d) && d.id != m_monitorDev) {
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
void Backend::setCastSink(QVideoSink *sink) {
    if (!m_mirror) m_mirror = new MirrorReceiver(this);
    m_mirror->setSink(sink);
}

void Backend::startCast() {
    sendCurrent({{"type", "cast_request"}});
    emit info("Confirme a transmissão na tela do celular");
}

void Backend::beginCast(const QString &devId, const QJsonObject &o) {
    if (!m_mirror) return;
    if (m_castDev != devId) {
        if (!m_castDev.isEmpty()) stopCast();
        m_castDev = devId;
        m_mirror->start();
    }
    // repetido quando o celular gira ou o controle fica pronto
    m_cast = {{"active", true}, {"name", m_devices[devId].name}, {"width", o["width"].toInt()},
              {"height", o["height"].toInt()}, {"control", o["control"].toBool()}};
    emit castChanged();
}

void Backend::endCast() {
    if (m_castDev.isEmpty()) return;
    m_castDev.clear();
    m_cast.clear();
    if (m_mirror) m_mirror->stop();
    emit castChanged();
}

void Backend::stopCast() {
    if (m_castDev.isEmpty()) return;
    if (m_devices.contains(m_castDev)) send(m_devices[m_castDev].sock, {{"type", "cast_end"}});
    endCast();
}

void Backend::sendCast(const QJsonObject &o) {
    if (m_devices.contains(m_castDev)) send(m_devices[m_castDev].sock, o);
}

void Backend::castGesture(const QVariantList &points, int ms) {
    sendCast({{"type", "cast_input"}, {"k", "gesture"}, {"p", QJsonArray::fromVariantList(points)}, {"ms", ms}});
}
void Backend::castAction(const QString &action) { sendCast({{"type", "cast_input"}, {"k", action}}); }
void Backend::castText(const QString &text) { sendCast({{"type", "cast_input"}, {"k", "text"}, {"text", text}}); }
