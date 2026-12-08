#include "VirtualMonitor.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QScreen>
#include <QTimer>
#include <gst/app/gstappsink.h>
#include <gst/gst.h>
#include <fcntl.h>
#include <unistd.h>

static const char *kSvc = "org.freedesktop.portal.Desktop";
static const char *kPath = "/org/freedesktop/portal/desktop";
static const char *kCast = "org.freedesktop.portal.ScreenCast";

VirtualMonitor::VirtualMonitor(const QString &tokenFile, QObject *parent) : QObject(parent), m_tokenFile(tokenFile) {
    gst_init(nullptr, nullptr);
}

// Assina a resposta ANTES de chamar, como manda o protocolo do portal.
QString VirtualMonitor::prepareRequest(const char *slot) {
    auto bus = QDBusConnection::sessionBus();
    const QString token = QString("linuxlink%1").arg(++m_serial);
    const QString sender = bus.baseService().mid(1).replace('.', '_');
    bus.connect(kSvc, QString("%1/request/%2/%3").arg(kPath, sender, token), "org.freedesktop.portal.Request",
                "Response", this, slot);
    return token;
}

static bool callPortal(const QString &method, const QVariantList &args) {
    QDBusMessage m = QDBusMessage::createMethodCall(kSvc, kPath, kCast, method);
    m.setArguments(args);
    const QDBusMessage r = QDBusConnection::sessionBus().call(m);
    if (r.type() != QDBusMessage::ErrorMessage) return true;
    qWarning() << "portal" << method << r.errorMessage();
    return false;
}

void VirtualMonitor::start(const QSize &wanted, int kbps) {
    stop();
    m_kbps = kbps;
    m_active = true;
    m_wanted = wanted;
    m_software = false;
    m_forceSize = true;
    QVariantMap o{{"handle_token", prepareRequest(SLOT(onSessionCreated(uint,QVariantMap)))},
                  {"session_handle_token", QString("linuxlinks%1").arg(m_serial)}};
    if (!callPortal("CreateSession", {o})) fail(tr("The screen capture portal did not respond"));
}

void VirtualMonitor::onSessionCreated(uint code, const QVariantMap &results) {
    if (!m_active) return;
    if (code != 0) { fail(tr("Could not create the capture session")); return; }
    m_session = results["session_handle"].toString();
    QDBusConnection::sessionBus().connect(kSvc, m_session, "org.freedesktop.portal.Session", "Closed",
                                          this, SLOT(onSessionClosed()));
    QVariantMap o{{"handle_token", prepareRequest(SLOT(onSourcesSelected(uint,QVariantMap)))},
                  {"types", uint(4)},        // VIRTUAL
                  {"multiple", false},
                  {"cursor_mode", uint(2)},  // cursor desenhado no vídeo
                  {"persist_mode", uint(2)}};
    QFile f(m_tokenFile);
    if (f.open(QIODevice::ReadOnly)) o["restore_token"] = QString::fromUtf8(f.readAll()).trimmed();
    if (!callPortal("SelectSources", {QVariant::fromValue(QDBusObjectPath(m_session)), o}))
        fail(tr("The portal refused the virtual monitor"));
}

void VirtualMonitor::onSourcesSelected(uint code, const QVariantMap &) {
    if (!m_active) return;
    if (code != 0) { fail(tr("The portal refused the virtual monitor")); return; }
    m_screensBefore.clear();
    for (QScreen *s : QGuiApplication::screens()) m_screensBefore << s->name();
    QVariantMap o{{"handle_token", prepareRequest(SLOT(onStarted(uint,QVariantMap)))}};
    if (!callPortal("Start", {QVariant::fromValue(QDBusObjectPath(m_session)), QString(), o}))
        fail(tr("Could not start the capture"));
}

