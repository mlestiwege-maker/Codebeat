#pragma once

#include <QWidget>

#include "runtime/dashboard/system_stats.hpp"

QT_BEGIN_NAMESPACE
class QLabel;
QT_END_NAMESPACE

// The bottom-most strip: app version/online dot, the live voice status
// chips (heard-queue + auto-refresh — real, driven by MainWindow's
// existing updateHeardQueueBadge()/updateAutoRefreshBadge()), a real
// CPU/RAM/GPU/Net mini readout, and a real live clock.
class DashboardStatusBar final : public QWidget {
    Q_OBJECT

public:
    explicit DashboardStatusBar(QWidget* parent = nullptr);

    // MainWindow assigns these to heardQueueBadge_/autoRefreshBadge_.
    QLabel* heardQueueLabel() const { return heardQueueLabel_; }
    QLabel* autoRefreshLabel() const { return autoRefreshLabel_; }

    void updateStats(const SystemStats::Snapshot& snap);

private:
    QLabel* heardQueueLabel_{nullptr};
    QLabel* autoRefreshLabel_{nullptr};
    QLabel* clockLabel_{nullptr};
    QLabel* cpuMini_{nullptr};
    QLabel* ramMini_{nullptr};
    QLabel* diskMini_{nullptr};
    QLabel* gpuMini_{nullptr};
    QLabel* netMini_{nullptr};
};
