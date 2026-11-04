#include "runtime/dashboard/charts_panel.hpp"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QProcess>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QGridLayout>
#include <QPushButton>

#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

ChartsPanel::ChartsPanel(QWidget* parent) : QWidget(parent) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // Header bar
    auto* headerBar = new QFrame(this);
    headerBar->setStyleSheet(
        QString("QFrame { background-color: %1; border-bottom: 1px solid %2; }")
            .arg(kBgPanel, kBorder));
    auto* headerLayout = new QHBoxLayout(headerBar);
    headerLayout->setContentsMargins(20, 12, 20, 12);
    auto* headerTitle = new QLabel("📊 Charts", headerBar);
    headerTitle->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 18px; font-weight: 700; border: none;")
                                 .arg(kTextPrimary));
    headerLayout->addWidget(headerTitle);
    headerLayout->addStretch();
    auto* refreshBtn = new QPushButton("Refresh", headerBar);
    refreshBtn->setStyleSheet(QString("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 6px; padding: 4px 12px; font-size: 11px; }")
                                 .arg(kBgInset, kTextPrimary, kBorder));
    refreshBtn->setCursor(Qt::PointingHandCursor);
    QObject::connect(refreshBtn, &QPushButton::clicked, this, [this]() { refreshCharts(); });
    headerLayout->addWidget(refreshBtn);
    outer->addWidget(headerBar);

    scroll_ = new QScrollArea(this);
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setStyleSheet("QScrollArea { background: transparent; border: none; }");
    outer->addWidget(scroll_);

    content_ = new QWidget(scroll_);
    content_->setStyleSheet(QString("background-color: %1;").arg(kBgApp));
    cardsLayout_ = new QVBoxLayout(content_);
    cardsLayout_->setContentsMargins(20, 20, 20, 20);
    cardsLayout_->setSpacing(16);
    scroll_->setWidget(content_);

    refreshCharts();
}

void ChartsPanel::setChartDir(const QString& dir) {
    chartDir_ = dir;
    refreshCharts();
}

void ChartsPanel::refreshCharts() {
    rebuildCards();
}

void ChartsPanel::rebuildCards() {
    // Clear existing cards
    QLayoutItem* item;
    while ((item = cardsLayout_->takeAt(0)) != nullptr) {
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    if (chartDir_.isEmpty()) {
        auto* label = new QLabel("No chart directory set.", content_);
        label->setStyleSheet(mutedLabel());
        cardsLayout_->addWidget(label);
        return;
    }

    QDir dir(chartDir_);
    if (!dir.exists()) {
        auto* label = new QLabel("No charts stored yet. Ask the AI to generate a chart!", content_);
        label->setStyleSheet(mutedLabel());
        cardsLayout_->addWidget(label);
        return;
    }

    const auto files = dir.entryList({"chart_*.json"}, QDir::Files, QDir::Time);
    if (files.isEmpty()) {
        auto* label = new QLabel("No charts stored yet. Ask the AI to generate a chart!", content_);
        label->setStyleSheet(mutedLabel());
        cardsLayout_->addWidget(label);
        cardsLayout_->addStretch();
        return;
    }

    // Header
    auto* header = new QLabel("📊 Stored Charts", content_);
    header->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 16px; font-weight: 700; border: none;")
                             .arg(kTextPrimary));
    cardsLayout_->addWidget(header);

    auto* subtitle = new QLabel(QString("%1 chart(s) stored").arg(files.size()), content_);
    subtitle->setStyleSheet(mutedLabel());
    cardsLayout_->addWidget(subtitle);

    // Grid layout for chart cards
    auto* grid = new QGridLayout();
    grid->setSpacing(12);
    cardsLayout_->addLayout(grid);

    int row = 0, col = 0;
    const int cols = 3;

    for (const auto& f : files) {
        QFile file(dir.absoluteFilePath(f));
        if (!file.open(QIODevice::ReadOnly)) continue;
        const auto doc = QJsonDocument::fromJson(file.readAll());
        file.close();
        if (!doc.isObject()) continue;

        const auto obj = doc.object();
        const QString title = obj.value("title").toString("Untitled");
        const QString type = obj.value("type").toString("bar");
        const int dataCount = obj.value("data").toArray().size();
        const QString chartId = obj.value("id").toString();
        const QString createdAt = obj.value("created_at").toString();

        auto* card = new QFrame(content_);
        card->setStyleSheet(cardFrame(QColor(kAccentCyan)));
        card->setCursor(Qt::PointingHandCursor);
        card->setMinimumHeight(120);

        auto* cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(12, 10, 12, 10);
        cardLayout->setSpacing(4);

        // Chart icon
        auto* iconLabel = new QLabel("📊", card);
        iconLabel->setStyleSheet("font-size: 24px; border: none;");
        cardLayout->addWidget(iconLabel, 0, Qt::AlignCenter);

        // Title
        auto* titleLabel = new QLabel(title, card);
        titleLabel->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 13px; font-weight: 700; border: none;")
                                     .arg(kTextPrimary));
        titleLabel->setWordWrap(true);
        cardLayout->addWidget(titleLabel, 0, Qt::AlignCenter);

        // Type and data count
        auto* infoLabel = new QLabel(QString("%1 • %2 points").arg(type).arg(dataCount), card);
        infoLabel->setStyleSheet(mutedLabel());
        cardLayout->addWidget(infoLabel, 0, Qt::AlignCenter);

        // Created date
        auto* dateLabel = new QLabel(createdAt.left(10), card);
        dateLabel->setStyleSheet(mutedLabel());
        cardLayout->addWidget(dateLabel, 0, Qt::AlignCenter);

        // Open button
        auto* openBtn = new QPushButton("Open", card);
        openBtn->setStyleSheet(QString("QPushButton { background-color: %1; color: #fff; border: none; border-radius: 6px; padding: 4px 12px; font-size: 11px; }")
                                  .arg(kAccentCyan));
        openBtn->setCursor(Qt::PointingHandCursor);
        QObject::connect(openBtn, &QPushButton::clicked, this, [this, chartId]() {
            emit chartOpenRequested(chartId);
        });
        cardLayout->addWidget(openBtn, 0, Qt::AlignCenter);

        grid->addWidget(card, row, col);
        col++;
        if (col >= cols) {
            col = 0;
            row++;
        }
    }

    cardsLayout_->addStretch();
}
