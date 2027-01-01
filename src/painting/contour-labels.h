#pragma once
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

//! A place for a label: the box it fills, its angle, and how far the line bends under it, then how
//! far it is from the middle of the line. The lowest rank is the best place.
struct QCPContourLabelSpot
{
    QRectF box;
    double angle = 0; //!< degrees, never upside down
    std::pair<int, double> rank;
};

//! The parts of a line of pixels that lie in \a visible, each with its points no more than
//! \a step apart; 0 keeps the line's own points.
[[nodiscard]] std::vector<std::vector<QPointF>> qcpVisibleStrands(std::span<const QPointF> line,
                                                                  const QRectF& visible, double step);

//! The best place in \a visible for a label of \a size on \a line, where \a fits accepts its centre.
//! None where the line is shorter than the text or bends too much under it.
[[nodiscard]] std::optional<QCPContourLabelSpot>
qcpContourLabelSpot(std::span<const QPointF> line, const QSizeF& size, const QRectF& visible,
                    const std::function<bool(const QPointF&)>& fits);
