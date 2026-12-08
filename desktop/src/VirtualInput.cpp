#include "VirtualInput.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDir>
#include <QJsonArray>
#include <QTimer>
#include <QCoreApplication>
#include <fcntl.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cstring>

static constexpr int kMax = 32767, kPressure = 4095, kSlots = 10;

static void emitEv(int fd, int type, int code, int value) {
    input_event e{};
    e.type = type; e.code = code; e.value = value;
    if (write(fd, &e, sizeof e) != sizeof e) qWarning("uinput: falha ao escrever");
}
static void absSetup(int fd, int code, int min, int max, int res = 0) {
    uinput_abs_setup a{};
    a.code = code; a.absinfo.minimum = min; a.absinfo.maximum = max; a.absinfo.resolution = res;
    ioctl(fd, UI_SET_ABSBIT, code);
    ioctl(fd, UI_ABS_SETUP, &a);
}
static bool finish(int fd, const char *name, int product) {
    uinput_setup s{};
    s.id.bustype = BUS_VIRTUAL; s.id.vendor = 0x4c4c; s.id.product = product; s.id.version = 1;
    strncpy(s.name, name, sizeof(s.name) - 1);
    return ioctl(fd, UI_DEV_SETUP, &s) == 0 && ioctl(fd, UI_DEV_CREATE) == 0;
}

