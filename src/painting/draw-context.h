#pragma once

#include "../axis/range.h"
#include "../coords.h"
#include "../global.h"

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QImage>
#include <QMargins>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QRectF>
#include <QString>

#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <vector>

class QCPAxis;
class QCPAxisRect;
class QCPArea;
struct QCPDrawList;
class QCPCoordinateSystem;
class QCPPainter;
class QCPTheme;
class QCPScatterStyle;

/*!
  \brief How a piece of text is drawn by \ref QCPDrawContext::text.

  What a text command carries besides its position and its string: the font, the colour (the pen its
  renderer draws with), the border pen and the background brush of its box, the alignment that
  places the box relative to the anchor, the flags the glyphs are measured and drawn with, and the
  rotation around the anchor in degrees. \a padding grows the box on every side; the glyphs keep
  their own rect inside it, as QCPItemText places them.

  \a mathText measures and draws through \ref QCPLabelRenderer::defaultRenderer (the LaTeX
  typesetter when the library is built with it). Not set, it leaves the choice to whoever draws the
  text: an item typesets, and a drawing context does not, because the renderer measures a plain
  string one pixel wider and taller than plain font metrics.
*/
struct QCP_LIB_DECL QCPTextStyle
{
    QFont font = { };
    QColor color = { }; //!< the glyphs; an invalid colour means the foreground of whoever draws them
    QPen pen = Qt::NoPen; //!< the box's border
    QBrush brush = Qt::NoBrush; //!< the box's background
    Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignTop;
    int textFlags = Qt::AlignLeft; //!< how the glyphs are measured and drawn inside the box
    QCP::Degrees rotation = { };
    QMarginsF padding = { };
    std::optional<bool> mathText = std::nullopt;

    bool operator==(const QCPTextStyle&) const = default;
};

/*!
  \brief Everything a replay needs from the outside world: the two transforms and the clip.

  The transforms snapshot the axes and the axis rect when the frame is built, so a recorder can hand
  out its frame once per frame and the replay stays independent of what happens to the plot later.
  \a clip is in pixels; an empty clip means no clipping. \a viewport is the whole widget's rect,
  which a QCP::ViewportRatio is a fraction of.
*/
struct QCP_LIB_DECL QCPDrawFrame
{
    QCPTransform transform { };
    QCPRatioTransform ratio { };
    QRectF clip { };
    QRectF viewport { };
};

/*!
  \brief The key range a recording stays valid for, and the scale it was recorded at.

  \a keys is the view's key range widened by one view span on each side, in the key axis' own
  scale space where a width is a span on every scale, the window the resampler already keeps its
  line cache for. A recording that declared this window is reused while the view's key range stays
  inside it, \a scale is the scale it was recorded at, and the key axis' pixels per data unit
  (\a pixelsPerKey) and per unit of scale space (\a pixelsPerScale) are unchanged: a pan inside the
  window only translates the kept geometry. Both magnitudes read the same on a reversed or vertical
  key axis, and on a linear one the two of them are equal.
*/
struct QCP_LIB_DECL QCPKeyWindow
{
    QCPRange keys { };
    double pixelsPerKey = 0.0;
    QCPScale scale { };
    double pixelsPerScale = 0.0;

    //! \a keys with \a pixels more on each side: where the rows lie whose marks, that large on screen,
    //! reach into the window.
    [[nodiscard]] QCPRange widened(double pixels) const;
};

//! Whether \a axis shows another scale than \a window was made for, or a part outside it.
[[nodiscard]] bool qcpLeftTheWindow(const QCPAxis* axis, const std::optional<QCPKeyWindow>& window);

//! The key axis' pixels per data unit, as a magnitude; 0 when the range has no extent.
[[nodiscard]] QCP_LIB_DECL double qcpKeyPixelsPerUnit(const QCPAxis* keyAxis);

//! The key axis' pixels per unit of its scale's scale space, as a magnitude; 0 without a span.
[[nodiscard]] QCP_LIB_DECL double qcpKeyPixelsPerScaleUnit(const QCPAxis* keyAxis);

/*!
  \brief The frame of one axis pair and one clip rect, built without recording anything.

  A recording usually does not depend on the transform, only its replay does, so a cached recording
  can be replayed into a fresh frame without the object drawing itself again. A recording that did
  read the transform is remade when the new one is not a translation of it.
*/
[[nodiscard]] QCP_LIB_DECL QCPDrawFrame qcpMakeFrame(const QCPAxis* keyAxis,
                                                     const QCPAxis* valueAxis,
                                                     const QCPAxisRect* axisRect,
                                                     const QRectF& clip);

