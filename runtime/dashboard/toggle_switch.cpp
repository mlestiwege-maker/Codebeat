#include "runtime/dashboard/toggle_switch.hpp"

#include <QPainter>

#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

ToggleSwitch::ToggleSwitch(QWidget* parent) : QAbstractButton(parent) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
}

QSize ToggleSwitch::sizeHint() const {
    return QSize(38, 20);
}

void ToggleSwitch::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF track(0, 0, width(), height());
    const qreal radius = track.height() / 2.0;

    QColor trackColor = isChecked() ? QColor(kAccentGreen) : QColor(kBorderAccent);
    if (!isEnabled()) {
        trackColor.setAlpha(90);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(trackColor);
    painter.drawRoundedRect(track, radius, radius);

    const qreal knobDiameter = track.height() - 4;
    const qreal knobX = isChecked() ? track.width() - knobDiameter - 2 : 2;
    painter.setBrush(QColor("#0a0f14"));
    painter.drawEllipse(QRectF(knobX, 2, knobDiameter, knobDiameter));
}
