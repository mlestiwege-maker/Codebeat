#include "runtime/dashboard/theme.hpp"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QRectF>

namespace codebeat::dashboard::theme {

QString cardFrame(const QColor& borderColor, int radius) {
    return QString(
               "QFrame {"
               "  background-color: %1;"
               "  border: 1px solid %2;"
               "  border-radius: %3px;"
               "}")
        .arg(kBgCard, borderColor.name(), QString::number(radius));
}

QString panelFrame(const QColor& borderColor, int radius) {
    return QString(
               "QFrame {"
               "  background-color: %1;"
               "  border: 1px solid %2;"
               "  border-radius: %3px;"
               "}")
        .arg(kBgCard, borderColor.name(), QString::number(radius));
}

QString neonAccentFrame(const QColor& neonColor, int radius) {
    return QString(
               "QFrame {"
               "  background-color: %1;"
               "  border: 1.5px solid %2;"
               "  border-radius: %3px;"
               "}")
        .arg(kBgCard, neonColor.name(), QString::number(radius));
}

QString neonGlow(const QColor& color, int intensity, int blur) {
    return QString("0 0 %1px %2, 0 0 %3px %4")
        .arg(blur)
        .arg(QColor(color.red(), color.green(), color.blue(), intensity).name())
        .arg(blur * 2)
        .arg(QColor(color.red(), color.green(), color.blue(), intensity * 2).name());
}

QString neonCardFrame(const QColor& neonColor, int radius) {
    return QString(
               "QFrame {"
               "  background-color: %1;"
               "  border: 1.5px solid %2;"
               "  border-radius: %3px;"
               "}")
        .arg(kBgCard, neonColor.name(), QString::number(radius));
}

void applyNeonGlow(QWidget* widget, const QColor& color, int blur, int xOffset, int yOffset) {
    if (widget == nullptr) return;
    auto* effect = new QGraphicsDropShadowEffect(widget);
    effect->setBlurRadius(blur);
    effect->setColor(color);
    effect->setOffset(xOffset, yOffset);
    widget->setGraphicsEffect(effect);
}

QString panelTitleLabel() {
    return QString(
               "color: %1; font-family: 'Segoe UI', 'Calibri'; font-size: 13px; "
               "font-weight: 700; border: none;")
        .arg(kTextPrimary);
}

QString panelLinkLabel(const QString& color) {
    return QString("color: %1; font-family: 'Segoe UI', 'Calibri'; font-size: 10px; font-weight: 600; border: none;")
        .arg(color);
}

QString pillLabel(const QString& fg, const QString& bg, const QString& border) {
    return QString(
               "QLabel {"
               "  color: %1;"
               "  background-color: %2;"
               "  border: 1px solid %3;"
               "  border-radius: 8px;"
               "  padding: 2px 8px;"
               "  font-family: 'Monospace';"
               "  font-size: 9px;"
               "  font-weight: 700;"
               "}")
        .arg(fg, bg, border);
}

QString mutedLabel() {
    return QString("color: %1; font-family: 'Segoe UI', 'Calibri'; font-size: 10px; border: none;").arg(kTextMuted);
}

QString navButtonStyle(bool active) {
    if (active) {
        return QString(
                   "QPushButton {"
                   "  background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #1d4ed8, stop:1 #0284c7);"
                   "  color: %1;"
                   "  border: 1px solid %2;"
                   "  border-radius: 8px;"
                   "  text-align: left;"
                   "  padding-left: 12px;"
                   "  font-family: 'Segoe UI', 'Calibri';"
                   "  font-size: 12px;"
                   "  font-weight: 600;"
                   "}")
            .arg(kTextPrimary, kAccentCyan);
    }
    return QString(
               "QPushButton {"
               "  background-color: transparent;"
               "  color: %1;"
               "  border: 1px solid transparent;"
               "  border-radius: 8px;"
               "  text-align: left;"
               "  padding-left: 12px;"
               "  font-family: 'Segoe UI', 'Calibri';"
               "  font-size: 12px;"
               "}"
               "QPushButton:hover { border: 1px solid %2; background-color: #0a141c; }")
        .arg(kTextSecondary, kBorderAccent);
}

QIcon themedIcon(const QString& themeName, QStyle::StandardPixmap fallback) {
    QIcon icon = QIcon::fromTheme(themeName);
    if (icon.isNull() && qApp != nullptr && qApp->style() != nullptr) {
        icon = qApp->style()->standardIcon(fallback);
    }
    return icon;
}

QIcon navIcon(NavIcon kind, const QColor& color, int size) {
    if (size <= 0) {
        size = 18;
    }
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(size / 24.0, size / 24.0);

    QPen pen(color);
    pen.setWidthF(1.8);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (kind) {
        case NavIcon::Home: {
            // Roof, walls and a door - unmistakably a house.
            painter.drawPolyline(QPolygonF({QPointF(3, 12.2), QPointF(12, 3.6), QPointF(21, 12.2)}));
            painter.drawRoundedRect(QRectF(5.6, 11.0, 12.8, 9.4), 1.6, 1.6);
            painter.drawRoundedRect(QRectF(10.0, 15.0, 4.0, 5.4), 1.0, 1.0);
            break;
        }
        case NavIcon::Chat: {
            painter.drawRoundedRect(QRectF(3.0, 4.5, 18.0, 12.4), 3.0, 3.0);
            painter.drawPolyline(QPolygonF({QPointF(8.0, 16.4), QPointF(6.0, 20.6), QPointF(12.0, 16.4)}));
            break;
        }
        case NavIcon::Terminal: {
            painter.drawRoundedRect(QRectF(3.0, 4.0, 18.0, 16.0), 3.0, 3.0);
            painter.drawPolyline(QPolygonF({QPointF(7.4, 9.0), QPointF(11.4, 13.0), QPointF(7.4, 17.0)}));
            painter.drawLine(QPointF(13.6, 17.0), QPointF(17.6, 17.0));
            break;
        }
        case NavIcon::Folder: {
            painter.drawPolyline(QPolygonF({QPointF(3.4, 19.4), QPointF(3.4, 5.4), QPointF(9.6, 5.4),
                                            QPointF(11.6, 8.4), QPointF(20.6, 8.4), QPointF(20.6, 19.4),
                                            QPointF(3.4, 19.4)}));
            break;
        }
        case NavIcon::Monitor: {
            painter.drawRoundedRect(QRectF(3.0, 4.4, 18.0, 12.4), 2.0, 2.0);
            painter.drawLine(QPointF(12.0, 16.8), QPointF(12.0, 20.0));
            painter.drawLine(QPointF(8.0, 20.0), QPointF(16.0, 20.0));
            break;
        }
        case NavIcon::Workflows: {
            for (int i = 0; i < 3; ++i) {
                const qreal y = 6.6 + i * 5.4;
                painter.drawRoundedRect(QRectF(4.0, y - 1.7, 3.4, 3.4), 0.9, 0.9);
                painter.drawLine(QPointF(10.4, y), QPointF(20.0, y));
            }
            break;
        }
        case NavIcon::Plugin: {
            painter.drawRoundedRect(QRectF(6.4, 3.4, 11.2, 9.4), 2.0, 2.0);
            painter.drawLine(QPointF(9.6, 12.8), QPointF(9.6, 19.0));
            painter.drawLine(QPointF(14.4, 12.8), QPointF(14.4, 19.0));
            painter.drawLine(QPointF(7.6, 19.0), QPointF(16.4, 19.0));
            break;
        }
        case NavIcon::Models: {
            painter.drawPolyline(QPolygonF({QPointF(12.0, 2.8), QPointF(20.0, 7.4), QPointF(20.0, 16.6),
                                            QPointF(12.0, 21.2), QPointF(4.0, 16.6), QPointF(4.0, 7.4),
                                            QPointF(12.0, 2.8)}));
            painter.drawPolyline(QPolygonF({QPointF(4.0, 7.4), QPointF(12.0, 12.0), QPointF(20.0, 7.4)}));
            painter.drawLine(QPointF(12.0, 12.0), QPointF(12.0, 21.2));
            break;
        }
        case NavIcon::Automation: {
            painter.drawPolygon(QPolygonF({QPointF(13.6, 2.4), QPointF(6.0, 13.0), QPointF(11.0, 13.0),
                                           QPointF(9.6, 21.6), QPointF(18.0, 10.4), QPointF(13.0, 10.4)}));
            break;
        }
        case NavIcon::Security: {
            QPainterPath shield;
            shield.moveTo(12.0, 2.8);
            shield.lineTo(19.6, 5.8);
            shield.lineTo(19.6, 12.0);
            shield.quadTo(19.6, 18.0, 12.0, 21.2);
            shield.quadTo(4.4, 18.0, 4.4, 12.0);
            shield.lineTo(4.4, 5.8);
            shield.closeSubpath();
            painter.drawPath(shield);
            break;
        }
        case NavIcon::Memory: {
            painter.drawRoundedRect(QRectF(7.0, 7.0, 10.0, 10.0), 1.6, 1.6);
            for (int i = 0; i < 3; ++i) {
                const qreal offset = 2.6 + i * 3.4;
                painter.drawLine(QPointF(offset, 4.6), QPointF(offset, 7.0));
                painter.drawLine(QPointF(offset, 17.0), QPointF(offset, 19.4));
                painter.drawLine(QPointF(4.6, offset), QPointF(7.0, offset));
                painter.drawLine(QPointF(17.0, offset), QPointF(19.4, offset));
            }
            break;
        }
        case NavIcon::Logs: {
            painter.drawPolyline(QPolygonF({QPointF(6.0, 3.0), QPointF(13.8, 3.0), QPointF(18.6, 7.8),
                                            QPointF(18.6, 21.0), QPointF(6.0, 21.0), QPointF(6.0, 3.0)}));
            painter.drawPolyline(QPolygonF({QPointF(13.8, 3.0), QPointF(13.8, 7.8), QPointF(18.6, 7.8)}));
            painter.drawLine(QPointF(9.0, 12.4), QPointF(15.8, 12.4));
            painter.drawLine(QPointF(9.0, 15.4), QPointF(15.8, 15.4));
            painter.drawLine(QPointF(9.0, 18.4), QPointF(13.4, 18.4));
            break;
        }
        case NavIcon::Notification: {
            QPainterPath bell;
            bell.moveTo(6.2, 16.6);
            bell.quadTo(6.2, 8.4, 12.0, 8.4);
            bell.quadTo(17.8, 8.4, 17.8, 16.6);
            bell.lineTo(19.4, 16.6);
            bell.lineTo(4.6, 16.6);
            bell.closeSubpath();
            painter.drawPath(bell);
            painter.drawLine(QPointF(12.0, 5.4), QPointF(12.0, 8.4));
            painter.drawArc(QRectF(9.6, 16.6, 4.8, 4.6), 180 * 16, 180 * 16);
            break;
        }
        case NavIcon::Mic: {
            painter.drawRoundedRect(QRectF(9.4, 2.8, 5.2, 11.4), 2.6, 2.6);
            painter.drawArc(QRectF(5.4, 8.0, 13.2, 11.0), 0 * 16, 180 * 16);
            painter.drawLine(QPointF(12.0, 19.0), QPointF(12.0, 21.2));
            painter.drawLine(QPointF(8.0, 21.2), QPointF(16.0, 21.2));
            break;
        }
        case NavIcon::Code: {
            painter.drawPolyline(QPolygonF({QPointF(8.2, 7.0), QPointF(3.6, 12.0), QPointF(8.2, 17.0)}));
            painter.drawPolyline(QPolygonF({QPointF(15.8, 7.0), QPointF(20.4, 12.0), QPointF(15.8, 17.0)}));
            painter.drawLine(QPointF(13.4, 5.0), QPointF(10.6, 19.0));
            break;
        }
        case NavIcon::Globe: {
            painter.drawEllipse(QRectF(3.6, 3.6, 16.8, 16.8));
            painter.drawEllipse(QRectF(8.2, 3.6, 7.6, 16.8));
            painter.drawLine(QPointF(3.8, 12.0), QPointF(20.2, 12.0));
            break;
        }
        case NavIcon::Book: {
            painter.drawRoundedRect(QRectF(5.0, 3.4, 14.0, 17.2), 1.8, 1.8);
            painter.drawLine(QPointF(8.6, 3.4), QPointF(8.6, 20.6));
            painter.drawLine(QPointF(11.4, 8.2), QPointF(16.2, 8.2));
            painter.drawLine(QPointF(11.4, 12.0), QPointF(16.2, 12.0));
            break;
        }
        case NavIcon::FileOpen: {
            painter.drawPolyline(QPolygonF({QPointF(3.4, 19.4), QPointF(3.4, 5.4), QPointF(9.6, 5.4),
                                            QPointF(11.6, 8.4), QPointF(20.6, 8.4), QPointF(20.6, 19.4),
                                            QPointF(3.4, 19.4)}));
            painter.drawRoundedRect(QRectF(8.2, 11.4, 8.4, 5.6), 1.2, 1.2);
            break;
        }
        case NavIcon::Task: {
            painter.drawRoundedRect(QRectF(5.2, 3.4, 13.6, 17.2), 2.0, 2.0);
            painter.drawRoundedRect(QRectF(9.2, 1.8, 5.6, 4.2), 1.6, 1.6);
            painter.drawPolyline(QPolygonF({QPointF(8.4, 12.4), QPointF(11.0, 15.0), QPointF(16.0, 9.2)}));
            break;
        }
        case NavIcon::Settings: {
            for (int i = 0; i < 3; ++i) {
                const qreal y = 6.4 + i * 5.6;
                painter.drawLine(QPointF(4.0, y), QPointF(20.0, y));
                const qreal knobX = (i == 1) ? 15.0 : 9.0;
                painter.drawEllipse(QPointF(knobX, y), 1.9, 1.9);
            }
            break;
        }
    }

    painter.end();
    return QIcon(pixmap);
}

}  // namespace codebeat::dashboard::theme
