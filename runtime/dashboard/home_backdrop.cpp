#include "runtime/dashboard/home_backdrop.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QResizeEvent>

#include <algorithm>
#include <cmath>

namespace {

qreal hash01(int i, int salt) {
    quint32 h = static_cast<quint32>(i * 2654435761u + salt * 40503u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return static_cast<qreal>(h % 10000u) / 10000.0;
}

void paintScene(QPixmap& canvas, int scene) {
    const int w = canvas.width();
    const int h = canvas.height();
    if (w <= 0 || h <= 0) {
        return;
    }
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal horizon = h * 0.66;
    const bool isDay = (scene == 1);
    const bool isAurora = (scene == 3);

    struct Palette {
        QColor skyTop, skyMid, skyLow, glow;
        QColor lakeTop, lakeBottom;
        QColor mtnBack, mtnMid, mtnFront;
        QColor city;
        QColor streakA, streakB;
        int celestial;  // 0 planet, 1 sun, 2 moon
        bool stars;
    };
    Palette pal;
    switch (scene) {
        case 1:  // Day Sky
            pal = {QColor(61, 125, 196), QColor(121, 180, 230), QColor(207, 233, 255),
                   QColor(255, 217, 160), QColor(111, 168, 207), QColor(44, 93, 143),
                   QColor(125, 155, 189), QColor(79, 122, 99), QColor(51, 81, 63),
                   QColor(126, 151, 173), QColor(255, 255, 255), QColor(255, 233, 184), 1, false};
            break;
        case 2:  // Night Space
            pal = {QColor(2, 4, 15), QColor(7, 11, 36), QColor(20, 17, 56),
                   QColor(59, 74, 143), QColor(10, 16, 48), QColor(2, 4, 12),
                   QColor(20, 16, 52), QColor(13, 10, 38), QColor(5, 3, 15),
                   QColor(4, 6, 14), QColor(157, 184, 255), QColor(95, 127, 217), 2, true};
            break;
        case 3:  // Aurora
            pal = {QColor(2, 16, 30), QColor(5, 38, 55), QColor(10, 61, 74),
                   QColor(31, 122, 109), QColor(7, 48, 63), QColor(2, 20, 28),
                   QColor(13, 47, 56), QColor(8, 34, 43), QColor(4, 22, 29),
                   QColor(3, 11, 16), QColor(74, 222, 128), QColor(45, 212, 191), 2, true};
            break;
        default:  // 0 Dusk City (original)
            pal = {QColor(4, 6, 26), QColor(13, 16, 51), QColor(51, 21, 92),
                   QColor(138, 47, 99), QColor(58, 28, 96), QColor(4, 6, 18),
                   QColor(37, 18, 74), QColor(24, 12, 54), QColor(10, 8, 32),
                   QColor(5, 8, 22), QColor(0, 200, 255), QColor(255, 150, 110), 0, true};
            break;
    }

    // --- Sky ---
    QLinearGradient sky(0, 0, 0, horizon);
    sky.setColorAt(0.0, pal.skyTop);
    sky.setColorAt(0.42, pal.skyMid);
    sky.setColorAt(0.68, pal.skyLow);
    sky.setColorAt(0.88, pal.glow);
    sky.setColorAt(1.0, pal.skyLow);
    p.fillRect(QRectF(0, 0, w, horizon + 1), sky);

    // --- Lake ---
    QLinearGradient lake(0, horizon, 0, h);
    lake.setColorAt(0.0, pal.lakeTop);
    lake.setColorAt(0.25, pal.lakeTop.darker(130));
    lake.setColorAt(1.0, pal.lakeBottom);
    p.fillRect(QRectF(0, horizon, w, h - horizon + 1), lake);

    // --- Stars ---
    if (pal.stars) {
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 150; ++i) {
            const qreal sx = hash01(i, 1) * w;
            const qreal sy = hash01(i, 2) * horizon * 0.82;
            const int sz = (i % 4 == 0) ? 2 : 1;
            const int a = 50 + static_cast<int>(hash01(i, 3) * 160);
            p.setBrush(QColor(205, 225, 255, a));
            p.drawEllipse(QPointF(sx, sy), sz, sz);
        }
    }

    // --- Aurora ribbons (scene 3) ---
    if (isAurora) {
        const QColor bandColors[3] = {QColor(52, 211, 153), QColor(45, 212, 191), QColor(167, 139, 250)};
        for (int band = 0; band < 3; ++band) {
            QPainterPath ribbon;
            const qreal baseY = h * (0.14 + band * 0.07);
            for (int x = -20; x <= w + 20; x += 24) {
                const qreal y = baseY + std::sin(x * 0.004 + band * 1.7) * h * 0.035 +
                                std::sin(x * 0.011 + band) * h * 0.012;
                if (x == -20) {
                    ribbon.moveTo(x, y);
                } else {
                    ribbon.lineTo(x, y);
                }
            }
            for (int pass = 3; pass >= 1; --pass) {
                QPen pen(bandColors[band], h * (0.012 + pass * 0.010));
                pen.setColor(QColor(bandColors[band].red(), bandColors[band].green(),
                                    bandColors[band].blue(), 14 * pass));
                pen.setCapStyle(Qt::RoundCap);
                p.setPen(pen);
                p.setBrush(Qt::NoBrush);
                p.drawPath(ribbon);
            }
        }
    }

    // --- Celestial body ---
    {
        const QPointF cc(w * 0.88, h * 0.15);
        const qreal cr = qMin<qreal>(w, h) * (pal.celestial == 1 ? 0.055 : 0.085);
        if (pal.celestial == 1) {
            // Sun: warm halo + bright core.
            QRadialGradient halo(cc, cr * 3.2);
            halo.setColorAt(0.0, QColor(255, 230, 170, 150));
            halo.setColorAt(0.35, QColor(255, 205, 130, 60));
            halo.setColorAt(1.0, QColor(255, 200, 120, 0));
            p.setBrush(halo);
            p.setPen(Qt::NoPen);
            p.drawEllipse(cc, cr * 3.2, cr * 3.2);
            QRadialGradient core(cc - QPointF(cr * 0.2, cr * 0.2), cr * 1.2);
            core.setColorAt(0.0, QColor(255, 252, 235, 255));
            core.setColorAt(0.7, QColor(255, 232, 170, 255));
            core.setColorAt(1.0, QColor(255, 210, 130, 240));
            p.setBrush(core);
            p.drawEllipse(cc, cr, cr);
        } else if (pal.celestial == 2) {
            // Moon: pale disc with soft terminator.
            QRadialGradient moon(cc - QPointF(cr * 0.3, cr * 0.3), cr * 1.25);
            moon.setColorAt(0.0, QColor(235, 242, 255, 235));
            moon.setColorAt(0.65, QColor(178, 196, 228, 220));
            moon.setColorAt(1.0, QColor(120, 140, 185, 190));
            p.setBrush(moon);
            p.setPen(Qt::NoPen);
            p.drawEllipse(cc, cr, cr);
        } else {
            // Planet with soft terminator fade (original dusk look).
            QRadialGradient pg(cc - QPointF(cr * 0.35, cr * 0.35), cr * 1.15);
            pg.setColorAt(0.0, QColor(148, 178, 224, 210));
            pg.setColorAt(0.55, QColor(84, 104, 168, 190));
            pg.setColorAt(0.85, QColor(40, 48, 96, 120));
            pg.setColorAt(1.0, QColor(30, 36, 80, 0));
            p.setBrush(pg);
            p.drawEllipse(cc, cr, cr);
        }
    }

    // --- Clouds (soft radial wisps) ---
    for (int i = 0; i < 13; ++i) {
        const qreal cx = hash01(i, 101) * w;
        const qreal cy = horizon * (0.18 + hash01(i, 103) * 0.55);
        const qreal rx = w * (0.10 + hash01(i, 107) * 0.20);
        QColor base;
        if (isDay) {
            base = QColor(255, 255, 255, 46 + static_cast<int>(hash01(i, 113) * 40));
        } else if (scene == 2 || isAurora) {
            base = QColor(24, 20, 60, 34);
        } else {
            const bool dark = hash01(i, 109) > 0.55;
            base = dark ? QColor(18, 12, 46, 52)
                        : QColor(205, 112, 172, 20 + static_cast<int>(hash01(i, 113) * 22));
        }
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

    // Sunset/sun glow well at the horizon centre.
    {
        QRadialGradient glow(QPointF(w * 0.5, horizon), w * 0.30);
        const QColor g0 = pal.glow;
        glow.setColorAt(0.0, QColor(g0.red(), g0.green(), g0.blue(), isDay ? 120 : 95));
        glow.setColorAt(0.4, QColor(g0.red(), g0.green(), g0.blue(), 44));
        glow.setColorAt(1.0, QColor(g0.red(), g0.green(), g0.blue(), 0));
        p.setBrush(glow);
        p.fillRect(QRectF(0, horizon - h * 0.22, w, h * 0.22), glow);
    }

    // --- Mountain ridges (three layers) ---
    auto ridgePath = [&](qreal baseY, qreal amp, int seed) {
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
        return path;
    };
    p.fillPath(ridgePath(horizon - h * 0.05, h * 0.30, 3), pal.mtnBack);
    const QPainterPath midRidge = ridgePath(horizon - h * 0.02, h * 0.22, 11);
    p.fillPath(midRidge, pal.mtnMid);
    p.fillPath(ridgePath(horizon, h * 0.13, 23), pal.mtnFront);
    {
        // Rim light along the mid ridge crest.
        QPen rim(QColor(pal.glow.red(), pal.glow.green(), pal.glow.blue(), isDay ? 110 : 70), 1.4);
        p.setPen(rim);
        p.setBrush(Qt::NoBrush);
        p.drawPath(midRidge);
    }

    // --- City along the horizon (centre band) ---
    {
        p.setPen(Qt::NoPen);
        qreal x = w * 0.16;
        int i = 0;
        while (x < w * 0.84) {
            const qreal bw = 8 + hash01(i, 31) * 20;
            const qreal bh = h * (0.05 + hash01(i, 37) * 0.20);
            const QRectF tower(x, horizon - bh, bw, bh);
            p.setBrush(pal.city);
            p.drawRect(tower);
            if (hash01(i, 41) > 0.6) {
                p.drawLine(QPointF(x + bw / 2, tower.top()), QPointF(x + bw / 2, tower.top() - bh * 0.25));
                p.setBrush(isDay ? QColor(60, 80, 100, 160) : QColor(0, 220, 255, 200));
                p.drawEllipse(QPointF(x + bw / 2, tower.top() - bh * 0.25), 1.6, 1.6);
                p.setBrush(pal.city);
            }
            const int rows = qMax(1, static_cast<int>(bh / 11));
            for (int rI = 0; rI < rows; ++rI) {
                if (hash01(i * 31 + rI, 53) < 0.30) {
                    continue;
                }
                if (isDay) {
                    p.setBrush(QColor(40, 60, 80, 110));
                } else {
                    const bool cyan = hash01(i * 17 + rI, 59) > 0.35;
                    p.setBrush(cyan ? pal.streakA : pal.streakB);
                }
                p.drawRect(QRectF(x + 2 + hash01(i * 7 + rI, 61) * qMax<qreal>(1, bw - 5),
                                  tower.top() + 4 + rI * 11, 2.2, 2.2));
            }
            p.setBrush(pal.city);
            x += bw + 3 + hash01(i, 67) * 10;
            ++i;
        }
    }

    // --- Lake reflections ---
    {
        QRadialGradient pool(QPointF(w * 0.5, horizon + (h - horizon) * 0.18), w * 0.16);
        pool.setColorAt(0.0, QColor(pal.streakA.red(), pal.streakA.green(), pal.streakA.blue(), 70));
        pool.setColorAt(1.0, QColor(pal.streakA.red(), pal.streakA.green(), pal.streakA.blue(), 0));
        p.setBrush(pool);
        p.fillRect(QRectF(w * 0.34, horizon, w * 0.32, h - horizon), pool);

        p.setPen(Qt::NoPen);
        for (int i = 0; i < 115; ++i) {
            const qreal y = horizon + 2 + hash01(i, 71) * (h - horizon - 6);
            const qreal cx = w * (0.2 + hash01(i, 73) * 0.6);
            const qreal len = 6 + hash01(i, 79) * 34;
            const QColor base = hash01(i, 83) > 0.4 ? pal.streakA : pal.streakB;
            const int a = 60 + static_cast<int>(hash01(i, 89) * 140);
            p.setBrush(QColor(base.red(), base.green(), base.blue(), a));
            p.drawRoundedRect(QRectF(cx - len / 2, y, len, 1.6), 0.8, 0.8);
        }
    }

    // Horizon light seam.
    QLinearGradient seam(0, horizon - 1, w, horizon - 1);
    seam.setColorAt(0.0, QColor(pal.glow.red(), pal.glow.green(), pal.glow.blue(), 0));
    seam.setColorAt(0.5, QColor(pal.glow.red(), pal.glow.green(), pal.glow.blue(), isDay ? 170 : 130));
    seam.setColorAt(1.0, QColor(pal.glow.red(), pal.glow.green(), pal.glow.blue(), 0));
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
    paintScene(cache_, scene_);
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

void HomeBackdrop::setScene(int scene) {
    const int clamped = std::clamp(scene, 0, 3);
    if (clamped == scene_) {
        return;
    }
    scene_ = clamped;
    cache_ = QPixmap();  // force regeneration at the next paint
    update();
}