void VirtualMonitor::onStarted(uint code, const QVariantMap &results) {
    if (!m_active) return;
    if (code != 0) { fail(tr("Permission was denied on the PC")); return; }
    const QString token = results["restore_token"].toString();
    QFile f(m_tokenFile);
    if (!token.isEmpty() && f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(token.toUtf8());

    const QDBusArgument arg = results["streams"].value<QDBusArgument>();
    m_node = 0;
    arg.beginArray();
    while (!arg.atEnd()) {
        uint node; QVariantMap props;
        arg.beginStructure(); arg >> node >> props; arg.endStructure();
        if (!m_node) m_node = node;
    }
    arg.endArray();

    QDBusMessage m = QDBusMessage::createMethodCall(kSvc, kPath, kCast, "OpenPipeWireRemote");
    m << QVariant::fromValue(QDBusObjectPath(m_session)) << QVariantMap();
    QDBusReply<QDBusUnixFileDescriptor> r = QDBusConnection::sessionBus().call(m);
    if (!m_node || !r.isValid()) { fail(tr("The portal did not deliver the video")); return; }
    m_fd = fcntl(r.value().fileDescriptor(), F_DUPFD_CLOEXEC, 3);

    const int gen = ++m_generation;
    QTimer::singleShot(900, this, [this, gen] { if (m_active && gen == m_generation) configureScreen(); });
}

// Ajusta o monitor novo para o formato da tela do celular (se o KWin aceitar).
void VirtualMonitor::configureScreen() {
    m_screen.clear();
    for (QScreen *s : QGuiApplication::screens())
        if (!m_screensBefore.contains(s->name())) m_screen = s->name();
    qInfo() << "monitor virtual:" << m_screen;
    if (!m_screen.isEmpty()) {
        const QString out = "output." + m_screen + ".";
        const QString w = QString::number(m_wanted.width()), h = QString::number(m_wanted.height());
        QProcess::execute("kscreen-doctor", {out + "addCustomMode." + w + "." + h + ".60000.reduced"});
        QProcess::execute("kscreen-doctor", {out + "mode." + w + "x" + h + "@60"});
        QProcess::execute("kscreen-doctor", {out + "scale.1.5"});
        emit screenReady(m_screen);
    }
    const int gen = m_generation;
    QTimer::singleShot(900, this, [this, gen] { if (m_active && gen == m_generation) startPipeline(); });
}

static GstFlowReturn onSample(GstAppSink *sink, gpointer user) {
    auto *self = static_cast<VirtualMonitor *>(user);
    GstSample *sample = gst_app_sink_pull_sample(sink);
    if (!sample) return GST_FLOW_EOS;
    GstBuffer *buf = gst_sample_get_buffer(sample);
    int w = 0, h = 0;
    const GstStructure *s = gst_caps_get_structure(gst_sample_get_caps(sample), 0);
    gst_structure_get_int(s, "width", &w);
    gst_structure_get_int(s, "height", &h);
    GstMapInfo map;
    if (gst_buffer_map(buf, &map, GST_MAP_READ)) {
        const QByteArray data(reinterpret_cast<const char *>(map.data), qsizetype(map.size));
        const bool key = !GST_BUFFER_FLAG_IS_SET(buf, GST_BUFFER_FLAG_DELTA_UNIT);
        gst_buffer_unmap(buf, &map);
        QMetaObject::invokeMethod(self, "deliver", Qt::QueuedConnection, Q_ARG(QByteArray, data),
                                  Q_ARG(bool, key), Q_ARG(int, w), Q_ARG(int, h));
    }
    gst_sample_unref(sample);
    return GST_FLOW_OK;
}

static gboolean onBus(GstBus *, GstMessage *msg, gpointer user) {
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
        GError *err = nullptr; gchar *dbg = nullptr;
        gst_message_parse_error(msg, &err, &dbg);
        const QString text = QString::fromUtf8(err->message) + " | " + QString::fromUtf8(dbg);
        g_error_free(err); g_free(dbg);
        QMetaObject::invokeMethod(static_cast<VirtualMonitor *>(user), [user, text] {
            static_cast<VirtualMonitor *>(user)->gstError(text);
        }, Qt::QueuedConnection);
    }
    return TRUE;
}

