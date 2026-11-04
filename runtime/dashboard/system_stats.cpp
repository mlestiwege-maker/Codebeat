#include "runtime/dashboard/system_stats.hpp"

#include <QDateTime>
#include <QFile>
#include <QProcess>

#include <sys/statvfs.h>

SystemStats::SystemStats(QObject* parent) : QObject(parent) {}

SystemStats::CpuTimes SystemStats::readCpuTimes() const {
    CpuTimes t;
    QFile f("/proc/stat");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return t;
    }
    const QString firstLine = QString::fromUtf8(f.readLine());
    const auto parts = firstLine.simplified().split(' ', Qt::SkipEmptyParts);
    // cpu  user nice system idle iowait irq softirq steal guest guest_nice
    if (parts.size() < 5 || parts[0] != "cpu") {
        return t;
    }
    quint64 sum = 0;
    for (int i = 1; i < parts.size(); ++i) {
        sum += parts[i].toULongLong();
    }
    const quint64 idle = parts[4].toULongLong() + (parts.size() > 5 ? parts[5].toULongLong() : 0);
    t.total = sum;
    t.idle = idle;
    return t;
}

bool SystemStats::readNetBytes(quint64& rx, quint64& tx) const {
    QFile f("/proc/net/dev");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    rx = 0;
    tx = 0;
    const auto lines = QString::fromUtf8(f.readAll()).split('\n');
    for (int lineNo = 0; lineNo < lines.size(); ++lineNo) {
        const QString& line = lines[lineNo];
        if (lineNo < 2) {
            continue;  // header lines
        }
        const auto colonIdx = line.indexOf(':');
        if (colonIdx < 0) {
            continue;
        }
        const QString iface = line.left(colonIdx).trimmed();
        if (iface == "lo") {
            continue;
        }
        const auto fields = line.mid(colonIdx + 1).simplified().split(' ', Qt::SkipEmptyParts);
        if (fields.size() < 9) {
            continue;
        }
        rx += fields[0].toULongLong();
        tx += fields[8].toULongLong();
    }
    return true;
}

void SystemStats::probeGpuOnce() {
    gpuProbed_ = true;
    QProcess proc;
    proc.start("nvidia-smi", {"--query-gpu=name", "--format=csv,noheader"});
    if (!proc.waitForFinished(500) || proc.exitCode() != 0) {
        gpuAvailable_ = false;
        return;
    }
    gpuName_ = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    gpuAvailable_ = !gpuName_.isEmpty();
}

bool SystemStats::sampleGpu(double& percent, double& tempC) const {
    QProcess proc;
    proc.start("nvidia-smi", {"--query-gpu=utilization.gpu,temperature.gpu", "--format=csv,noheader,nounits"});
    if (!proc.waitForFinished(500) || proc.exitCode() != 0) {
        return false;
    }
    const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    const auto parts = out.split(',');
    if (parts.size() < 2) {
        return false;
    }
    percent = parts[0].trimmed().toDouble();
    tempC = parts[1].trimmed().toDouble();
    return true;
}

SystemStats::Snapshot SystemStats::sample() {
    Snapshot snap;

    // CPU
    const CpuTimes cur = readCpuTimes();
    if (haveLastCpu_ && cur.total > lastCpu_.total) {
        const quint64 totalDelta = cur.total - lastCpu_.total;
        const quint64 idleDelta = cur.idle - lastCpu_.idle;
        snap.cpuPercent = totalDelta > 0 ? 100.0 * (1.0 - static_cast<double>(idleDelta) / totalDelta) : 0.0;
    }
    lastCpu_ = cur;
    haveLastCpu_ = true;

    // RAM. Note: procfs files report size 0, which makes QIODevice::atEnd()
    // unreliable in a readLine() loop — read the whole thing in one go
    // instead (readAll() always reads to real EOF regardless of size hint).
    QFile meminfo("/proc/meminfo");
    if (meminfo.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const auto lines = QString::fromUtf8(meminfo.readAll()).split('\n');
        quint64 totalKb = 0, availableKb = 0;
        for (const auto& line : lines) {
            if (line.startsWith("MemTotal:")) {
                totalKb = line.mid(9).trimmed().split(' ').first().toULongLong();
            } else if (line.startsWith("MemAvailable:")) {
                availableKb = line.mid(13).trimmed().split(' ').first().toULongLong();
            }
        }
        if (totalKb > 0) {
            snap.ramTotalGb = totalKb / 1024.0 / 1024.0;
            snap.ramUsedGb = (totalKb - availableKb) / 1024.0 / 1024.0;
            snap.ramPercent = 100.0 * (totalKb - availableKb) / totalKb;
        }
    }

    // Disk (root filesystem)
    struct statvfs vfs {};
    if (statvfs("/", &vfs) == 0) {
        const double totalBytes = static_cast<double>(vfs.f_frsize) * static_cast<double>(vfs.f_blocks);
        const double freeBytes = static_cast<double>(vfs.f_frsize) * static_cast<double>(vfs.f_bavail);
        constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
        snap.diskTotalGb = totalBytes / kGiB;
        snap.diskUsedGb = (totalBytes - freeBytes) / kGiB;
        snap.diskPercent = totalBytes > 0 ? 100.0 * (totalBytes - freeBytes) / totalBytes : 0.0;
    }

    // Network
    quint64 rx = 0, tx = 0;
    const qint64 nowMsec = QDateTime::currentMSecsSinceEpoch();
    if (readNetBytes(rx, tx)) {
        if (haveLastNet_ && nowMsec > lastNetMsec_) {
            const double elapsedSec = (nowMsec - lastNetMsec_) / 1000.0;
            if (elapsedSec > 0.05 && rx >= lastNetRx_ && tx >= lastNetTx_) {
                snap.netDownKBs = (rx - lastNetRx_) / 1024.0 / elapsedSec;
                snap.netUpKBs = (tx - lastNetTx_) / 1024.0 / elapsedSec;
            }
        }
        lastNetRx_ = rx;
        lastNetTx_ = tx;
        lastNetMsec_ = nowMsec;
        haveLastNet_ = true;
    }

    // GPU (best-effort, nvidia-smi only)
    if (!gpuProbed_) {
        probeGpuOnce();
    }
    if (gpuAvailable_) {
        double pct = 0, temp = 0;
        if (sampleGpu(pct, temp)) {
            snap.gpuAvailable = true;
            snap.gpuName = gpuName_;
            snap.gpuPercent = pct;
            snap.gpuTempC = temp;
        }
    }

    return snap;
}
