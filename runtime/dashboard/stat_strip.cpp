#include "runtime/dashboard/stat_strip.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QVBoxLayout>

#include "runtime/dashboard/segmented_bar.hpp"
#include "runtime/dashboard/sparkline.hpp"
#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

QFrame* makeCard(QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setStyleSheet(cardFrame());
    card->setMinimumHeight(66);
    return card;
}

QLabel* makeIcon(QWidget* parent, const QString& themeIcon, QStyle::StandardPixmap fallback,
                  const QColor& tint) {
    auto* icon = new QLabel(parent);
    QPixmap pix = themedIcon(themeIcon, fallback).pixmap(22, 22);
    icon->setPixmap(pix);
    icon->setFixedSize(30, 30);
    icon->setAlignment(Qt::AlignCenter);
    icon->setStyleSheet(QString("background-color: rgba(%1,%2,%3,30); border-radius: 15px; border: none;")
                             .arg(tint.red())
                             .arg(tint.green())
                             .arg(tint.blue()));
    return icon;
}

QLabel* makeLabel(QWidget* parent, const QString& text, const QString& css) {
    auto* label = new QLabel(text, parent);
    label->setStyleSheet(css + " border: none;");
    return label;
}

void pushHistory(QVector<qreal>& history, qreal value, int cap) {
    history.push_back(value);
    while (history.size() > cap) {
        history.pop_front();
    }
}

}  // namespace

StatStrip::StatStrip(QWidget* parent) : QWidget(parent) {
    setStyleSheet(
        QString("StatStrip { background-color: %1; border-top: 1px solid %2; border-bottom: 1px solid %2; }")
            .arg(kBgApp, kBorder));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 10, 14, 10);
    layout->setSpacing(10);

    // CPU
    {
        auto* card = makeCard(this);
        card->setStyleSheet(cardFrame(QColor(kAccentGreen)));
        auto* row = new QHBoxLayout(card);
        row->setContentsMargins(12, 8, 12, 8);
        row->setSpacing(10);
        row->addWidget(makeIcon(card, "cpu", QStyle::SP_DriveHDIcon, QColor(kAccentGreen)));

        auto* textCol = new QWidget(card);
        auto* textLayout = new QVBoxLayout(textCol);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        textLayout->addWidget(makeLabel(textCol, "CPU", mutedLabel()));
        cpuValue_ = makeLabel(textCol, "--%",
            QString("color: %1; font-family: Monospace; font-size: 16px; font-weight: 700;").arg(kAccentGreen));
        textLayout->addWidget(cpuValue_);
        row->addWidget(textCol);

        cpuSpark_ = new SparklineWidget(card);
        cpuSpark_->setLineColor(QColor(kAccentGreen));
        cpuSpark_->setMinimumWidth(70);
        row->addWidget(cpuSpark_, 1);
        layout->addWidget(card, 1);
    }

    // RAM
    {
        auto* card = makeCard(this);
        card->setStyleSheet(cardFrame(QColor(kAccentPurple)));
        auto* col = new QVBoxLayout(card);
        col->setContentsMargins(12, 8, 12, 8);
        col->setSpacing(6);
        auto* row = new QHBoxLayout();
        row->addWidget(makeIcon(card, "media-memory", QStyle::SP_DriveHDIcon, QColor(kAccentPurple)));
        auto* textCol = new QWidget(card);
        auto* textLayout = new QVBoxLayout(textCol);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        textLayout->addWidget(makeLabel(textCol, "RAM", mutedLabel()));
        ramValue_ = makeLabel(textCol, "-- GB / -- GB   --%",
            QString("color: %1; font-family: Monospace; font-size: 12px; font-weight: 700;").arg(kAccentPurple));
        textLayout->addWidget(ramValue_);
        row->addWidget(textCol);
        row->addStretch();
        col->addLayout(row);
        ramBar_ = new SegmentedBar(card);
        ramBar_->setFillColor(QColor(kAccentPurple));
        col->addWidget(ramBar_);
        layout->addWidget(card, 1);
    }

    // Disk
    {
        auto* card = makeCard(this);
        card->setStyleSheet(cardFrame(QColor(kAccentOrange)));
        auto* col = new QVBoxLayout(card);
        col->setContentsMargins(12, 8, 12, 8);
        col->setSpacing(6);
        auto* row = new QHBoxLayout();
        row->addWidget(makeIcon(card, "drive-harddisk", QStyle::SP_DriveHDIcon, QColor(kAccentOrange)));
        auto* textCol = new QWidget(card);
        auto* textLayout = new QVBoxLayout(textCol);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        textLayout->addWidget(makeLabel(textCol, "DISK", mutedLabel()));
        diskValue_ = makeLabel(textCol, "-- GB / -- GB   --%",
            QString("color: %1; font-family: Monospace; font-size: 12px; font-weight: 700;").arg(kAccentOrange));
        textLayout->addWidget(diskValue_);
        row->addWidget(textCol);
        row->addStretch();
        col->addLayout(row);
        diskBar_ = new SegmentedBar(card);
        diskBar_->setFillColor(QColor(kAccentOrange));
        col->addWidget(diskBar_);
        layout->addWidget(card, 1);
    }

    // GPU
    {
        auto* card = makeCard(this);
        card->setStyleSheet(cardFrame(QColor(kAccentPink)));
        auto* row = new QHBoxLayout(card);
        row->setContentsMargins(12, 8, 12, 8);
        row->setSpacing(10);
        row->addWidget(makeIcon(card, "video-display", QStyle::SP_ComputerIcon, QColor(kAccentPink)));

        auto* textCol = new QWidget(card);
        auto* textLayout = new QVBoxLayout(textCol);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        textLayout->addWidget(makeLabel(textCol, "GPU", mutedLabel()));
        gpuValue_ = makeLabel(textCol, "Detecting...",
            QString("color: %1; font-family: Monospace; font-size: 11px; font-weight: 700;").arg(kAccentPink));
        textLayout->addWidget(gpuValue_);
        gpuSub_ = makeLabel(textCol, "", mutedLabel());
        textLayout->addWidget(gpuSub_);
        row->addWidget(textCol);

        gpuSpark_ = new SparklineWidget(card);
        gpuSpark_->setLineColor(QColor(kAccentPink));
        gpuSpark_->setMinimumWidth(60);
        row->addWidget(gpuSpark_, 1);
        layout->addWidget(card, 1);
    }

    // Network
    {
        auto* card = makeCard(this);
        card->setStyleSheet(cardFrame(QColor(kAccentPurple)));
        auto* row = new QHBoxLayout(card);
        row->setContentsMargins(12, 8, 12, 8);
        row->setSpacing(10);
        row->addWidget(makeIcon(card, "network-wired", QStyle::SP_DriveNetIcon, QColor(kAccentPurple)));

        auto* textCol = new QWidget(card);
        auto* textLayout = new QVBoxLayout(textCol);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        textLayout->addWidget(makeLabel(textCol, "NETWORK", mutedLabel()));
        netDownValue_ = makeLabel(textCol, "↓ -- KB/s",
            QString("color: %1; font-family: Monospace; font-size: 11px; font-weight: 700;").arg(kAccentPurple));
        textLayout->addWidget(netDownValue_);
        netUpValue_ = makeLabel(textCol, "↑ -- KB/s",
            QString("color: %1; font-family: Monospace; font-size: 11px; font-weight: 700;").arg(kTextSecondary));
        textLayout->addWidget(netUpValue_);
        row->addWidget(textCol);

        netSpark_ = new SparklineWidget(card);
        netSpark_->setLineColor(QColor(kAccentPurple));
        netSpark_->setMinimumWidth(60);
        row->addWidget(netSpark_, 1);
        layout->addWidget(card, 1);
    }
}

