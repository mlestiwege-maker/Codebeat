#pragma once

#include <QColor>
#include <QWidget>

// A row of small blocky segments, filled left-to-right up to a percentage.
// Used for the RAM/Disk usage bars in the stat strip and system monitor.
class SegmentedBar final : public QWidget {
    Q_OBJECT

public:
    explicit SegmentedBar(QWidget* parent = nullptr);

    void setPercent(int percent);
    void setFillColor(const QColor& color);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int percent_{0};
    QColor fillColor_{139, 92, 246};
};
