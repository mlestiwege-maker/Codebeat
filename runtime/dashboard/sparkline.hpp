#pragma once

#include <QColor>
#include <QVector>
#include <QWidget>

// Tiny line chart over a static set of sample points, used to give the
// stat cards a "live monitoring" look without any real data source.
class SparklineWidget final : public QWidget {
    Q_OBJECT

public:
    explicit SparklineWidget(QWidget* parent = nullptr);

    void setData(const QVector<qreal>& values);
    void setLineColor(const QColor& color);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVector<qreal> values_;
    QColor color_{0, 216, 255};
};