void VirtualMonitor::deliver(const QByteArray &data, bool keyframe, int width, int height) {
    if (!m_pipeline) return;
    m_gotFrame = true;
    if (m_size != QSize(width, height)) { m_size = QSize(width, height); emit ready(width, height); }
    emit frame(data, keyframe);
}

void VirtualMonitor::startPipeline() {
    stopPipeline();
    const QString encoder = m_software
        ? QString("x264enc tune=zerolatency speed-preset=veryfast bitrate=10000 key-int-max=60")
        : QString("nvh264enc preset=p4 tune=ultra-low-latency zerolatency=true bframes=0 rc-mode=cbr bitrate=%1 gop-size=60").arg(m_kbps);
    const QString source = QString("pipewiresrc fd=%1 path=%2 do-timestamp=true keepalive-time=500").arg(m_fd).arg(m_node);
    // O fluxo nasce em 1920x1080, mas aceita o tamanho que pedirmos: pede o do celular.
    const QString size = m_forceSize
        ? QString(" ! video/x-raw,width=%1,height=%2").arg(m_wanted.width()).arg(m_wanted.height()) : QString();
    const QString desc = source + size + " ! queue max-size-buffers=2 leaky=downstream ! videoconvert ! video/x-raw,format=NV12 ! "
        + encoder + " ! h264parse config-interval=-1 ! video/x-h264,stream-format=byte-stream,alignment=au"
        " ! appsink name=out sync=false max-buffers=8";
    GError *err = nullptr;
    m_pipeline = gst_parse_launch(desc.toUtf8().constData(), &err);
    if (err) { const QString t = err->message; g_error_free(err); gstError(t); return; }
    GstElement *sink = gst_bin_get_by_name(GST_BIN(m_pipeline), "out");
    GstAppSinkCallbacks cb{};
    cb.new_sample = onSample;
    gst_app_sink_set_callbacks(GST_APP_SINK(sink), &cb, this, nullptr);
    gst_object_unref(sink);
    GstBus *bus = gst_element_get_bus(m_pipeline);
    m_busWatch = gst_bus_add_watch(bus, onBus, this);
    gst_object_unref(bus);
    m_gotFrame = false;
    m_size = {};
    gst_element_set_state(m_pipeline, GST_STATE_PLAYING);
}

void VirtualMonitor::gstError(const QString &text) {
    if (!m_active) return;
    qWarning() << "gstreamer:" << text;
    if (m_forceSize && !m_gotFrame) { m_forceSize = false; startPipeline(); return; }
    if (!m_software && !m_gotFrame) { m_software = true; m_forceSize = true; startPipeline(); return; }
    fail(tr("Failed to encode the screen (see the PC log)"));
}

void VirtualMonitor::stopPipeline() {
    if (!m_pipeline) return;
    if (m_busWatch) { g_source_remove(m_busWatch); m_busWatch = 0; }
    gst_element_set_state(m_pipeline, GST_STATE_NULL);
    gst_object_unref(m_pipeline);
    m_pipeline = nullptr;
}

void VirtualMonitor::stop() {
    ++m_generation;
    m_active = false;
    stopPipeline();
    if (m_fd >= 0) { ::close(m_fd); m_fd = -1; }
    if (!m_session.isEmpty()) {
        auto bus = QDBusConnection::sessionBus();
        bus.disconnect(kSvc, m_session, "org.freedesktop.portal.Session", "Closed", this, SLOT(onSessionClosed()));
        bus.call(QDBusMessage::createMethodCall(kSvc, m_session, "org.freedesktop.portal.Session", "Close"), QDBus::NoBlock);
        m_session.clear();
    }
}

void VirtualMonitor::onSessionClosed() { fail(tr("The virtual monitor was closed on the PC")); }

void VirtualMonitor::fail(const QString &reason) {
    if (!m_active) return;
    stop();
    emit failed(reason);
}
