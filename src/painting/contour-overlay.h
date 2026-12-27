#pragma once
#include <QFont>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QVector>
#include <axis/axis.h>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>
#include <painting/contour-extractor.h>
#include "../data-adapters.h"

class QCPColorMapData;
class QCPDrawContext;
class QPainter;

//! How one contour level is drawn and labelled: its own pen and text when set, else the contour
//! pen and the formatted level.
struct QCPContourStyle
{
    double level = 0;
    std::optional<QPen> pen = std::nullopt;
    QString label = { };
    bool operator==(const QCPContourStyle&) const = default;
};

//! How contour levels are written: printf-style format letter and precision.
struct QCPContourLabelFormat
{
    char format = 'g';
    int precision = 4;
    bool operator==(const QCPContourLabelFormat&) const = default;
};

/*!
  The levels of a contour overlay: true for five automatic levels, a count for that many automatic
  levels, or a list of explicit levels. None means no contours.
*/
struct QCPContourLevels
{
    int autoCount = 0;
    QVector<double> explicitLevels = { };

    QCPContourLevels() = default;
    QCPContourLevels(bool on) : autoCount(on ? 5 : 0) { }
    QCPContourLevels(int count) : autoCount(count > 0 ? count : 0) { }
    QCPContourLevels(std::initializer_list<double> list)
            : explicitLevels(list.begin(), list.end())
    {
    }

    template <QCPNumberRange L>
    QCPContourLevels(const L& list)
            : explicitLevels(qcp::detail::toContainer<QVector<double>>(list))
    {
    }
    [[nodiscard]] bool active() const { return autoCount > 0 || !explicitLevels.isEmpty(); }
};

/*!
  The contour overlay a colour-map shortcut asks for: its levels, and optionally a pen, per-level
  styles, a label format and label visibility.
*/
struct QCPContourOptions
{
    QCPContourLevels levels = { };
    std::optional<QPen> pen = std::nullopt;
    QVector<QCPContourStyle> styles = { };
    QCPContourLabelFormat labelFormat = { };
    bool labels = false;
};

//! Contour lines and their labels over a colourised grid.
//!
//! The lines are recorded as data-space polylines, so a pan, an axis scale change or a reversal
//! need no rebuild. Labels are text commands recorded once over the lines, with the line cut
//! under each label's box.
class QCPContourOverlay
{
public:
    struct Label
    {
        double level;
        QPointF position; //!< pixels
    };

    //! Pixels between two labels of one level, and between any two labels.
    static constexpr double kLabelSpacing = 120.0;
    static constexpr double kLabelClearance = 30.0;
    //! Grid cells marched per dimension on screen; exports march the full grid.
    static constexpr int kScreenMaxDim = 300;

    QCPContourOverlay() = default;

    // The setters return whether the value they report moved: an equal pen, style, format or flag
    // is left alone; the levels always apply, since they also choose between automatic and explicit.
    [[nodiscard]] bool setLevels(const QVector<double>& levels);

    [[nodiscard]] QVector<double> levels() const { return mLevels; }

    [[nodiscard]] bool setAutoLevels(int count);

    [[nodiscard]] int autoLevelCount() const { return mAutoCount; }

    [[nodiscard]] bool setPen(const QPen& pen);

    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] bool setStyles(const QVector<QCPContourStyle>& styles);

    [[nodiscard]] QVector<QCPContourStyle> styles() const { return mStyles; }

    [[nodiscard]] bool setLabelFormat(const QCPContourLabelFormat& format);

    [[nodiscard]] QCPContourLabelFormat labelFormat() const { return mLabelFormat; }

    [[nodiscard]] bool setLabelsEnabled(bool enabled);

    [[nodiscard]] bool labelsEnabled() const { return mLabelsEnabled; }

    [[nodiscard]] bool active() const { return !mLevels.isEmpty() || mAutoCount > 0; }

    //! A new grid replaces the old one.
    void dataChanged() { ++mGeneration; }

    //! Records the lines of \a grid and, labels on, their labels into \a context.
    void update(const QCPColorMapData* grid, QCPDrawContext& context, const QCPScale& dataScale,
                const QCPAxis* keyAxis, const QCPAxis* valueAxis);

    // Exposed for tests: the levels of the last recording and the labels it placed.
    [[nodiscard]] QVector<double> lastLevels() const { return mLastLevels; }

    [[nodiscard]] const QVector<Label>& lastLabels() const { return mLastLabels; }

private:
    struct Key
    {
        uint64_t generation = 0;
        QVector<double> levels;
        int maxDim = 0;
        bool operator==(const Key&) const = default;
    };

    struct ChainSegment
    {
        QPointF a;
        QPointF b;
    };

    struct Chain
    {
        double level = 0;
        QVector<ChainSegment> segments;
    };

    struct Lines
    {
        Key key;
        QVector<QCPContourExtractor::ContourLine> lines;
        QVector<Chain> chains;
    };

    struct PlacedLabel
    {
        double level = 0;
        QPointF position;
        QString text;
        QSize glyphSize;
        double angle = 0;
        QPen pen;
    };

    [[nodiscard]] QVector<double> resolveLevels(const QCPColorMapData* grid,
                                                const QCPScale& dataScale) const;
    [[nodiscard]] const Lines& linesFor(const QCPColorMapData* grid, const Key& key, bool exporting);
    [[nodiscard]] QVector<Chain> buildChains(const QVector<QCPContourExtractor::ContourLine>& lines) const;
    [[nodiscard]] QPen penForLevel(double level) const;
    [[nodiscard]] QString labelForLevel(double level) const;
    [[nodiscard]] QVector<PlacedLabel> placeLabels(const QCPColorMapData* grid, const Lines& lines,
                                                   const QCPAxis* keyAxis,
                                                   const QCPAxis* valueAxis);
    void recordLines(QCPDrawContext& context, const QCPColorMapData* grid, const Lines& lines,
                     const QCPScale& keyScale, const QCPScale& valueScale,
                     const QVector<PlacedLabel>& labels) const;
    void recordLabels(QCPDrawContext& context, const QVector<PlacedLabel>& labels) const;
    void clear();

    void invalidate() { ++mGeneration; }

    [[nodiscard]] bool labelFits(const QPointF& at, double level) const;

    QVector<double> mLevels;
    int mAutoCount = 0;
    QPen mPen { Qt::white, 1.0 };
    QVector<QCPContourStyle> mStyles;
    QCPContourLabelFormat mLabelFormat;
    bool mLabelsEnabled = false;

    uint64_t mGeneration = 1;
    //! One slot for the screen resolution, one for exports: switching between them re-marches
    //! nothing.
    Lines mCache[2];
    const Lines* mDrawn = nullptr;
    QVector<double> mLastLevels;
    QVector<Label> mLastLabels;
};

namespace qcp::detail
{
// The shared body of a contour setter: mark the plottable before and after \a edit changes the
// overlay, and pass on whether the overlay reports a change.
template <typename Plottable, typename Edit>
bool editContours(Plottable* plottable, Edit&& edit)
{
    plottable->update();
    const bool changed = edit();
    plottable->update();
    return changed;
}
} // namespace qcp::detail
