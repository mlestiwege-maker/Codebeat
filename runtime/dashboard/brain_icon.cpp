#include "runtime/dashboard/brain_icon.hpp"

#include <QPainter>
#include <vector>

namespace codebeat::dashboard::brainicon {

BrainPaths buildBrainPaths() {
    // One hemisphere as a cluster of overlapping circles ("gyri"), unioned
    // into a single organic brain-lobe silhouette. Coordinates are for the
    // RIGHT hemisphere (positive dx); the left is the mirror image.
    struct Bump {
        qreal dx, dy, r;
    };
    static const std::vector<Bump> bumps = {
        {0.10, -0.46, 0.17},  // frontal lobe, top near the midline
        {0.30, -0.40, 0.19},  // frontal lobe, outer
        {0.44, -0.20, 0.20},  // parietal bulge
        {0.46, 0.08, 0.20},   // temporal lobe
        {0.34, 0.32, 0.19},   // occipital lobe
        {0.14, 0.44, 0.16},   // lower rear, tapering toward the stem
        {0.02, 0.20, 0.20},   // inner fill, keeps the midline solid
        {0.18, -0.06, 0.24},  // central mass, largest — fills the core
        {0.04, 0.48, 0.09},   // small brainstem hint
    };

    auto buildLobe = [](qreal sign) {
        QPainterPath path;
        for (const auto& b : bumps) {
            QPainterPath c;
            c.addEllipse(QPointF(sign * b.dx, b.dy), b.r, b.r);
            path = path.united(c);
        }
        return path;
    };

    auto buildFolds = [](qreal sign) {
        QPainterPath folds;
        folds.moveTo(sign * 0.10, -0.34);
        folds.cubicTo(sign * 0.22, -0.30, sign * 0.20, -0.16, sign * 0.34, -0.12);
        folds.moveTo(sign * 0.08, -0.10);
        folds.cubicTo(sign * 0.20, -0.04, sign * 0.18, 0.10, sign * 0.32, 0.14);
        folds.moveTo(sign * 0.10, 0.18);
        folds.cubicTo(sign * 0.20, 0.24, sign * 0.16, 0.34, sign * 0.26, 0.38);
        return folds;
    };

    BrainPaths paths;
    paths.left = buildLobe(-1.0);
    paths.right = buildLobe(1.0);
    paths.leftFolds = buildFolds(-1.0);
    paths.rightFolds = buildFolds(1.0);
    return paths;
}

QPixmap renderBrainPixmap(int sizePx) {
    QPixmap pixmap(sizePx, sizePx);
    pixmap.fill(Qt::transparent);

    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);

    static const BrainPaths paths = buildBrainPaths();
    const qreal scale = sizePx * 0.46;
    const QPointF center(sizePx / 2.0, sizePx / 2.0);

    p.translate(center);
    p.scale(scale, scale);
    p.setBrush(Qt::NoBrush);

    const QColor leftColor(80, 190, 255);
    const QColor rightColor(170, 120, 255);

    // Neon glow: draw the path multiple times with decreasing opacity and increasing width
    for (int i = 3; i > 0; --i) {
        const quint8 a = static_cast<quint8>(30 * i);
        QPen glowL(QColor(leftColor.red(), leftColor.green(), leftColor.blue(), a), (3.0 + i * 1.5) / scale);
        glowL.setJoinStyle(Qt::RoundJoin);
        p.setPen(glowL);
        p.drawPath(paths.left);
        p.drawPath(paths.leftFolds);

        QPen glowR(QColor(rightColor.red(), rightColor.green(), rightColor.blue(), a), (3.0 + i * 1.5) / scale);
        glowR.setJoinStyle(Qt::RoundJoin);
        p.setPen(glowR);
        p.drawPath(paths.right);
        p.drawPath(paths.rightFolds);
    }

    QPen leftPen(leftColor, 3.4 / scale);
    leftPen.setJoinStyle(Qt::RoundJoin);
    p.setPen(leftPen);
    p.drawPath(paths.left);
    p.drawPath(paths.leftFolds);

    QPen rightPen(rightColor, 3.4 / scale);
    rightPen.setJoinStyle(Qt::RoundJoin);
    p.setPen(rightPen);
    p.drawPath(paths.right);
    p.drawPath(paths.rightFolds);

    QPen dividePen(QColor(235, 245, 255), 2.2 / scale);
    p.setPen(dividePen);
    p.drawLine(QPointF(0, -0.44), QPointF(0, 0.46));

    return pixmap;
}

}  // namespace codebeat::dashboard::brainicon
