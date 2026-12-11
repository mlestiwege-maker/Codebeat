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

    // 0 = Dusk City, 1 = Day Sky, 2 = Night Space, 3 = Aurora
    void setScene(int scene);
    int scene() const { return scene_; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void regenerate();

    QPixmap cache_;
    int scene_{0};
};
