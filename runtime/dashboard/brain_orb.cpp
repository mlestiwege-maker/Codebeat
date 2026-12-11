#include "runtime/dashboard/brain_orb.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QTimer>

#include "runtime/dashboard/brain_icon.hpp"

BrainOrb::BrainOrb(QWidget* parent) : QWidget(parent) {
    setFixedSize(236, 236);
    timer_ = new QTimer(this);
    timer_->setInterval(50);
    QObject::connect(timer_, &QTimer::timeout, this, [this]() {
        rotation_ = (rotation_ + 2) % 360;
        update();
    });
    timer_->start();
}

void BrainOrb::setState(const QString& text, const QColor& color) {
    stateText_ = text;
    stateColor_ = color;
    update();
}

void BrainOrb::setPulse(qreal level) {
    pulse_ = std::clamp<qreal>(level, 0.0, 1.0);
}

void BrainOrb::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const qreal s = qMin(width(), height());
    const QPointF center(width() / 2.0, height() / 2.0);
    const qreal breathe = 0.65 + 0.35 * pulse_;

    // Soft outer bloom wells behind the rings.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(140, 90, 255, static_cast<int>(42 * breathe)));
    p.drawEllipse(center, s * 0.47, s * 0.47);
    p.setBrush(QColor(0, 190, 255, static_cast<int>(58 * breathe)));
    p.drawEllipse(center, s * 0.40, s * 0.40);

    // Inner disc — deep blue/purple glass.
    QRadialGradient disc(center - QPointF(s * 0.08, s * 0.10), s * 0.36);
    disc.setColorAt(0.0, QColor(38, 78, 150, 190));
    disc.setColorAt(0.55, QColor(20, 26, 84, 200));
    disc.setColorAt(1.0, QColor(26, 12, 66, 210));
    p.setBrush(disc);
    p.setPen(Qt::NoPen);
    p.drawEllipse(center, s * 0.335, s * 0.335);
    p.setBrush(QColor(0, 220, 255, static_cast<int>(70 * breathe)));
    p.drawEllipse(center, s * 0.20, s * 0.20);

    // Two concentric glow rings, counter-rotating conical gradients.
    auto drawGlowRing = [&](qreal radius, qreal rotationDeg, qreal baseWidth, int baseAlpha) {
        const QColor c1 = stateColor_;
        const QColor c2 = (stateColor_.hue() > 150 && stateColor_.hue() < 220)
                              ? QColor(170, 120, 255)
                              : QColor(0, 213, 255);
        QConicalGradient grad(center, rotationDeg);
        grad.setColorAt(0.0, QColor(c1.red(), c1.green(), c1.blue(), baseAlpha));
        grad.setColorAt(0.5, QColor(c2.red(), c2.green(), c2.blue(), baseAlpha));
        grad.setColorAt(1.0, QColor(c1.red(), c1.green(), c1.blue(), baseAlpha));
        p.setBrush(Qt::NoBrush);
        for (int i = 3; i >= 1; --i) {
            QPen glow(QBrush(grad), baseWidth + i * 3.0);
            p.setOpacity((0.16 - i * 0.035) * breathe);
            p.setPen(glow);
            p.drawEllipse(center, radius, radius);
        }
        p.setOpacity(1.0);
        p.setPen(QPen(QBrush(grad), baseWidth));
        p.drawEllipse(center, radius, radius);
    };
    drawGlowRing(s * 0.355, rotation_, 3.0, 240);
    drawGlowRing(s * 0.465, -rotation_ * 0.7, 1.8, 150);
    p.setOpacity(1.0);

    // The brain mark itself, stroked from the shared paths (the pixmap
    // render has a filled square background — outline only here, like the
    // splash screen's hero).
    {
        static const auto paths = codebeat::dashboard::brainicon::buildBrainPaths();
        const qreal scale = s * 0.40;
        p.save();
        p.translate(center.x(), center.y() - s * 0.035);
        p.scale(scale, scale);
        p.setBrush(Qt::NoBrush);
        const QColor leftColor(80, 190, 255);
        const QColor rightColor(170, 120, 255);
        for (int i = 3; i >= 1; --i) {
            const qreal wgt = (2.2 + i * 2.6) / scale;
            const int a = static_cast<int>((26 - i * 4) * breathe);
            QPen glowL(leftColor, wgt);
            glowL.setColor(QColor(leftColor.red(), leftColor.green(), leftColor.blue(), a));
            glowL.setJoinStyle(Qt::RoundJoin);
            p.setPen(glowL);
            p.drawPath(paths.left);
            QPen glowR(rightColor, wgt);
            glowR.setColor(QColor(rightColor.red(), rightColor.green(), rightColor.blue(), a));
            glowR.setJoinStyle(Qt::RoundJoin);
            p.setPen(glowR);
            p.drawPath(paths.right);
        }
        QPen leftPen(QColor(leftColor.red(), leftColor.green(), leftColor.blue(), 255), 2.6 / scale);
        leftPen.setJoinStyle(Qt::RoundJoin);
        p.setPen(leftPen);
        p.drawPath(paths.left);
        QPen rightPen(QColor(rightColor.red(), rightColor.green(), rightColor.blue(), 255), 2.6 / scale);
        rightPen.setJoinStyle(Qt::RoundJoin);
        p.setPen(rightPen);
        p.drawPath(paths.right);
        QPen foldPenL(QColor(leftColor.red(), leftColor.green(), leftColor.blue(), 170), 1.4 / scale);
        p.setPen(foldPenL);
        p.drawPath(paths.leftFolds);
        QPen foldPenR(QColor(rightColor.red(), rightColor.green(), rightColor.blue(), 170), 1.4 / scale);
        p.setPen(foldPenR);
        p.drawPath(paths.rightFolds);
        QPen dividePen(QColor(235, 245, 255, 230), 2.0 / scale);
        p.setPen(dividePen);
        p.drawLine(QPointF(0, -0.44), QPointF(0, 0.46));
        p.restore();
    }

    // State caption inside the lower rim of the disc.
    p.setFont(QFont(QStringLiteral("Segoe UI, Calibri"), 9, QFont::Bold));
    p.setPen(QColor(stateColor_.red(), stateColor_.green(), stateColor_.blue(), 230));
    p.drawText(QRectF(center.x() - s * 0.33, center.y() + s * 0.235, s * 0.66, s * 0.07),
               Qt::AlignCenter | Qt::AlignTop, stateText_);
}
