#include "runtime/dashboard/segmented_bar.hpp"

#include <QPainter>
#include <algorithm>

SegmentedBar::SegmentedBar(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(10);
}

void SegmentedBar::setPercent(int percent) {
    percent_ = std::clamp(percent, 0, 100);
    update();
}

void SegmentedBar::setFillColor(const QColor& color) {
    fillColor_ = color;
    update();
}

void SegmentedBar::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    constexpr int kSegments = 24;
    constexpr int kGap = 2;
    const quint8 segW = (static_cast<qreal>(width()) - (kSegments - 1) * kGap) / kSegments;
    const int filled = (percent_ * kSegments) / 100;

    QColor dim = fillColor_;
    dim.setAlpha(35);

    // Draw filled segments with neon glow
    for (int i = 0; i < filled; ++i) {
        const quint8 x = i * (segW + kGap);
        QRectF seg(x, 0, segW, height());

        // Glow pass
        QColor glow = fillColor_;
        glow.setAlpha(80);
        painter.fillRect(seg.adjusted(-1, -1, 1, 1), glow);

        // Core
        painter.fillRect(seg, fillColor_);
    }

    // Draw remaining segments
    for (int i = filled; i < kSegments; ++i) {
        const quint8 x = i * (segW + kGap);
        QRectF seg(x, 0, segW, height());
        painter.fillRect(seg, dim);
    }
}
