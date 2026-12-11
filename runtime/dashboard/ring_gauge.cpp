#include "runtime/dashboard/ring_gauge.hpp"

#include <QPainter>
#include <QPaintEvent>

#include <algorithm>

RingGauge::RingGauge(QWidget* parent) : QWidget(parent) {
    setFixedSize(76, 76);
}

void RingGauge::setPercent(double percent) {
    percent_ = std::clamp(percent, 0.0, 100.0);
    update();
}

void RingGauge::setColor(const QColor& color) {
    color_ = color;
    update();
}

void RingGauge::setLabel(const QString& label) {
    label_ = label;
    update();
}

void RingGauge::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = qMin(width(), height());
    const QPointF center(width() / 2.0, height() / 2.0);
    const qreal radius = s * 0.40;
    const qreal penW = s * 0.085;
    const QRectF ring(center.x() - radius, center.y() - radius, radius * 2, radius * 2);
    // Qt arc angles: 0 deg at 3 o'clock, positive clockwise (y down).
    // Start at 135 deg (bottom-left), sweep 270 deg clockwise.
    const int startAngle = 135 * 16;
    const int fullSweep = 270 * 16;

    // Track.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 28), penW));
    p.drawArc(ring, startAngle, fullSweep);

    // Value sweep with a soft glow pass underneath.
    const int sweep = static_cast<int>(fullSweep * percent_ / 100.0);
    if (sweep > 0) {
        p.setPen(QPen(QColor(color_.red(), color_.green(), color_.blue(), 60), penW * 2.1));
        p.drawArc(ring, startAngle, sweep);
        p.setPen(QPen(color_, penW));
        p.drawArc(ring, startAngle, sweep);
        // Bright endpoint dot.
        const qreal endRad = qDegreesToRadians(135.0 + 270.0 * percent_ / 100.0);
        const QPointF endPt(center.x() + radius * std::cos(endRad),
                            center.y() + radius * std::sin(endRad));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(color_.red(), color_.green(), color_.blue(), 90));
        p.drawEllipse(endPt, penW * 0.95, penW * 0.95);
        p.setBrush(color_);
        p.drawEllipse(endPt, penW * 0.48, penW * 0.48);
    }

    // Name (small, above) + percent (large, centred).
    p.setPen(QColor(190, 205, 225, 200));
    p.setFont(QFont(QStringLiteral("Segoe UI, Calibri"), 8, QFont::Bold));
    p.drawText(QRectF(center.x() - radius, center.y() - s * 0.205, radius * 2, s * 0.16),
               Qt::AlignCenter, label_);
    p.setPen(QColor(240, 248, 255));
    p.setFont(QFont(QStringLiteral("Segoe UI, Calibri"), 15, QFont::Bold));
    p.drawText(QRectF(center.x() - radius, center.y() - s * 0.075, radius * 2, s * 0.30),
               Qt::AlignCenter, QStringLiteral("%1%").arg(qRound(percent_)));
}