bool VirtualInput::create() {
    destroy();
    m_touch = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    m_pen = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_touch < 0 || m_pen < 0) { destroy(); return false; }

    ioctl(m_touch, UI_SET_EVBIT, EV_KEY); ioctl(m_touch, UI_SET_EVBIT, EV_ABS);
    ioctl(m_touch, UI_SET_KEYBIT, BTN_TOUCH);
    ioctl(m_touch, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
    absSetup(m_touch, ABS_X, 0, kMax, 100); absSetup(m_touch, ABS_Y, 0, kMax, 200);
    absSetup(m_touch, ABS_MT_SLOT, 0, kSlots - 1);
    absSetup(m_touch, ABS_MT_TRACKING_ID, 0, 65535);
    absSetup(m_touch, ABS_MT_POSITION_X, 0, kMax, 100); absSetup(m_touch, ABS_MT_POSITION_Y, 0, kMax, 200);

    ioctl(m_pen, UI_SET_EVBIT, EV_KEY); ioctl(m_pen, UI_SET_EVBIT, EV_ABS);
    for (int k : {BTN_TOOL_PEN, BTN_TOOL_RUBBER, BTN_TOUCH, BTN_STYLUS}) ioctl(m_pen, UI_SET_KEYBIT, k);
    ioctl(m_pen, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
    absSetup(m_pen, ABS_X, 0, kMax, 100); absSetup(m_pen, ABS_Y, 0, kMax, 200);
    absSetup(m_pen, ABS_PRESSURE, 0, kPressure);
    absSetup(m_pen, ABS_TILT_X, -90, 90, 57); absSetup(m_pen, ABS_TILT_Y, -90, 90, 57);

    if (!finish(m_touch, "LinuxLink Touch", 1) || !finish(m_pen, "LinuxLink Pen", 2)) { destroy(); return false; }
    return true;
}

void VirtualInput::destroy() {
    for (int *fd : {&m_touch, &m_pen}) {
        if (*fd >= 0) { ioctl(*fd, UI_DEV_DESTROY); close(*fd); *fd = -1; }
    }
    m_slots.clear();
    m_penTool = 0;
}

static QString eventNode(int fd) {
    char sys[64] = {};
    if (fd < 0 || ioctl(fd, UI_GET_SYSNAME(sizeof sys - 1), sys) < 0) return {};
    const auto l = QDir(QString("/sys/devices/virtual/input/") + sys).entryList({"event*"}, QDir::Dirs);
    return l.isEmpty() ? QString() : l.first();
}

void VirtualInput::mapTo(const QString &outputName) {
    if (outputName.isEmpty()) return;
    // o KWin demora um instante para enxergar os dispositivos novos
    for (const int delay : {700, 2500}) {
        for (const QString &ev : {eventNode(m_touch), eventNode(m_pen)}) {
            if (ev.isEmpty()) continue;
            QTimer::singleShot(delay, qApp, [ev, outputName] {
                QDBusMessage m = QDBusMessage::createMethodCall("org.kde.KWin", "/org/kde/KWin/InputDevice/" + ev,
                                                                "org.freedesktop.DBus.Properties", "Set");
                m << QString("org.kde.KWin.InputDevice") << QString("outputName")
                  << QVariant::fromValue(QDBusVariant(outputName));
                QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
            });
        }
    }
}

static int coord(const QJsonValue &v) { return int(qBound(0.0, v.toDouble(), 1.0) * kMax); }

void VirtualInput::handle(const QJsonObject &o) {
    if (o["k"].toString() == "pen") pen(o); else touch(o);
}

void VirtualInput::touch(const QJsonObject &o) {
    if (m_touch < 0) return;
    const QJsonArray pts = o["p"].toArray();
    QList<int> alive;
    for (const auto &v : pts) alive << v.toObject()["id"].toInt();
    for (auto it = m_slots.begin(); it != m_slots.end();) {
        if (alive.contains(it.key())) { ++it; continue; }
        emitEv(m_touch, EV_ABS, ABS_MT_SLOT, it.value());
        emitEv(m_touch, EV_ABS, ABS_MT_TRACKING_ID, -1);
        it = m_slots.erase(it);
    }
    for (const auto &v : pts) {
        const QJsonObject p = v.toObject();
        const int id = p["id"].toInt();
        const bool isNew = !m_slots.contains(id);
        if (isNew) {
            int slot = 0;
            while (slot < kSlots && m_slots.values().contains(slot)) ++slot;
            if (slot == kSlots) continue;
            m_slots.insert(id, slot);
        }
        emitEv(m_touch, EV_ABS, ABS_MT_SLOT, m_slots[id]);
        if (isNew) emitEv(m_touch, EV_ABS, ABS_MT_TRACKING_ID, m_tracking++ & 0xffff);
        emitEv(m_touch, EV_ABS, ABS_MT_POSITION_X, coord(p["x"]));
        emitEv(m_touch, EV_ABS, ABS_MT_POSITION_Y, coord(p["y"]));
    }
    emitEv(m_touch, EV_KEY, BTN_TOUCH, m_slots.isEmpty() ? 0 : 1);
    if (!pts.isEmpty()) {
        emitEv(m_touch, EV_ABS, ABS_X, coord(pts.first().toObject()["x"]));
        emitEv(m_touch, EV_ABS, ABS_Y, coord(pts.first().toObject()["y"]));
    }
    emitEv(m_touch, EV_SYN, SYN_REPORT, 0);
}

void VirtualInput::releasePen() {
    if (!m_penTool) return;
    emitEv(m_pen, EV_ABS, ABS_PRESSURE, 0);
    emitEv(m_pen, EV_KEY, BTN_TOUCH, 0);
    emitEv(m_pen, EV_KEY, BTN_STYLUS, 0);
    emitEv(m_pen, EV_KEY, m_penTool, 0);
    emitEv(m_pen, EV_SYN, SYN_REPORT, 0);
    m_penTool = 0;
}

void VirtualInput::pen(const QJsonObject &o) {
    if (m_pen < 0) return;
    const QString state = o["state"].toString();
    if (state == "out") { releasePen(); return; }
    const int tool = o["eraser"].toBool() ? BTN_TOOL_RUBBER : BTN_TOOL_PEN;
    if (m_penTool && m_penTool != tool) releasePen();
    const bool down = state == "down";
    emitEv(m_pen, EV_ABS, ABS_X, coord(o["x"]));
    emitEv(m_pen, EV_ABS, ABS_Y, coord(o["y"]));
    emitEv(m_pen, EV_ABS, ABS_TILT_X, qBound(-90, o["tx"].toInt(), 90));
    emitEv(m_pen, EV_ABS, ABS_TILT_Y, qBound(-90, o["ty"].toInt(), 90));
    emitEv(m_pen, EV_KEY, tool, 1);
    m_penTool = tool;
    emitEv(m_pen, EV_ABS, ABS_PRESSURE, down ? int(qBound(0.001, o["pressure"].toDouble(), 1.0) * kPressure) : 0);
    emitEv(m_pen, EV_KEY, BTN_TOUCH, down);
    emitEv(m_pen, EV_KEY, BTN_STYLUS, o["button"].toBool());
    emitEv(m_pen, EV_SYN, SYN_REPORT, 0);
}
