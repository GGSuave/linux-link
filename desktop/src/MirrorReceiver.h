#pragma once
#include <QObject>
#include <QPointer>
#include <QVideoSink>

typedef struct _GstElement GstElement;
typedef struct _GstAppSrc GstAppSrc;

// Decodifica o H.264 que o celular envia e entrega os quadros a um VideoOutput.
class MirrorReceiver : public QObject {
    Q_OBJECT
public:
    explicit MirrorReceiver(QObject *parent = nullptr);
    ~MirrorReceiver() override { stop(); }
    void setSink(QVideoSink *sink) { m_sink = sink; }
    void start();
    void stop();
    void push(const QByteArray &accessUnit);
    Q_INVOKABLE void present(const QImage &frame);
private:
    GstElement *m_pipeline = nullptr;
    GstElement *m_src = nullptr;
    QPointer<QVideoSink> m_sink;
};
