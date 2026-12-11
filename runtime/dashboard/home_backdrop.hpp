#pragma once

#include <QPixmap>
#include <QWidget>

// Painted fantasy backdrop for the centre column of the dashboard:
// dusk sky with stars and a planet, layered mountain ridges, a futuristic
// city skyline on the horizon, and lake reflections below. Rendered into
// a cached pixmap (only regenerated on resize), transparent to mouse
// events, and meant to sit behind the home hero / cards via lower().
class HomeBackdrop final : public QWidget {
    Q_OBJECT

public:
    explicit HomeBackdrop(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void regenerate();

    QPixmap cache_;
};
