#pragma once

#include <QVector>
#include <QWidget>

#include "runtime/dashboard/system_stats.hpp"

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE
class SegmentedBar;
class SparklineWidget;

// The Monitor tab's full-size view of the same real SystemStats feed that
// drives the top stat strip and the right rail's System Monitor card.
class MonitorPanel final : public QWidget {
    Q_OBJECT

public:
    explicit MonitorPanel(QWidget* parent = nullptr);

    void updateStats(const SystemStats::Snapshot& snap);

private:
    QLabel* cpuValue_{nullptr};
    QLabel* ramValue_{nullptr};
    QLabel* diskValue_{nullptr};
    QLabel* netValue_{nullptr};
    QLabel* gpuValue_{nullptr};
    SparklineWidget* cpuSpark_{nullptr};
    SegmentedBar* ramBar_{nullptr};
    SegmentedBar* diskBar_{nullptr};
    SparklineWidget* netSpark_{nullptr};
    SparklineWidget* gpuSpark_{nullptr};
    QVector<qreal> cpuHistory_;
    QVector<qreal> netHistory_;
    QVector<qreal> gpuHistory_;
};