//! A frame that fits \a box into \a rect: a replay without axes, as a legend icon does.
[[nodiscard]] QCP_LIB_DECL QCPDrawFrame qcpMakeFittedFrame(const QCPDataBox& box,
                                                           const QRectF& rect);

/*!
  \brief The recorder a drawing object receives: typed helpers that append to a \ref QCPDrawList.

  Every helper takes its geometry in the space that fits it -- data coordinates for series, \ref
  QCP::Position for anything anchored to an axis, a pixel offset or a fraction of the axis rect --
  and the commands keep it that way. A replay resolves the positions through the frame's transforms,
  which is what lets the same recording be drawn again after a pan or a zoom.

  The context is built by the library only (its constructor is private): a drawing object is handed
  one together with the list it records into, and never owns either.
*/
class QCP_LIB_DECL QCPDrawContext
{
public:
    QCPDrawContext(const QCPDrawContext&) = delete;
    QCPDrawContext& operator=(const QCPDrawContext&) = delete;
    ~QCPDrawContext();

    /*!
      The axes the object draws on; positions in \ref QCP::Data go through it.

      A recording is reused across pans and zooms: draw() runs once and the replay maps the same
      data positions through this frame's transform. Draw code must therefore not bake any
      pixel-dependent decision (a line width in pixels, a label placed at a pixel coordinate, a
      decision based on the current range) into the commands. Record what moves with the data as a
      position; ask \ref painter() for anything that needs this frame's pixels.

      Reading the transform is allowed for geometry that is genuinely pixels: the recording then
      carries \ref QCPDrawList::transformDependent and is remade on every change of the transform,
      a pan included, since every baked pixel moved. That is the price QCPBars pays for a width or
      a stacking offset in pixels. It is not free, so a recording that can be expressed in data
      must not read it: QCPBars with a width in plot coordinates never does, and keeps its
      recording across a pan and a zoom.
    */
    [[nodiscard]] const QCPTransform& transform() const;

    /*!
      Marks this recording as depending on this frame's pixels, without reading them.

      A draw whose commands are pixels, but which decides that from something other than the
      transform, asks for the note here instead of reading \ref transform() to get it.
    */
    void noteTransformDependency() const;

    /*!
      The pixels the object may draw in; an empty rect means unclipped.

      This is the clip of the frame in which draw() ran, not necessarily the frame replaying the
      recording: the axis rect can move without the data moving. Reading it therefore counts as
      reading the transform, and the recording carries \ref QCPDrawList::transformDependent: it is
      remade on every change of the transform, so its commands and the clip they were cut for
      always come from the same frame.
    */
    [[nodiscard]] QRectF clip() const;

    //! The colours the plot is themed with, so a recorder can pick its default pen and brush.
    [[nodiscard]] const QCPTheme& theme() const;

    /*!
      The key range this recording stays valid for, and the scale it was recorded at.

      \a keys is the view's key range widened by one view width on each side, the window the
      resampler's line cache already uses. A recording that keeps its geometry in data space stays
      valid, and is translated rather than remade, while the view pans inside that window; it is
      remade once the view leaves the window or \a pixelsPerKey changes (a zoom or a resize).
      Reading this does not count as reading the transform: the recording still moves with the
      data. A drawing that finds nothing to draw in this range asks for the window too, before it
      returns: an empty recording without one stays empty in every other range.

      The frame's coordinate system answers this when it has one, and only a cartesian frame still
      computes it from the key axis. An empty window means unbounded, never the range [0, 0]: a
      caller that culls by it draws everything.

      A non-linear key axis has no constant pixels per data unit, so the window also carries its
      scale and the pixels per unit of that scale's scale space: a pan there stays a translation.
    */
    [[nodiscard]] QCPKeyWindow keyWindow() const;

    /*!
      The value range this recording stays valid for: the view's, widened by one view height on each
      side. As with \ref keyWindow, a pan inside it moves the recording, and a pan out of it or
      another value scale makes it again. For a drawing that leaves out what the view cannot show, such
      as markers that share a pixel.

      Empty, so unbounded, in a frame that is not cartesian.
    */
    [[nodiscard]] QCPRange valueWindow() const;

    /*!
      Whether this frame is an export: a vectorised painter, or one that caches nothing.

      An export resolves what a screen frame would wait for. An object that would record nothing
      because it is still waiting for a resample records it synchronously here, so the export is
      complete. A recording made for an export is remade for the screen, and the other way round.
    */
    [[nodiscard]] bool exporting() const { return mExporting; }

    /*!
      The device pixels per logical pixel of what this frame draws into: the paint buffer's device
      pixel ratio on screen, the export scale of the painter for an export. A recording that builds
      an image at the resolution of what is drawn reads it.
    */
    [[nodiscard]] double devicePixelRatio() const;

