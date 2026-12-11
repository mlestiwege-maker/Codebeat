#include "runtime/dashboard/home_backdrop.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QResizeEvent>

#include <cmath>

namespace {

qreal hash01(int i, int salt) {
    quint32 h = static_cast<quint32>(i * 2654435761u + salt * 40503u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return static_cast<qreal>(h % 10000u) / 10000.0;
}

void paintScene(QPixmap& canvas) {
    const int w = canvas.width();
    const int h = canvas.height();
    if (w <= 0 || h <= 0) {
        return;
    }
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal horizon = h * 0.66;

    // --- Sky: deep space down into a dusk band at the horizon ---
    QLinearGradient sky(0, 0, 0, horizon);
    sky.setColorAt(0.0, QColor(4, 6, 26));
    sky.setColorAt(0.42, QColor(13, 16, 51));
    sky.setColorAt(0.68, QColor(51, 21, 92));
    sky.setColorAt(0.88, QColor(138, 47, 99));
    sky.setColorAt(1.0, QColor(64, 32, 84));
    p.fillRect(QRectF(0, 0, w, horizon + 1), sky);

    // --- Lake below the horizon ---
    QLinearGradient lake(0, horizon, 0, h);
    lake.setColorAt(0.0, QColor(58, 28, 96));
    lake.setColorAt(0.25, QColor(24, 18, 64));
    lake.setColorAt(1.0, QColor(4, 6, 18));
    p.fillRect(QRectF(0, horizon, w, h - horizon + 1), lake);

    // Stars (deterministic spread, upper sky only).
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 130; ++i) {
        const qreal sx = hash01(i, 1) * w;
        const qreal sy = hash01(i, 2) * horizon * 0.82;
        const int sz = (i % 4 == 0) ? 2 : 1;
        const int a = 50 + static_cast<int>(hash01(i, 3) * 150);
        p.setBrush(QColor(205, 225, 255, a));
        p.drawEllipse(QPointF(sx, sy), sz, sz);
    }

    // Dusk cloud bands: soft radial-gradient wisps catching sunset light.
    for (int i = 0; i < 13; ++i) {
        const qreal cx = hash01(i, 101) * w;
        const qreal cy = horizon * (0.18 + hash01(i, 103) * 0.55);
        const qreal rx = w * (0.10 + hash01(i, 107) * 0.20);
        const bool dark = hash01(i, 109) > 0.55;
        const int alpha = dark ? 52 : 20 + static_cast<int>(hash01(i, 113) * 22);
        const QColor base = dark ? QColor(18, 12, 46, alpha) : QColor(205, 112, 172, alpha);
        QRadialGradient cloudGrad(QPointF(cx, cy), rx);
        cloudGrad.setColorAt(0.0, base);
        cloudGrad.setColorAt(1.0, QColor(base.red(), base.green(), base.blue(), 0));
        p.save();
        p.translate(cx, cy);
        p.scale(1.0, 0.16);
        p.translate(-cx, -cy);
        p.setBrush(cloudGrad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(cx, cy), rx, rx);
        p.restore();
    }

    // Planet top-right with a soft terminator fade.
    {
        const QPointF pc(w * 0.88, h * 0.15);
        const qreal pr = qMin<qreal>(w, h) * 0.085;
        QRadialGradient pg(pc - QPointF(pr * 0.35, pr * 0.35), pr * 1.15);
        pg.setColorAt(0.0, QColor(148, 178, 224, 210));
        pg.setColorAt(0.55, QColor(84, 104, 168, 190));
        pg.setColorAt(0.85, QColor(40, 48, 96, 120));
        pg.setColorAt(1.0, QColor(30, 36, 80, 0));
        p.setBrush(pg);
        p.drawEllipse(pc, pr, pr);
    }

    // Sunset glow well at the horizon centre.
    {
        QRadialGradient glow(QPointF(w * 0.5, horizon), w * 0.30);
        glow.setColorAt(0.0, QColor(255, 158, 96, 140));
        glow.setColorAt(0.4, QColor(228, 96, 148, 72));
        glow.setColorAt(1.0, QColor(200, 80, 140, 0));
        p.setBrush(glow);
        p.fillRect(QRectF(0, horizon - h * 0.22, w, h * 0.22), glow);
    }

    // --- Mountain ridges (three layers, sine+hash silhouettes) ---
    auto ridge = [&](qreal baseY, qreal amp, const QColor& color, int seed) {
        QPainterPath path;
        path.moveTo(0, horizon + 2);
        const int steps = 90;
        for (int i = 0; i <= steps; ++i) {
            const qreal x = w * static_cast<qreal>(i) / steps;
            const qreal n = std::sin(i * 0.55 + seed) * 0.45 + std::sin(i * 1.7 + seed * 2.1) * 0.16 +
                            std::sin(i * 0.21 + seed * 0.7) * 0.45 + hash01(i, seed) * 0.05;
            const qreal y = baseY - (0.5 + 0.5 * n + 0.55) * amp * 0.5 - amp * 0.18 * std::sin(i * 3.1 + seed);
            path.lineTo(x, y);
        }
        path.lineTo(w, horizon + 2);
        path.closeSubpath();
        p.fillPath(path, color);
    };
    ridge(horizon - h * 0.05, h * 0.30, QColor(37, 18, 74, 215), 3);
    ridge(horizon - h * 0.02, h * 0.22, QColor(24, 12, 54, 230), 11);
    {
        // Sunset rim light along the mid ridge crest.
        QPainterPath crest;
        const int steps = 90;
        for (int i = 0; i <= steps; ++i) {
            const qreal x = w * static_cast<qreal>(i) / steps;
            const qreal n = std::sin(i * 0.55 + 11) * 0.45 + std::sin(i * 1.7 + 23.1) * 0.16 +
                            std::sin(i * 0.21 + 7.7) * 0.45 + hash01(i, 11) * 0.05;
            const qreal baseY = horizon - h * 0.02;
            const qreal y = baseY - (0.5 + 0.5 * n + 0.55) * h * 0.22 * 0.5 -
                            h * 0.22 * 0.18 * std::sin(i * 3.1 + 11);
            if (i == 0) {
                crest.moveTo(x, y);
            } else {
                crest.lineTo(x, y);
            }
        }
        p.setPen(QPen(QColor(214, 140, 255, 70), 1.4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(crest);
    }
    ridge(horizon, h * 0.13, QColor(10, 8, 32, 242), 23);

    // --- Futuristic city along the horizon (centre band) ---
    {
        p.setPen(Qt::NoPen);
        qreal x = w * 0.16;
        int i = 0;
        while (x < w * 0.84) {
            const qreal bw = 8 + hash01(i, 31) * 20;
            const qreal bh = h * (0.05 + hash01(i, 37) * 0.20);
            const QRectF tower(x, horizon - bh, bw, bh);
            p.setBrush(QColor(5, 8, 22, 245));
            p.drawRect(tower);
            // Spire on some towers.
            if (hash01(i, 41) > 0.6) {
                p.drawLine(QPointF(x + bw / 2, tower.top()), QPointF(x + bw / 2, tower.top() - bh * 0.25));
                p.setBrush(QColor(0, 220, 255, 200));
                p.drawEllipse(QPointF(x + bw / 2, tower.top() - bh * 0.25), 1.6, 1.6);
                p.setBrush(QColor(5, 8, 22, 245));
            }
            // Lit windows.
            const int rows = qMax(1, static_cast<int>(bh / 11));
            for (int rI = 0; rI < rows; ++rI) {
                if (hash01(i * 31 + rI, 53) < 0.30) {
                    continue;
                }
                const bool cyan = hash01(i * 17 + rI, 59) > 0.35;
                p.setBrush(cyan ? QColor(0, 210, 255, 170) : QColor(255, 170, 90, 170));
                p.drawRect(QRectF(x + 2 + hash01(i * 7 + rI, 61) * qMax<qreal>(1, bw - 5),
                                  tower.top() + 4 + rI * 11, 2.2, 2.2));
            }
            p.setBrush(QColor(5, 8, 22, 245));
            x += bw + 3 + hash01(i, 67) * 10;
            ++i;
        }
    }

    // --- Lake reflections: horizontal light streaks + orb glow pool ---
    {
        QRadialGradient pool(QPointF(w * 0.5, horizon + (h - horizon) * 0.18), w * 0.16);
        pool.setColorAt(0.0, QColor(90, 160, 255, 70));
        pool.setColorAt(1.0, QColor(90, 160, 255, 0));
        p.setBrush(pool);
        p.fillRect(QRectF(w * 0.34, horizon, w * 0.32, h - horizon), pool);

        p.setPen(Qt::NoPen);
        for (int i = 0; i < 115; ++i) {
            const qreal y = horizon + 2 + hash01(i, 71) * (h - horizon - 6);
            const qreal cx = w * (0.2 + hash01(i, 73) * 0.6);
            const qreal len = 6 + hash01(i, 79) * 34;
            const bool cyan = hash01(i, 83) > 0.4;
            const int a = 60 + static_cast<int>(hash01(i, 89) * 140);
            p.setBrush(cyan ? QColor(0, 200, 255, a) : QColor(255, 150, 110, a));
            p.drawRoundedRect(QRectF(cx - len / 2, y, len, 1.6), 0.8, 0.8);
        }
    }

    // Horizon light seam.
    QLinearGradient seam(0, horizon - 1, w, horizon - 1);
    seam.setColorAt(0.0, QColor(255, 140, 120, 0));
    seam.setColorAt(0.5, QColor(255, 170, 130, 130));
    seam.setColorAt(1.0, QColor(255, 140, 120, 0));
    p.fillRect(QRectF(0, horizon - 1, w, 2), seam);
}

}  // namespace

HomeBackdrop::HomeBackdrop(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAutoFillBackground(false);
}

void HomeBackdrop::regenerate() {
    if (size().width() <= 0 || size().height() <= 0) {
        return;
    }
    if (cache_.size() == size()) {
        return;
    }
    cache_ = QPixmap(size());
    cache_.fill(Qt::transparent);
    paintScene(cache_);
}

void HomeBackdrop::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    regenerate();
    update();
}

void HomeBackdrop::paintEvent(QPaintEvent* /*event*/) {
    if (cache_.isNull()) {
        regenerate();
    }
    QPainter p(this);
    if (!cache_.isNull()) {
        p.drawPixmap(0, 0, cache_);
    }
}
