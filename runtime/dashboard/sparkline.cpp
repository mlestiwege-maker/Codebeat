#include "runtime/dashboard/sparkline.hpp"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

SparklineWidget::SparklineWidget(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TranslucentBackground);
    setMinimumHeight(28);
}

void SparklineWidget::setData(const QVector<qreal>& values) {
    values_ = values;
    update();
}

void SparklineWidget::setLineColor(const QColor& color) {
    color_ = color;
    update();
}

void SparklineWidget::paintEvent(QPaintEvent*) {
    if (values_.size() < 2) {
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const auto [minIt, maxIt] = std::minmax_element(values_.begin(), values_.end());
    qreal lo = *minIt;
    qreal hi = *maxIt;
    if (qFuzzyCompare(lo, hi)) {
        hi = lo + 1.0;
    }
    const qreal pad = 3.0;
    const qreal w = width();
    const qreal h = height();
    const qreal usableH = h - 2 * pad;
    const int n = values_.size();

    auto pointAt = [&](int i) {
        const qreal x = (w - 2 * pad) * (static_cast<qreal>(i) / (n - 1)) + pad;
        const qreal norm = (values_[i] - lo) / (hi - lo);
        const qreal y = pad + (1.0 - norm) * usableH;
        return QPointF(x, y);
    };

    QPainterPath line;
    line.moveTo(pointAt(0));
    for (int i = 1; i < n; ++i) {
        line.lineTo(pointAt(i));
    }

    QPainterPath fill = line;
    fill.lineTo(pointAt(n - 1).x(), h);
    fill.lineTo(pointAt(0).x(), h);
    fill.closeSubpath();

    QLinearGradient grad(0, 0, 0, h);
    QColor top = color_;
    top.setAlpha(70);
    QColor bottom = color_;
    bottom.setAlpha(0);
    grad.setColorAt(0.0, top);
    grad.setColorAt(1.0, bottom);
    painter.fillPath(fill, grad);

    // Neon glow: draw the line multiple times with decreasing opacity
    for (int i = 2; i > 0; --i) {
        const quint8 a = static_cast<quint8>(40 * i);
        QPen glowPen(QColor(color_.red(), color_.green(), color_.blue(), a), 1.6 + i * 0.8);
        glowPen.setJoinStyle(Qt::RoundJoin);
        glowPen.setCapStyle(Qt::RoundCap);
        painter.setPen(glowPen);
        painter.drawPath(line);
    }

    QPen pen(color_, 1.6);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    painter.setPen(pen);
    painter.drawPath(line);
}