    /*!
      Names the datum every command recorded after this draws: an index into the object's own data,
      -1 (the default) for none. A hit on such a command reports the index beside the distance, so a
      click lands on one datum instead of the whole object, and a plottable can hand a one-point
      \ref QCPDataSelection to its caller.
    */
    void setDataIndex(qsizetype index);
    /*!
      Names the part every command recorded after this draws: a number the object gives its own
      pieces, -1 (the default) for none. A hit on such a command reports it (see
      \ref qcpHitPart), so a shape made of a body and an edge tells the caller which one was hit.
    */
    void setPart(int part);

    //! A polyline whose vertices are data coordinates (keys, values).
    void polyline(std::shared_ptr<const std::vector<QPointF>> data, const QPen& pen);
    /*!
      The same, each segment painted in the colour of its first vertex: \a colours holds one entry
      per point, and null means the pen's colour everywhere. A vector of another size is refused
      through the misuse tier and records nothing, since no point could own its colour.
    */
    void polyline(std::shared_ptr<const std::vector<QPointF>> data,
                  std::shared_ptr<const std::vector<QRgb>> colours, const QPen& pen);
    //! A polyline whose vertices each carry their own space.
    void polyline(std::span<const QCP::Position> points, const QPen& pen);
    //! A filled and stroked polygon; its vertices each carry their own space.
    void polygon(std::span<const QCP::Position> points, const QPen& pen, const QBrush& brush = { });
    //! The same polygon, its vertices given in data coordinates: what a QTransform turns and moves.
    void polygon(const QPolygonF& dataPoints, const QPen& pen, const QBrush& brush = { });
    //! The same polygon, its vertices listed: a callout's tail is three positions, not a vector.
    void polygon(std::initializer_list<QCP::Position> points, const QPen& pen,
                 const QBrush& brush = { });
    //! A line between two positions, each in its own space. Holds both inline: no allocation.
    void line(QCP::Position a, QCP::Position b, const QPen& pen);
    /*!
      A disc of \a radius data units around \a centre, so it is an ellipse in pixels whenever the
      axes scale differently. The centre is a data point, with or without a pixel offset riding on
      it; any other space has no data radius and is refused through the misuse tier.
    */
    void circle(QCP::Position centre, double radius, const QPen& pen, const QBrush& brush = { });
    //! A disc of a fixed pixel radius around any position: a legend icon's dot, a marker's head.
    void circle(QCP::Position centre, QCP::PixelLength radius, const QPen& pen,
                const QBrush& brush = { });
    //! The area between two data-space series: \a upper forward, \a lower backward.
    void fillBetween(std::shared_ptr<const std::vector<QPointF>> upper,
                     std::shared_ptr<const std::vector<QPointF>> lower, const QBrush& brush);
    /*!
      Filled triangles in data coordinates, three points each, each in its entry of \a colours. The GPU
      draws them, and a pan moves them. Triangles that share an edge must share its two points
      exactly: then nothing shows between them. Their edges are not antialiased in an export.
      Another number of colours than of triangles is refused through the misuse tier.
    */
    void triangles(std::shared_ptr<const std::vector<QPointF>> corners,
                   std::shared_ptr<const std::vector<QRgb>> colours);
    //! An axis-aligned rectangle between two corners, each in its own space.
    void rect(QCP::Position a, QCP::Position b, const QPen& pen, const QBrush& brush = { });
    //! A rectangle given in data coordinates: x is the key, y the value, as QRectF reads them.
    void rect(const QRectF& dataRect, const QPen& pen, const QBrush& brush = { });
    //! A rectangle whose corners are rounded by \a radius pixels, between two positions.
    void roundedRect(QCP::Position a, QCP::Position b, QCP::PixelLength radius, const QPen& pen,
                     const QBrush& brush = { });
    //! An axis-aligned ellipse inside the rectangle between two corners.
    void ellipse(QCP::Position a, QCP::Position b, const QPen& pen, const QBrush& brush);
    //! One scatter symbol per data-space point.
    void markers(std::shared_ptr<const std::vector<QPointF>> data, const QCPScatterStyle& style);
    //! The same, each symbol in its own colour; one entry per point, null for the style's own.
    void markers(std::shared_ptr<const std::vector<QPointF>> data,
                 std::shared_ptr<const std::vector<QRgb>> colours, const QCPScatterStyle& style);
    //! Vertical error bars: \a spans holds the half extents in data units, in keys and values.
    void errorBars(std::shared_ptr<const std::vector<QPointF>> centres,
                   std::shared_ptr<const std::vector<QPointF>> spans, const QPen& pen);
    //! Error bars whose two sides differ: \a ends holds the minus and plus end points of each bar,
    //! in plot coordinates, along the keys when \a alongKeys is set. The whisker and the gap around
    //! the centre are pixels, applied by the replay.
    void errorBars(std::shared_ptr<const std::vector<QPointF>> centres,
                   std::shared_ptr<const std::vector<QPointF>> ends, bool alongKeys,
                   double whiskerWidth, double symbolGap, const QPen& pen,
                   bool inPixels = false);
    //! Text anchored at \a at, measured and placed relative to that anchor.
    void text(QCP::Position at, const QString& text, const QCPTextStyle& style);
    //! The same, for a recorder that already measured \a glyphSize and will ask for it again.
    void text(QCP::Position at, const QString& text, const QCPTextStyle& style,
              const QSize& glyphSize);
    /*!
      \a text laid out inside the box between \a a and \a b, its words wrapped at the box's width and
      \c style.padding inside the box. An empty string draws the box alone; a box smaller than the
      padding keeps no room for the text, never a negative one.
    */
    void text(QCP::Position a, QCP::Position b, const QString& text, const QCPTextStyle& style);
    /*!
      Marks the recording as holding a position only available in pixels: the recorder fell back on
      the position's current pixel (see \ref QCPItemPosition::asPosition), so that command is a
      snapshot of this frame and nothing in the recording moves it. The recording is then remade on
      every frame, which is the only way such a position can follow what it is anchored to.
    */
    void recordEveryFrame();

