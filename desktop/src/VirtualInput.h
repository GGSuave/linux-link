#pragma once
#include <QHash>
#include <QJsonObject>
#include <QString>

// Tela sensível ao toque e caneta virtuais (uinput), presas a um monitor pelo KWin.
class VirtualInput {
public:
    ~VirtualInput() { destroy(); }
    bool create();
    void destroy();
    void mapTo(const QString &outputName);
    void handle(const QJsonObject &o);
private:
    void touch(const QJsonObject &o);
    void pen(const QJsonObject &o);
    void releasePen();
    int m_touch = -1, m_pen = -1;
    QHash<int, int> m_slots;   // id do dedo -> slot
    int m_tracking = 1;
    int m_penTool = 0;         // 0 = fora de alcance
};
