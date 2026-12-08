#include "QrProvider.h"
#include "qrcodegen.hpp"
#include <QPainter>
#include <QUrl>

QImage QrProvider::requestImage(const QString &id, QSize *size, const QSize &) {
    const QString text = QUrl::fromPercentEncoding(id.toUtf8());
    const auto qr = qrcodegen::QrCode::encodeText(text.toUtf8().constData(), qrcodegen::QrCode::Ecc::MEDIUM);
    const int border = 4, scale = 8, n = qr.getSize();
    const int px = (n + border * 2) * scale;
    QImage img(px, px, QImage::Format_RGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            if (qr.getModule(x, y))
                p.drawRect((x + border) * scale, (y + border) * scale, scale, scale);
    if (size) *size = img.size();
    return img;
}