void StatStrip::updateStats(const SystemStats::Snapshot& snap) {
    cpuValue_->setText(QString("%1%").arg(qRound(snap.cpuPercent)));
    pushHistory(cpuHistory_, snap.cpuPercent, kHistoryLen);
    cpuSpark_->setData(cpuHistory_);

    ramValue_->setText(QString("%1 GB / %2 GB   %3%")
                            .arg(snap.ramUsedGb, 0, 'f', 1)
                            .arg(snap.ramTotalGb, 0, 'f', 1)
                            .arg(qRound(snap.ramPercent)));
    ramBar_->setPercent(qRound(snap.ramPercent));

    diskValue_->setText(QString("%1 GB / %2 GB   %3%")
                             .arg(snap.diskUsedGb, 0, 'f', 0)
                             .arg(snap.diskTotalGb, 0, 'f', 0)
                             .arg(qRound(snap.diskPercent)));
    diskBar_->setPercent(qRound(snap.diskPercent));

    if (snap.gpuAvailable) {
        gpuValue_->setText(QString("%1   %2%").arg(snap.gpuName, QString::number(qRound(snap.gpuPercent))));
        gpuSub_->setText(QString("%1°C").arg(qRound(snap.gpuTempC)));
        pushHistory(gpuHistory_, snap.gpuPercent, kHistoryLen);
        gpuSpark_->setData(gpuHistory_);
    } else {
        gpuValue_->setText("No GPU detected");
        gpuSub_->setText("nvidia-smi unavailable");
    }

    netDownValue_->setText(QString("↓ %1 KB/s").arg(snap.netDownKBs, 0, 'f', 1));
    netUpValue_->setText(QString("↑ %1 KB/s").arg(snap.netUpKBs, 0, 'f', 1));
    pushHistory(netHistory_, snap.netDownKBs, kHistoryLen);
    netSpark_->setData(netHistory_);
}
