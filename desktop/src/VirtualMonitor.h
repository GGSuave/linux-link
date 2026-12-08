#pragma once
#include <QObject>
#include <QSize>
#include <QStringList>
#include <QVariantMap>

typedef struct _GstElement GstElement;

// Cria um monitor virtual pelo portal ScreenCast e o codifica em H.264 com GStreamer.
class VirtualMonitor : public QObject {
    Q_OBJECT
public:
    VirtualMonitor(const QString &tokenFile, QObject *parent = nullptr);
    ~VirtualMonitor() override { stop(); }
    void start(const QSize &wanted, int kbps);
    void stop();
    bool active() const { return m_active; }
    void gstError(const QString &text);
    Q_INVOKABLE void deliver(const QByteArray &data, bool keyframe, int width, int height);

signals:
    void screenReady(const QString &outputName);
    void ready(int width, int height);
    void frame(const QByteArray &data, bool keyframe);
    void failed(const QString &reason);

private slots:
    void onSessionCreated(uint code, const QVariantMap &results);
    void onSourcesSelected(uint code, const QVariantMap &results);
    void onStarted(uint code, const QVariantMap &results);
    void onSessionClosed();

private:
    QString prepareRequest(const char *slot);
    void configureScreen();
    void startPipeline();
    void stopPipeline();
    void fail(const QString &reason);

    QString m_tokenFile, m_session, m_screen;
    QStringList m_screensBefore;
    QSize m_wanted;
    int m_kbps = 14000;
    GstElement *m_pipeline = nullptr;
    unsigned m_busWatch = 0;
    uint m_node = 0;
    int m_fd = -1, m_serial = 0, m_generation = 0;
    bool m_active = false, m_software = false, m_forceSize = true, m_gotFrame = false;
    QSize m_size;
};
