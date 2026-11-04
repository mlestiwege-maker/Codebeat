#include "runtime/dashboard/monitor_panel.hpp"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include "runtime/dashboard/segmented_bar.hpp"
#include "runtime/dashboard/sparkline.hpp"
#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

void pushCap(QVector<qreal>& history, qreal value) {
    history.push_back(value);
    while (history.size() > 60) {
        history.pop_front();
    }
}

QFrame* makeMetricCard(QWidget* parent, const QString& title, const QColor& tint, QLabel*& valueOut) {
    auto* card = new QFrame(parent);
    card->setStyleSheet(cardFrame(tint));
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    auto* titleLabel = new QLabel(title, card);
    titleLabel->setStyleSheet(panelTitleLabel());
    header->addWidget(titleLabel);
    header->addStretch();
    valueOut = new QLabel("--", card);
    valueOut->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 15px; font-weight: 700; border: none;")
            .arg(tint.name()));
    header->addWidget(valueOut);
    layout->addLayout(header);
    return card;
}

}  // namespace

MonitorPanel::MonitorPanel(QWidget* parent) : QWidget(parent) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(10);

    auto* grid = new QGridLayout();
    grid->setSpacing(10);


    auto* cpuCard = makeMetricCard(this, "CPU", QColor(kAccentGreen), cpuValue_);
    cpuSpark_ = new SparklineWidget(cpuCard);
    cpuSpark_->setLineColor(QColor(kAccentGreen));
    cpuSpark_->setMinimumHeight(60);
    static_cast<QVBoxLayout*>(cpuCard->layout())->addWidget(cpuSpark_, 1);
    grid->addWidget(cpuCard, 0, 0);

    auto* ramCard = makeMetricCard(this, "RAM", QColor(kAccentPurple), ramValue_);
    ramBar_ = new SegmentedBar(ramCard);
    ramBar_->setFillColor(QColor(kAccentPurple));
    ramBar_->setMinimumHeight(16);
    static_cast<QVBoxLayout*>(ramCard->layout())->addWidget(ramBar_);
    static_cast<QVBoxLayout*>(ramCard->layout())->addStretch();
    grid->addWidget(ramCard, 0, 1);

    auto* diskCard = makeMetricCard(this, "Disk", QColor(kAccentOrange), diskValue_);
    diskBar_ = new SegmentedBar(diskCard);
    diskBar_->setFillColor(QColor(kAccentOrange));
    diskBar_->setMinimumHeight(16);
    static_cast<QVBoxLayout*>(diskCard->layout())->addWidget(diskBar_);
    static_cast<QVBoxLayout*>(diskCard->layout())->addStretch();
    grid->addWidget(diskCard, 1, 0);

    auto* netCard = makeMetricCard(this, "Network", QColor(kAccentPink), netValue_);
    netSpark_ = new SparklineWidget(netCard);
    netSpark_->setLineColor(QColor(kAccentPink));
    netSpark_->setMinimumHeight(60);
    static_cast<QVBoxLayout*>(netCard->layout())->addWidget(netSpark_, 1);
    grid->addWidget(netCard, 1, 1);

    auto* gpuCard = makeMetricCard(this, "GPU", QColor(kAccentBlue), gpuValue_);
    gpuSpark_ = new SparklineWidget(gpuCard);
    gpuSpark_->setLineColor(QColor(kAccentBlue));
    gpuSpark_->setMinimumHeight(60);
    static_cast<QVBoxLayout*>(gpuCard->layout())->addWidget(gpuSpark_, 1);
    grid->addWidget(gpuCard, 2, 0, 1, 2);

    outer->addLayout(grid, 1);
}

void MonitorPanel::updateStats(const SystemStats::Snapshot& snap) {
    cpuValue_->setText(QString("%1%").arg(qRound(snap.cpuPercent)));
    pushCap(cpuHistory_, snap.cpuPercent);
    cpuSpark_->setData(cpuHistory_);

    ramValue_->setText(QString("%1 / %2 GB").arg(snap.ramUsedGb, 0, 'f', 1).arg(snap.ramTotalGb, 0, 'f', 1));
    ramBar_->setPercent(qRound(snap.ramPercent));

    diskValue_->setText(QString("%1 / %2 GB").arg(snap.diskUsedGb, 0, 'f', 0).arg(snap.diskTotalGb, 0, 'f', 0));
    diskBar_->setPercent(qRound(snap.diskPercent));

    netValue_->setText(QString("↓%1 ↑%2 KB/s").arg(snap.netDownKBs, 0, 'f', 0).arg(snap.netUpKBs, 0, 'f', 0));
    pushCap(netHistory_, snap.netDownKBs);
    netSpark_->setData(netHistory_);

    if (snap.gpuAvailable) {
        gpuValue_->setText(QString("%1 · %2% · %3°C").arg(snap.gpuName).arg(qRound(snap.gpuPercent)).arg(qRound(snap.gpuTempC)));
        pushCap(gpuHistory_, snap.gpuPercent);
        gpuSpark_->setData(gpuHistory_);
    } else {
        gpuValue_->setText("No GPU detected");
    }
}
