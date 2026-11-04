#pragma once

#include <QPainterPath>
#include <QPixmap>

namespace codebeat::dashboard::brainicon {

struct BrainPaths {
    QPainterPath left;
    QPainterPath right;
    QPainterPath leftFolds;
    QPainterPath rightFolds;
};

// The stylized outline-brain silhouette (left/right hemisphere lobes plus
// fold-line texture) in local unit coordinates, roughly spanning -0.5..0.5
// around the origin. Shared by the splash screen (which animates/glows it)
// and the dashboard title bar (a small static render) so Codebeat's brain
// mark looks the same everywhere it appears instead of drifting.
BrainPaths buildBrainPaths();

// A small static rendering of the mark — left hemisphere cyan, right
// hemisphere purple, transparent background — for use as a QLabel pixmap
// or QIcon wherever the splash screen's animated version doesn't fit.
QPixmap renderBrainPixmap(int sizePx);

}  // namespace codebeat::dashboard::brainicon
