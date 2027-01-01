#pragma once
#include <QFont>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QPointer>
#include <QString>
#include <QVector>
#include <axis/axis.h>
#include <datasource/async-pipeline.h>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <vector>
#include <painting/contour-extractor.h>
#include "../data-adapters.h"
#include "../colorgradient.h"

class QCPDataSource2D;
class QCPDrawContext;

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

//! What one tracing job gives.
struct QCPContourTrace
{
    QVector<double> levels;
    std::vector<QCPContourExtractor::ContourLine> lines;
    std::vector<QCPContourExtractor::ContourArea> areas;
};
//! What contours are traced on: a grid or a mesh. A job reads it on its own thread.
class QCP_LIB_DECL QCPContourSource
{
public:
    virtual ~QCPContourSource() = default;
    [[nodiscard]] virtual QCPRange valueRange(bool& found) const = 0;
    [[nodiscard]] virtual QCPContourExtractor::View viewFor(const ViewportParams& viewport) const = 0;
    [[nodiscard]] virtual QCPContourExtractor::Traced trace(const QVector<double>& levels, const QVector<double>& edges,
                                                            const QCPContourExtractor::View& view,
                                                            const QCPContourExtractor::Options& options) const = 0;
};

using QCPContourPipeline = QCPAsyncPipeline<QCPContourSource, QCPContourTrace>;

/*!
  Contour lines and their labels over the cells of a 2D source.

  A worker thread traces the lines through the source's own cells. They are recorded in data units,
  so a pan or a zoom only draws them elsewhere. They are traced again for other cells, levels or axis
  scales, and when a zoom shows a source with more cells than pixels in another detail.

  Labels are placed for the view and for one view on each side of it, and move with the data. So a
  pan records nothing until it leaves that window.
*/
class QCP_LIB_DECL QCPContourOverlay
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

    // The setters return whether the value they report moved: an equal pen, style, format or flag
    // is left alone; the levels always apply, since they also choose between automatic and explicit.
    [[nodiscard]] bool setLevels(const QVector<double>& levels);

    [[nodiscard]] QVector<double> levels() const { return mLevels; }

    [[nodiscard]] bool setAutoLevels(int count);

    [[nodiscard]] int autoLevelCount() const { return mAutoCount; }

    //! Areas filled under the lines. \see QCP::ContourFill
    [[nodiscard]] bool setFill(QCP::ContourFill fill);

    [[nodiscard]] QCP::ContourFill fill() const { return mFill; }

    [[nodiscard]] bool fills() const { return mFill != QCP::ContourFill::None && active(); }

    //! The levels \a count stands for, for values from \a bounds: round numbers on a linear scale.
    [[nodiscard]] static QVector<double> automaticLevels(const QCPRange& bounds, int count, const QCPScale& dataScale,
                                                         QCP::ContourFill fill = QCP::ContourFill::None);

    //! The levels of the filled areas; none when nothing is filled. Automatic levels need the range of
    //! the values, which this finds when no trace has.
    [[nodiscard]] QCPColorBands bands() const;

    [[nodiscard]] bool setPen(const QPen& pen);

    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] bool setStyles(const QVector<QCPContourStyle>& styles);

    [[nodiscard]] QVector<QCPContourStyle> styles() const { return mStyles; }

    [[nodiscard]] bool setLabelFormat(const QCPContourLabelFormat& format);

    [[nodiscard]] QCPContourLabelFormat labelFormat() const { return mLabelFormat; }

    [[nodiscard]] bool setLabelsEnabled(bool enabled);

    [[nodiscard]] bool labelsEnabled() const { return mLabelsEnabled; }

    [[nodiscard]] bool active() const { return !mLevels.isEmpty() || mAutoCount > 0; }

    //! Where the tracing runs. Its finished() asks for a repaint, its isBusy() is part of the owner's.
    [[nodiscard]] QCPContourPipeline& pipeline() { return mPipeline; }
    [[nodiscard]] const QCPContourPipeline& pipeline() const { return mPipeline; }

    //! The cells to trace; null for none. Starts nothing: call \ref retrace, outside a paint.
    void setSource(std::shared_ptr<const QCPContourSource> source);
    void setSource(const std::shared_ptr<const QCPDataSource2D>& grid);
    void setOptions(const QCPContourExtractor::Options& options);
    //! Traces when the lines are for other cells, levels, options or axes than those of now.
    void retrace();
    //! Lets go of the source, and traces nothing any more.
    void freeSource();

    //! Follows the ranges, scales and size of \a keyAxis and \a valueAxis; null for none.
    void followAxes(QCPAxis* keyAxis, QCPAxis* valueAxis);

    //! Records the lines and, labels on, their labels into \a context. An export traces here what
    //! the screen does not have. An area takes the colour \a colourOf gives the middle of its two levels.
    void draw(QCPDrawContext& context, const std::function<QRgb(double)>& colourOf);

    //! Labels are turned for the directions the axes point in: a number for those, 0 without labels.
    [[nodiscard]] int directionsOfLabels() const;

    // Exposed for tests: the levels of the last recording and the labels it placed.
    [[nodiscard]] QVector<double> lastLevels() const { return mLastLevels; }

    [[nodiscard]] const QVector<Label>& lastLabels() const { return mLastLabels; }

