#pragma once

#include <QColor>
#include <QString>
#include <QWidget>

// A circular progress ring (CPU/RAM/GPU/Disk in the System Monitor panel):
// 270-degree arc track, glowing coloured sweep, metric name + percentage
// centred inside — matching the mockup's donut gauges.
class RingGauge final : public QWidget {
    Q_OBJECT

public:
    explicit RingGauge(QWidget* parent = nullptr);

    void setPercent(double percent);
    void setColor(const QColor& color);
    void setLabel(const QString& label);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    double percent_{0.0};
    QColor color_{0, 213, 255};
    QString label_;
};
