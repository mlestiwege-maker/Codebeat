#include "runtime/dashboard/status_bar.hpp"

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QTimer>

#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

QLabel* makeMiniStat(QWidget* parent, const QString& label) {
    auto* text = new QLabel(QString("%1 --").arg(label), parent);
    text->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 10px; border: none;").arg(kTextSecondary));
    return text;
}

}  // namespace

DashboardStatusBar::DashboardStatusBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(30);
    setStyleSheet(QString("DashboardStatusBar { background-color: %1; border-top: 1px solid %2; }")
                      .arg(kBgPanel, kBorder));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 0, 14, 0);
    layout->setSpacing(16);

    auto* brand = new QLabel("CODEBEAT v1.0.0", this);
    brand->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; font-weight: 700; border: none;")
            .arg(kTextPrimary));
    layout->addWidget(brand);

    auto* online = new QLabel("● ONLINE", this);
    online->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 9px; border: none;").arg(kAccentGreen));
    layout->addWidget(online);

    auto* sep1 = new QLabel("|", this);
    sep1->setStyleSheet(mutedLabel());
    layout->addWidget(sep1);

    heardQueueLabel_ = new QLabel("📝 HEARD: (empty)", this);
    heardQueueLabel_->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 9px; border: none;").arg(kTextSecondary));
    layout->addWidget(heardQueueLabel_);

    autoRefreshLabel_ = new QLabel("↻ AUTO REFRESH: OFF", this);
    autoRefreshLabel_->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 9px; border: none;").arg(kTextSecondary));
    layout->addWidget(autoRefreshLabel_);

    layout->addStretch();

    cpuMini_ = makeMiniStat(this, "CPU");
    ramMini_ = makeMiniStat(this, "RAM");
    diskMini_ = makeMiniStat(this, "Disk");
    gpuMini_ = makeMiniStat(this, "GPU");
    netMini_ = makeMiniStat(this, "Net");
    for (auto* label : {cpuMini_, ramMini_, diskMini_, gpuMini_, netMini_}) {
        layout->addWidget(label);
    }

    auto* bellIcon = new QLabel(this);
    bellIcon->setPixmap(themedIcon("notification-symbolic", QStyle::SP_MessageBoxWarning).pixmap(13, 13));
    layout->addWidget(bellIcon);

    clockLabel_ = new QLabel(this);
    clockLabel_->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; font-weight: 600; border: none;")
            .arg(kTextPrimary));
    layout->addWidget(clockLabel_);

    auto* userIcon = new QLabel(this);
    userIcon->setPixmap(themedIcon("avatar-default", QStyle::SP_DirHomeIcon).pixmap(13, 13));
    layout->addWidget(userIcon);

    auto* clockTimer = new QTimer(this);
    clockTimer->setInterval(1000);
    QObject::connect(clockTimer, &QTimer::timeout, this, [this]() {
        clockLabel_->setText(QDateTime::currentDateTime().toString("h:mm AP  ddd, MMM d yyyy"));
    });
    clockTimer->start();
    clockLabel_->setText(QDateTime::currentDateTime().toString("h:mm AP  ddd, MMM d yyyy"));
}

void DashboardStatusBar::updateStats(const SystemStats::Snapshot& snap) {
    cpuMini_->setText(QString("CPU %1%").arg(qRound(snap.cpuPercent)));
    ramMini_->setText(QString("RAM %1 GB").arg(snap.ramUsedGb, 0, 'f', 1));
    diskMini_->setText(QString("Disk %1%").arg(qRound(snap.diskPercent)));
    gpuMini_->setText(snap.gpuAvailable ? QString("GPU %1%").arg(qRound(snap.gpuPercent)) : QString("GPU n/a"));
    netMini_->setText(QString("Net %1 KB/s").arg(snap.netDownKBs, 0, 'f', 0));
}
