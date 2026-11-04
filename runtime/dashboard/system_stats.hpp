#pragma once

#include <QObject>
#include <QString>
#include <QVector>

// Samples real host metrics from /proc and statvfs() — no fake numbers.
// GPU stats are best-effort via `nvidia-smi` and simply report unavailable
// on machines without it (AMD/Intel-only or no GPU).
class SystemStats final : public QObject {
    Q_OBJECT

public:
    struct Snapshot {
        double cpuPercent{0};
        double ramUsedGb{0};
        double ramTotalGb{0};
        double ramPercent{0};
        double diskUsedGb{0};
        double diskTotalGb{0};
        double diskPercent{0};
        double netDownKBs{0};
        double netUpKBs{0};
        bool gpuAvailable{false};
        QString gpuName;
        double gpuPercent{0};
        double gpuTempC{0};
    };

    explicit SystemStats(QObject* parent = nullptr);

    // Reads current system state. Cheap (a handful of small file reads);
    // the GPU probe adds one short-lived subprocess call when available.
    Snapshot sample();

private:
    struct CpuTimes {
        quint64 idle{0};
        quint64 total{0};
    };
    CpuTimes readCpuTimes() const;
    bool readNetBytes(quint64& rx, quint64& tx) const;
    void probeGpuOnce();
    bool sampleGpu(double& percent, double& tempC) const;

    CpuTimes lastCpu_{};
    bool haveLastCpu_{false};

    quint64 lastNetRx_{0};
    quint64 lastNetTx_{0};
    qint64 lastNetMsec_{0};
    bool haveLastNet_{false};

    bool gpuProbed_{false};
    bool gpuAvailable_{false};
    QString gpuName_;
};