    //! A painter path whose origin is \a origin; the path itself is in pixels from there.
    void path(QCP::Position origin, const QPainterPath& path, const QPen& pen, const QBrush& brush);
    //! A raster image stretched between two corners: \a a is where its top-left texel lands, \a b
    //! where its bottom-right one does. \a source picks the texels to show (the whole image by
    //! default) and \a smooth the linear sampler. Two data corners make it a GPU quad.
    void image(QCP::Position a, QCP::Position b, const QImage& image, const QRectF& source = { },
               bool smooth = false);
    //! The escape hatch: arbitrary painter code, in pixels, with the frame's transform to map with.
    void painter(std::function<void(QCPPainter&, const QCPTransform&)> callback);

    //! The commands recorded so far, in draw order, with their data box.
    [[nodiscard]] const QCPDrawList& drawList() const;

    //! The same list, moved out: a recorder that keeps it pays no copy for a whole bar chart.
    [[nodiscard]] QCPDrawList takeDrawList();

    //! What a replay needs; build it once per frame.
    [[nodiscard]] QCPDrawFrame frame() const;

private:
    //! \a clip overrides the area's own rect as the recording's clip: a plot without axes records
    //! what it draws against the rect its layer clips it with instead. \a area supplies the frame's
    //! ratio mapping (a cartesian area maps axis ratios, a polar one is asked by its system).
    QCPDrawContext(const QCPAxis* keyAxis, const QCPAxis* valueAxis, const QCPArea* area,
                   const QCPTheme* theme, bool exporting = false, const QRectF& clip = { },
                   const QCPCoordinateSystem* system = nullptr, double devicePixelRatio = 1.0);
    friend class TestCoords; //!< records a position without going through an item
    friend class TestDrawContext;
    friend class TestRepaint; //!< the GPU replay tests record through the same door
    friend class Benchmark; //!< records through the same door to time the replay
    friend class QCPDrawnCore; //!< the adapter records an object's draw() into its cache
    friend class QCPGraph; //!< spares zooms, as does the next one
    friend class QCPFillBetween;
    friend class QCPStackedAreas;
    friend class QCPContourOverlay;

    const QCPAxis* mKeyAxis = nullptr;
    const QCPAxis* mValueAxis = nullptr;
    //! The frame the object draws in, when it has a system: the axes then only serve the items.
    const QCPCoordinateSystem* mSystem = nullptr;
    std::unique_ptr<QCPDrawList> mList;
    QCPTransform mTransform;
    QCPRatioTransform mRatio;
    QRectF mClip;
    QRectF mViewport;
    const QCPTheme* mTheme = nullptr;
    bool mExporting = false;
    double mDevicePixelRatio = 1.0;
    //! From here on the windows are little more than the view when the scale changed since the
    //! recording before: the next frame of a zoom makes the recording again. For a drawing whose cost
    //! follows the window, and that nothing far beside the view reaches into.
    void spareZooms() { mSparesZooms = true; }
    //! For a recording made of what an earlier one placed: it is good where that one was, no further.
    void keepWindows(const QCPKeyWindow& keys, const QCPKeyWindow& values);
    [[nodiscard]] double reach(bool zooms) const;
    //! How far keyWindow() goes beside the view, in view widths.
    [[nodiscard]] double keyReach() const { return reach(mKeysZoom); }
    bool mSparesZooms = false;
    bool mKeysZoom = false;
    bool mValuesZoom = false;
};
