#pragma once

#include <QVector>
#include <QWidget>

#include "runtime/dashboard/system_stats.hpp"

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE
class SegmentedBar;
class SparklineWidget;

// The horizontal CPU / RAM / Disk / GPU / Network stat card row under the
// title bar. Fed real numbers by MainWindow's SystemStats poll timer.
class StatStrip final : public QWidget {
    Q_OBJECT

public:
    explicit StatStrip(QWidget* parent = nullptr);

    void updateStats(const SystemStats::Snapshot& snap);

private:
    static constexpr int kHistoryLen = 24;

    QLabel* cpuValue_{nullptr};
    QLabel* ramValue_{nullptr};
    QLabel* diskValue_{nullptr};
    QLabel* gpuValue_{nullptr};
    QLabel* gpuSub_{nullptr};
    QLabel* netDownValue_{nullptr};
    QLabel* netUpValue_{nullptr};

    SparklineWidget* cpuSpark_{nullptr};
    SparklineWidget* gpuSpark_{nullptr};
    SparklineWidget* netSpark_{nullptr};
    SegmentedBar* ramBar_{nullptr};
    SegmentedBar* diskBar_{nullptr};

    QVector<qreal> cpuHistory_;
    QVector<qreal> gpuHistory_;
    QVector<qreal> netHistory_;
};