private:
    //! Everything the lines depend on.
    struct Wanted
    {
        std::shared_ptr<const QCPContourSource> source;
        QVector<double> levels;
        int autoCount = 0;
        QCPContourExtractor::Options options;
        QCPContourExtractor::View view;
        QCP::ContourFill fill = QCP::ContourFill::None;
        bool operator==(const Wanted&) const = default;
    };
    struct Bounds;

    [[nodiscard]] std::optional<Wanted> wanted() const;
    [[nodiscard]] bool isTraced(const std::optional<Wanted>& wanted) const
    {
        return !mIsNewSource && wanted == mTraced;
    }
    [[nodiscard]] static std::shared_ptr<QCPContourTrace> trace(const QCPContourSource& source,
                                                                const Wanted& wanted, Bounds& bounds);
    [[nodiscard]] static QVector<double> levelsOf(const QVector<double>& levels, int autoCount,
                                                  const QCPScale& dataScale, QCP::ContourFill fill,
                                                  const Bounds& bounds);
    void drawAreas(QCPDrawContext& context, const QCPContourTrace& trace,
                   const std::function<QRgb(double)>& colourOf) const;
    void drawLines(QCPDrawContext& context, const QCPContourTrace& trace);
    void placeLabels(QCPDrawContext& context, const QCPContourTrace& trace);
    [[nodiscard]] QPen penForLevel(double level) const;
    [[nodiscard]] QString labelForLevel(double level) const;

    QVector<double> mLevels;
    int mAutoCount = 0;
    QCP::ContourFill mFill = QCP::ContourFill::None;
    QPen mPen { Qt::white, 1.0 };
    QVector<QCPContourStyle> mStyles;
    QCPContourLabelFormat mLabelFormat;
    bool mLabelsEnabled = false;

    //! The lines cut under their labels, kept while they are good: the picture under them changes
    //! more often than they do.
    struct Placed;
    std::shared_ptr<Placed> mPlaced;

    std::shared_ptr<const QCPContourSource> mSource;
    QCPContourExtractor::Options mOptions;
    QPointer<QCPAxis> mKeyAxis;
    QPointer<QCPAxis> mValueAxis;
    QList<QMetaObject::Connection> mLinks;
    //! Read from the whole source once, by the first job that needs it.
    std::shared_ptr<Bounds> mBounds;
    std::optional<Wanted> mTraced; //!< what the running job, or the last one, was for
    bool mIsNewSource = false; //!< set since then
    QCPContourPipeline mPipeline { nullptr };

    QVector<double> mLastLevels;
    QVector<Label> mLastLabels;
};
