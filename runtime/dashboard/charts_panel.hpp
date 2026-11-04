#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QVBoxLayout;
class QHBoxLayout;
class QScrollArea;
QT_END_NAMESPACE

// Charts panel — displays stored charts in a grid layout similar to ChatGPT.
// Each chart card shows a thumbnail and title, clicking opens the full chart.

class ChartsPanel final : public QWidget {
    Q_OBJECT
public:
    explicit ChartsPanel(QWidget* parent = nullptr);

    void refreshCharts();

    void setChartDir(const QString& dir);

signals:
    void chartOpenRequested(const QString& chartId);

private:
    void rebuildCards();
    QString chartDir_;
    QScrollArea* scroll_{nullptr};
    QWidget* content_{nullptr};
    QVBoxLayout* cardsLayout_{nullptr};
};
