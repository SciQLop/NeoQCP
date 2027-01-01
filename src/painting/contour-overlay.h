#pragma once
#include <QColor>
#include <QFont>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QVector>
#include <cstdint>
#include <datasource/async-pipeline.h>
#include <memory>
#include <optional>
#include <painting/contour-extractor.h>
#include <vector>

class QCPAxis;
class QCPAbstractDataSource2D;
class QCPColormapRenderer;
class QCPPainter;
class QPainter;

//! What one tracing job gives.
struct QCPContourTrace
{
    uint64_t id = 0; //!< different for each trace, and higher for a later one
    QVector<double> levels;
    std::vector<QCPContourExtractor::ContourLine> lines;
};
using QCPContourPipeline = QCPAsyncPipeline<QCPAbstractDataSource2D, QCPContourTrace>;

/*!
  Contour lines and their labels over the cells of a 2D source.

  A worker thread traces the lines through the source's own cells, in data units. So a pan or a zoom
  only draws them elsewhere: they are traced again for other cells, levels or axis scales, and when a
  zoom shows a source with more cells than pixels in another detail.

  On screen the lines and labels are GPU quads over the image of a QCPColormapRenderer; exports and
  painter-drawn images get them painted.
*/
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

    QCPContourOverlay(QCPColormapRenderer& renderer, QCPPipelineScheduler* scheduler);

    // A change of these shows after the next retrace().
    void setLevels(const QVector<double>& levels);
    [[nodiscard]] QVector<double> levels() const { return mLevels; }
    void setAutoLevels(int count);
    [[nodiscard]] int autoLevelCount() const { return mAutoCount; }
    //! The cells to trace; null for none. The same source again means that its values changed.
    void setSource(std::shared_ptr<const QCPAbstractDataSource2D> source);
    void setOptions(const QCPContourExtractor::Options& options) { mOptions = options; }
    void setView(const QCPContourExtractor::View& view) { mView = view; }

    void setPen(const QPen& pen) { mPen = pen; }
    [[nodiscard]] QPen pen() const { return mPen; }
    void setLabelsEnabled(bool enabled) { mLabelsEnabled = enabled; }
    [[nodiscard]] bool labelsEnabled() const { return mLabelsEnabled; }
    [[nodiscard]] bool active() const { return !mLevels.isEmpty() || mAutoCount > 0; }

    //! Starts a job when the lines are not for the current source, levels, options and view. Not
    //! during a paint: a slot of the pipeline's busyChanged may delete the owner.
    void retrace();
    [[nodiscard]] QCPContourPipeline& pipeline() { return mPipeline; }
    [[nodiscard]] bool isBusy() const { return mTraced && mPipeline.isBusy(); }

    //! After the renderer drew the image. An export traces here what the screen does not have.
    void draw(QCPPainter* painter, const QCPAxis* keyAxis, const QCPAxis* valueAxis);

    // Exposed for tests: the levels, connected lines and labels of the last draw.
    [[nodiscard]] QVector<double> lastLevels() const { return mLastLevels; }
    [[nodiscard]] int lastLineCount() const { return mLastLineCount; }
    [[nodiscard]] const QVector<Label>& lastLabels() const { return mLastLabels; }
    //! How many draws had to trace. Repeated exports of one frame must not do it again.
    [[nodiscard]] uint64_t tracesWhileDrawing() const { return mTracesWhileDrawing; }

private:
    //! Everything the lines depend on.
    struct Wanted
    {
        uint64_t source = 0;
        QVector<double> levels;
        int autoCount = 0;
        QCPContourExtractor::Options options;
        QCPContourExtractor::View view;
        bool operator==(const Wanted&) const = default;
    };
    struct Bounds;

    //! A label on its line. It keeps its place in the data while the plot pans.
    struct PlacedLabel
    {
        std::size_t line = 0;
        std::size_t piece = 0;
        double level = 0;
        QString text;
        QPointF place; //!< data units
        double angle = 0;
    };
    //! What the labels were placed for, a pan aside.
    struct LabelFrame
    {
        uint64_t trace = 0;
        QFont font;
        double key = 0, value = 0; //!< the pixels one unit of each axis takes, in the space of its scale
        bool keyLog = false, valueLog = false;
        [[nodiscard]] bool fits(const LabelFrame& other) const;
    };
    class Projection;

    [[nodiscard]] std::optional<Wanted> wanted() const;
    [[nodiscard]] static std::shared_ptr<QCPContourTrace>
    trace(const QCPAbstractDataSource2D& source, const Wanted& wanted, Bounds& bounds, uint64_t id);
    [[nodiscard]] const QCPContourTrace* traceToDraw(bool exporting);

    void uploadLines(const QCPContourTrace& trace, const Projection& projection);
    void paintLines(QPainter* painter, const QCPContourTrace& trace, const Projection& projection) const;
    void placeLabels(std::vector<PlacedLabel>& labels, const QCPContourTrace& trace,
                     const Projection& projection, const QFont& font) const;
    void updateLabels(const QCPContourTrace& trace, const Projection& projection, const QFont& font);
    void uploadLabels(const Projection& projection, const QFont& font, double dpr);
    void paintLabels(QPainter* painter, const std::vector<PlacedLabel>& labels,
                     const Projection& projection, const QFont& font) const;
    void reportLabels(const std::vector<PlacedLabel>& labels, const Projection& projection);
    void clearGpu();

    QCPColormapRenderer& mRenderer;
    QVector<double> mLevels;
    int mAutoCount = 0;
    QPen mPen { Qt::white, 1.0 };
    bool mLabelsEnabled = false;

    std::shared_ptr<const QCPAbstractDataSource2D> mSource;
    uint64_t mSourceId = 0;
    //! Read from the whole source once, by the first job that needs it.
    std::shared_ptr<Bounds> mBounds;
    QCPContourExtractor::Options mOptions;
    QCPContourExtractor::View mView;
    std::optional<Wanted> mTraced; //!< what the running job, or the last one, was for
    uint64_t mOldestId = 0; //!< traces asked for before the contours were last turned off are older
    QCPContourPipeline mPipeline;

    std::optional<Wanted> mExported;
    std::shared_ptr<const QCPContourTrace> mExportTrace;

    //! The view the lines on the GPU are relative to, in the space of the axis scales: so their
    //! 32-bit places stay exact however far the axes are from zero.
    QRectF mLineFrame;
    bool mLineFrameKeyLog = false, mLineFrameValueLog = false;

    std::vector<PlacedLabel> mLabels;
    LabelFrame mLabelFrame;
    uint64_t mLabelsId = 0; //!< of the set in mLabels
    //! What the label tiles on the GPU were painted for, and the size of one.
    struct TileKey
    {
        uint64_t labels = 0;
        double dpr = 0;
        QColor color;
        bool operator==(const TileKey&) const = default;
    };
    TileKey mTileKey;
    QSize mTileSize;

    QVector<double> mLastLevels;
    int mLastLineCount = 0;
    QVector<Label> mLastLabels;
    uint64_t mTracesWhileDrawing = 0;
};
