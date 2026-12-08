#include "MirrorReceiver.h"
#include <QDebug>
#include <QImage>
#include <QVideoFrame>
#include <gst/app/gstappsink.h>
#include <gst/app/gstappsrc.h>
#include <gst/gst.h>

MirrorReceiver::MirrorReceiver(QObject *parent) : QObject(parent) { gst_init(nullptr, nullptr); }

static GstFlowReturn onPicture(GstAppSink *sink, gpointer user) {
    GstSample *sample = gst_app_sink_pull_sample(sink);
    if (!sample) return GST_FLOW_EOS;
    int w = 0, h = 0;
    const GstStructure *s = gst_caps_get_structure(gst_sample_get_caps(sample), 0);
    gst_structure_get_int(s, "width", &w);
    gst_structure_get_int(s, "height", &h);
    GstBuffer *buf = gst_sample_get_buffer(sample);
    GstMapInfo map;
    if (gst_buffer_map(buf, &map, GST_MAP_READ)) {
        if (w > 0 && h > 0 && map.size >= size_t(w) * h * 4) {
            const QImage img = QImage(map.data, w, h, w * 4, QImage::Format_RGB32).copy();
            QMetaObject::invokeMethod(static_cast<MirrorReceiver *>(user), "present", Qt::QueuedConnection,
                                      Q_ARG(QImage, img));
        }
        gst_buffer_unmap(buf, &map);
    }
    gst_sample_unref(sample);
    return GST_FLOW_OK;
}

void MirrorReceiver::start() {
    stop();
    GError *err = nullptr;
    m_pipeline = gst_parse_launch(
        "appsrc name=in is-live=true format=time do-timestamp=true "
        "caps=video/x-h264,stream-format=byte-stream,alignment=au ! h264parse ! avdec_h264 max-threads=1 ! "
        "videoconvert ! video/x-raw,format=BGRx ! appsink name=out sync=false max-buffers=2 drop=true", &err);
    if (err) { qWarning() << "espelhamento:" << err->message; g_error_free(err); stop(); return; }
    m_src = gst_bin_get_by_name(GST_BIN(m_pipeline), "in");
    GstElement *out = gst_bin_get_by_name(GST_BIN(m_pipeline), "out");
    GstAppSinkCallbacks cb{};
    cb.new_sample = onPicture;
    gst_app_sink_set_callbacks(GST_APP_SINK(out), &cb, this, nullptr);
    gst_object_unref(out);
    gst_element_set_state(m_pipeline, GST_STATE_PLAYING);
}

void MirrorReceiver::stop() {
    if (!m_pipeline) return;
    gst_element_set_state(m_pipeline, GST_STATE_NULL);
    if (m_src) gst_object_unref(m_src);
    gst_object_unref(m_pipeline);
    m_pipeline = m_src = nullptr;
}

void MirrorReceiver::push(const QByteArray &au) {
    if (!m_src) return;
    GstBuffer *buf = gst_buffer_new_memdup(au.constData(), au.size());
    gst_app_src_push_buffer(GST_APP_SRC(m_src), buf);   // assume a posse do buffer
}

void MirrorReceiver::present(const QImage &frame) {
    if (m_pipeline && m_sink) m_sink->setVideoFrame(QVideoFrame(frame));
}
