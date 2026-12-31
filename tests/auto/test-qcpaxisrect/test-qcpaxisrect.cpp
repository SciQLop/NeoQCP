#include "test-qcpaxisrect.h"
#include "internals.h"
#include <memory>

#include "misuse.h"
#include "../misuse-recorder.h"
#include "../retire-helper.h"

#include "plottables/plottable-draw-utils.h"

#include <QTemporaryDir>
#include "../expect-debug.h"
#include "../keep-images.h"
#include "../reference-image.h"
#include "axis/labelrenderer.h"
#include "painting/plottable-rhi-layer.h"
#if NEOQCP_WITH_LATEX
#include "axis/latexlabelrenderer.h"
#endif
// The build must say whether it has LaTeX: both build configurations define the macro as 0 or 1.
// An undefined one is a build that forgot to pass it, not a build without LaTeX.
#ifndef NEOQCP_WITH_LATEX
#error "NEOQCP_WITH_LATEX must be defined by the build configuration (0 or 1)"
#endif

#include <QElapsedTimer>

#include <array>
#include <cmath>
#include <limits>
#include <complex>
#include <numbers>
#include <random>
#include <ranges>
#include <vector>

using qcp::detail::Internals;

// "Any range of numbers goes in": one concept for the keys, the values and the data columns.
static_assert(QCPNumberRange<std::vector<double>>);
static_assert(QCPNumberRange<QVector<int>>);
static_assert(QCPNumberRange<std::array<float, 3>>);
static_assert(QCPNumberRange<decltype(std::views::iota(0, 3))>);
static_assert(!QCPNumberRange<QStringList>);

namespace
{
int gMisuses = 0;
void countMisuse(const char*, const char*) { ++gMisuses; }
QByteArray gLastMisuse;
void recordMisuse(const char*, const char* what)
{
    ++gMisuses;
    gLastMisuse = what;
}

// Plain drawText, counting how often the axis asks it to lay the label out.
struct CountingLabelRenderer final : QCPLabelRenderer
{
    mutable int measures = 0;
    mutable int draws = 0;
    QSize measure(const QFont& font, const QString& text) const override
    {
        ++measures;
        return QCPLabelRenderer::measureWith(nullptr, font, text);
    }
    void draw(QCPPainter* painter, const QRect& rect, const QFont& font, const QColor& color,
              const QString& text, int flags) const override
    {
        ++draws;
        QCPLabelRenderer::drawWith(nullptr, painter, rect, font, color, text, flags);
    }
};

QPointF rectCentre(const QCustomPlot* plot)
{
    return QRectF(plot->axisRect()->rect()).center();
}

//! The text box an item measures: its corners are the topLeft and bottomRight anchors, in pixels.
QSize textBoxSize(const QCPItemText& item)
{
    const QPointF size = item.bottomRight->pixelPosition() - item.topLeft->pixelPosition();
    return QSize(qRound(size.x()), qRound(size.y()));
}

// A drag as the user makes it: press, two moves, release.
void dragOn(QCustomPlot* plot, const QPoint& from, const QPoint& to)
{
    auto send = [plot](QEvent::Type type, const QPoint& pos, Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, plot->mapToGlobal(pos), Qt::LeftButton, buttons,
                          Qt::NoModifier);
        QCoreApplication::sendEvent(plot, &event);
    };
    send(QEvent::MouseButtonPress, from, Qt::LeftButton);
    send(QEvent::MouseMove, (from + to) / 2, Qt::LeftButton);
    send(QEvent::MouseMove, to, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, to, Qt::NoButton);
}

void wheelOn(QCustomPlot* plot, const QPointF& pos, int steps = 1)
{
    QWheelEvent event(pos, plot->mapToGlobal(pos), QPoint(), QPoint(0, 120 * steps), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(plot, &event);
}

bool sameRange(const QCPRange& a, const QCPRange& b)
{
    return qAbs(a.lower - b.lower) < 1e-9 * qMax(1.0, qAbs(a.lower))
        && qAbs(a.upper - b.upper) < 1e-9 * qMax(1.0, qAbs(a.upper));
}

// The range a drag from one pixel to another leaves, on a linear axis.
QCPRange draggedByPixels(const QCPAxis* axis, double fromPixel, double toPixel)
{
    const QCPRange start = axis->range();
    const double diff = axis->pixelToCoord(fromPixel) - axis->pixelToCoord(toPixel);
    return QCPRange(start.lower + diff, start.upper + diff);
}

// The range one zoom step around a pixel leaves, on a linear axis.
QCPRange zoomedBy(const QCPAxis* axis, double factor, double pixel)
{
    const QCPRange start = axis->range();
    const double center = axis->pixelToCoord(pixel);
    return QCPRange((start.lower - center) * factor + center,
                    (start.upper - center) * factor + center);
}

// The colour-map grid: three x values, four y values, z[i * 4 + j] = 10 * i + j (x-major), so
// every value is distinct and the last flat value is the corner (2, 3).
std::vector<double> gridValues()
{
    std::vector<double> z;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            z.push_back(10.0 * i + j);
    return z;
}

// examples/user-code/spectrogram: Hann windows of nfft samples, overlap samples shared, a
// one-sided power spectral density per window. Copied so the picture test draws the target itself.
struct Spectrogram
{
    std::vector<double> time, frequency, power;
};

Spectrogram spectrogram(const std::vector<double>& signal, int nfft, double rate, int overlap)
{
    std::vector<double> window(nfft);
    double energy = 0;
    for (int n = 0; n < nfft; ++n)
    {
        window[n] = 0.5 - 0.5 * std::cos(2 * std::numbers::pi * n / (nfft - 1));
        energy += window[n] * window[n];
    }
    Spectrogram s;
    for (int k = 1; k <= nfft / 2; ++k)
        s.frequency.push_back(k * rate / nfft);
    for (std::size_t start = 0; start + nfft <= signal.size(); start += nfft - overlap)
    {
        s.time.push_back((start + nfft / 2.0) / rate);
        for (int k = 1; k <= nfft / 2; ++k)
        {
            std::complex<double> sum = 0;
            for (int n = 0; n < nfft; ++n)
                sum += window[n] * signal[start + n]
                    * std::polar(1.0, -2 * std::numbers::pi * k * n / nfft);
            s.power.push_back((k < nfft / 2 ? 2 : 1) * std::norm(sum) / (rate * energy));
        }
    }
    return s;
}

// The signal of examples/user-code/spectrogram: noise, a 100 Hz tone and a 400 Hz chirp between
// 10 s and 12 s.
std::vector<double> targetSignal(std::vector<double>& t)
{
    std::mt19937 rng(19680801);
    std::uniform_real_distribution<double> noise(0.0, 0.01);
    const double dt = 0.0005;
    std::vector<double> x;
    for (int i = 0; i < 41000; ++i)
    {
        t.push_back(i * dt);
        const bool chirp = t.back() > 10 && t.back() < 12;
        x.push_back(std::sin(2 * std::numbers::pi * 100 * t.back())
                    + (chirp ? 2 * std::sin(2 * std::numbers::pi * 400 * t.back()) : 0) + noise(rng));
    }
    return x;
}

// The spectrum panel of examples/user-code/spectrogram: noise, a 100 Hz tone and a 400 Hz chirp
// over one rect, log frequency, log power colour.
void drawSpectrogram(QCustomPlot& plot)
{
    std::vector<double> t;
    const std::vector<double> x = targetSignal(t);
    const Spectrogram s = spectrogram(x, 1024, 1 / 0.0005, 128);

    QCPAxisRect* spectrum = plot.axisRect();
    spectrum->colorMap(s.time, s.frequency, s.power,
                       { .gradient = QCPColorGradient::gpViridis, .dataScale = QCPScale::log() });
    spectrum->yAxis()->setScale(QCPScale::log());
    spectrum->yAxis()->setLabel("Frequency (Hz)");
    spectrum->colorScale()->setLabel("power (1/Hz)");

    // The rest of the target's main(), on its own rect: fit the axes, then the first 20 s.
    plot.rescaleAxes();
    spectrum->xAxis()->setRange(0, 20);
}

// A colour map draws from the plottable pipeline: let the result land before the picture.
bool waitUntilIdle(QCustomPlot& plot)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 10000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        bool busy = false;
        for (int i = 0; i < plot.plottableCount(); ++i)
            // The busy fade clears after its hide delay, later than busy(): a picture taken in
            // between draws the faded plottable.
            busy = busy || plot.plottable(i)->busy() || plot.plottable(i)->visuallyBusy();
        if (!busy)
            return true;
    }
    return false;
}
// Every axis of every rect draws with the reference font, so a picture of the grid does not depend
// on the fonts the machine has.
void useReferenceFont(QCustomPlot& plot)
{
    QFont font = qcp::test::referenceFont();
    font.setPixelSize(10);
    plot.setFont(font);
    for (const QCPHandle<QCPAxisRect>& rect : plot.axisRects())
        for (QCPAxis* axis : rect->axes())
        {
            axis->setTickLabelFont(font);
            axis->setLabelFont(font);
        }
}

} // namespace

void TestQCPAxisRect::init()
{
  mPlot = new QCustomPlot(0);
  mPlot->show();
  //QTest::qWait(150);
}


void TestQCPAxisRect::cleanup()
{
  delete mPlot;
}

namespace
{
QImage exported(QCustomPlot& plot)
{
    return plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
}

// The ink box of the dark pixels in rows [top, bottom) of image, over the data rect's columns only
// (the left axis' top tick label pokes above the data rect, beside it); empty when there are none.
QRect inkBox(const QImage& image, const QCPAxisRect* rect, int top, int bottom)
{
    QRect box;
    for (int y = std::max(0, top); y < std::min(image.height(), bottom); ++y)
        for (int x = rect->rect().left() + 1; x < rect->rect().right(); ++x)
            if (qGray(image.pixel(x, y)) < 128)
                box |= QRect(x, y, 1, 1);
    return box;
}

// The box the title adds to the top margin: its text as the label renderer measures it - the
// renderer the layout measures with, since the painted metrics beside it round the box one pixel
// shorter - plus the text element's default margins, 2 px above and below.
int titleTextHeight(QCPAxisRect* rect)
{
    QFont font = rect->axis(QCPAxis::atTop)->labelFont();
    font.setPointSizeF(font.pointSizeF() * 1.2);
    return QCPLabelRenderer::measureWith(QCPLabelRenderer::defaultRenderer().get(), font, rect->title())
               .height()
        + 4;
}
} // namespace

void TestQCPAxisRect::aTitleTakesTheTopMargin()
{
    QCustomPlot plot;
    plot.resize(400, 300); // the size exported() draws at: the layout read back is that one
    QCPAxisRect* rect = plot.axisRect().get();
    const QImage before = exported(plot);
    const int topBefore = rect->rect().top();
    // Up to 2 px above the data rect: the left axis' top tick is antialiased into the row above it.
    const QRect stray = inkBox(before, rect, rect->outerRect().top(), topBefore - 2);
    QVERIFY2(stray.isEmpty(), qPrintable(QStringLiteral("ink %1,%2 %3x%4 above a data rect at %5,%6 in %7,%8")
                                             .arg(stray.x()).arg(stray.y()).arg(stray.width())
                                             .arg(stray.height()).arg(rect->rect().left())
                                             .arg(rect->rect().top()).arg(rect->outerRect().left())
                                             .arg(rect->outerRect().top())));

    QSignalSpy changed(rect, &QCPAxisRect::titleChanged);
    rect->setTitle(QStringLiteral("interpolation=True"));
    rect->setTitle(QStringLiteral("interpolation=True"));
    QCOMPARE(rect->title(), QStringLiteral("interpolation=True"));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().first().toString(), QStringLiteral("interpolation=True"));

    const QImage titled = exported(plot);
    QVERIFY2(rect->rect().top() - rect->outerRect().top() >= titleTextHeight(rect),
             "the top margin holds the whole title");
    const QRect ink = inkBox(titled, rect, rect->outerRect().top(), rect->rect().top() - 2);
    QVERIFY2(!ink.isEmpty(), "the title is drawn in the top margin");
    QVERIFY2(std::abs(ink.center().x() - rect->rect().center().x()) <= 2,
             "the title is centred over the data rect");

    rect->setTitle({});
    exported(plot);
    QCOMPARE(rect->rect().top(), topBefore);
    QCOMPARE(changed.count(), 2);
}

void TestQCPAxisRect::aTitleSitsAboveTheTopAxis()
{
    // With visible top tick labels the minimum margin no longer hides a small title: the title
    // adds exactly its own box above the axis.
    QCustomPlot plot;
    plot.resize(400, 300); // the size exported() draws at: the layout read back is that one
    QCPAxisRect* rect = plot.axisRect().get();
    rect->setFrame();
    rect->axis(QCPAxis::atTop)->setTickLabels(true);
    exported(plot);
    const int axisOnly = rect->rect().top() - rect->outerRect().top();
    QVERIFY2(axisOnly > 15, "the top axis' labels exceed the minimum margin");

    rect->setTitle(QStringLiteral("Title"));
    const QImage titled = exported(plot);
    const int withTitle = rect->rect().top() - rect->outerRect().top();
    QCOMPARE(withTitle - axisOnly, titleTextHeight(rect));
    const QRect titleInk
        = inkBox(titled, rect, rect->outerRect().top(), rect->outerRect().top() + withTitle - axisOnly);
    QVERIFY2(!titleInk.isEmpty(), "the title sits in the band above the axis");
}

void TestQCPAxisRect::aHiddenRectHidesItsTitleAndColourScale()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* rect = plot.axisRect().get();
    rect->setTitle(QStringLiteral("Hidden with its rect"));
    std::vector<double> z(4, 1.0);
    z[3] = 2.0;
    rect->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 }, z);
    QImage shown = exported(plot);
    const QRect band(rect->outerRect().left(), rect->outerRect().top(), rect->outerRect().width(),
                     rect->rect().top() - 2 - rect->outerRect().top());
    const QRect bar(rect->rect().right() + 2, rect->rect().top(),
                    rect->outerRect().right() - rect->rect().right() - 2, rect->rect().height());
    auto inked = [](const QImage& image, const QRect& area)
    {
        for (int y = area.top(); y <= area.bottom(); ++y)
            for (int x = area.left(); x <= area.right(); ++x)
                if (image.valid(x, y) && qGray(image.pixel(x, y)) < 200)
                    return true;
        return false;
    };
    QVERIFY2(inked(shown, band), "the title is drawn while the rect is visible");
    QVERIFY2(inked(shown, bar), "the colour scale is drawn while the rect is visible");

    rect->setVisible(false);
    const QImage hidden = exported(plot);
    QVERIFY2(!inked(hidden, band), "a hidden rect's title is hidden too");
    QVERIFY2(!inked(hidden, bar), "a hidden rect's colour scale is hidden too");
}

void TestQCPAxisRect::aTitleSitsAboveATopColourScale()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* rect = plot.axisRect().get();
    auto map = rect->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                              std::vector<double> { 0, 1, 2, 3 });
    rect->colorScale().setType(QCPAxis::atTop);
    exported(plot);
    const int scaleOnly = rect->rect().top() - rect->outerRect().top();
    QCPColorScale* scale = map->colorScale().get();
    QVERIFY(scale);

    rect->setTitle(QStringLiteral("Above the bar"));
    const QImage titled = exported(plot);
    const int withTitle = rect->rect().top() - rect->outerRect().top();
    QVERIFY(withTitle - scaleOnly >= titleTextHeight(rect));
    QVERIFY2(scale->outerRect().top() >= rect->outerRect().top() + withTitle - scaleOnly,
             "the bar sits below the title");
    QVERIFY2(!inkBox(titled, rect, rect->outerRect().top(), scale->outerRect().top()).isEmpty(),
             "the title is drawn above the bar");
}

void TestQCPAxisRect::aColourBarSpansTheDataArea()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* rect = plot.axisRect().get();
    auto map = rect->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                              std::vector<double> { 0, 1, 2, 3 });
    QCPColorScale* scale = map->colorScale().get();
    QVERIFY(scale);

    exported(plot);
    const QRect bar = scale->axis()->axisRect()->rect();
    QCOMPARE(bar.top(), rect->rect().top());
    QCOMPARE(bar.bottom(), rect->rect().bottom());

    rect->colorScale().setType(QCPAxis::atTop);
    exported(plot);
    const QRect topBar = scale->axis()->axisRect()->rect();
    QCOMPARE(topBar.left(), rect->rect().left());
    QCOMPARE(topBar.right(), rect->rect().right());
}

void TestQCPAxisRect::aColourBarKeepsItsGap()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* rect = plot.axisRect().get();
    auto map = rect->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                              std::vector<double> { 0, 1, 2, 3 });
    QCPColorScale* scale = map->colorScale().get();
    QVERIFY(scale);
    QCOMPARE(rect->colorScaleGap().px, 8.0);

    exported(plot);
    const int width = rect->rect().width();
    QVERIFY(std::abs(scale->outerRect().left() - rect->rect().right() - 1 - 8) <= 1);

    rect->setColorScaleGap(QCP::PixelLength { 0.0 });
    exported(plot);
    QVERIFY(std::abs(scale->outerRect().left() - rect->rect().right() - 1) <= 1);
    QCOMPARE(rect->rect().width() - width, 8);
}

void TestQCPAxisRect::aNegativeGapIsReported()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    const auto previous = qcp::setMisuseHandler(countMisuse);
    const int before = gMisuses;
    rect->setColorScaleGap(QCP::PixelLength { -1.0 });
    qcp::setMisuseHandler(previous);
    QCOMPARE(gMisuses, before + 1);
    QCOMPARE(rect->colorScaleGap().px, 8.0);
}

void TestQCPAxisRect::aFreeColourBarIgnoresTheRectGap()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* rect = plot.axisRect().get();
    auto* free = new QCPColorScale(&plot);
    free->setType(QCPAxis::atRight);
    QVERIFY(plot.plotLayout()->addElement(0, 1,std::unique_ptr<QCPLayoutElement>(free)));
    exported(plot);
    const QRect before = free->outerRect();

    rect->setColorScaleGap(QCP::PixelLength { 24.0 });
    exported(plot);
    QCOMPARE(free->outerRect(), before);
}

void TestQCPAxisRect::aNonFiniteGapIsReported()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const auto previous = qcp::setMisuseHandler(countMisuse);
    const int before = gMisuses;
    rect->setColorScaleGap(QCP::PixelLength { std::numeric_limits<double>::infinity() });
    rect->setColorScaleGap(QCP::PixelLength { std::nan("") });
    qcp::setMisuseHandler(previous);

    QCOMPARE(gMisuses, before + 2);
    QCOMPARE(rect->colorScaleGap().px, 8.0);
}

void TestQCPAxisRect::aTitleTakesTheTopAxisLabelColour()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* rect = plot.axisRect().get();
    rect->setTitle(QStringLiteral("Red"));
    rect->axis(QCPAxis::atTop)->setLabelColor(Qt::red);
    const QImage titled = exported(plot);
    const QRect ink = inkBox(titled, rect, rect->outerRect().top(), rect->rect().top() - 2);
    QVERIFY(!ink.isEmpty());
    bool red = false;
    for (int y = ink.top(); y <= ink.bottom() && !red; ++y)
        for (int x = ink.left(); x <= ink.right() && !red; ++x)
        {
            const QColor c = titled.pixelColor(x, y);
            red = c.red() > 150 && c.green() < 80 && c.blue() < 80;
        }
    QVERIFY2(red, "the title is drawn in the top axis' label colour");
}

void TestQCPAxisRect::axesChainTheirSetters()
{
  QCPAxisRect *ar = mPlot->axisRect();
  ar->xAxis().setLabel(QStringLiteral("x")).setRange(-1, 1).setTicks(false);
  QCOMPARE(ar->xAxis()->label(), QStringLiteral("x"));
  QCOMPARE(ar->xAxis()->range().lower, -1.0);
  QVERIFY(!ar->xAxis()->ticks());

  ar->yAxis().setRange(QCPRange(2, 8));
  QCOMPARE(ar->yAxis()->range(), QCPRange(2, 8));

  ar->axis(QCPAxis::atTop)
      .setVisible(true)
      .setTicks(false)
      .setSubTicks(false)
      .setTickLabels(false);
  QVERIFY(ar->axis(QCPAxis::atTop)->visible());
  QVERIFY(!ar->axis(QCPAxis::atTop)->ticks());
  QVERIFY(!ar->axis(QCPAxis::atTop)->subTicks());
  QVERIFY(!ar->axis(QCPAxis::atTop)->tickLabels());

  ar->xAxis().setTickLabelRotation(QCP::Degrees { 45 });
  QCOMPARE(ar->xAxis()->tickLabelRotation().degrees, 45.0);

  ar->xAxis().setUpperEnding(QCPLineEnding::esSpikeArrow);
  QCOMPARE(ar->xAxis()->upperEnding().style(), QCPLineEnding::esSpikeArrow);

  auto top = ar->axis(QCPAxis::atTop);
  top.linkTo(ar->xAxis());
  QCOMPARE(top->range(), ar->xAxis()->range());

  auto framed = mPlot->add<QCPAxisRect>(1, 0);
  framed.setFrame({ .ticks = false, .grid = false }).setRangeDrag(Qt::Horizontal);
  QCOMPARE(framed->rangeDrag(), Qt::Horizontal);
  QVERIFY2(!framed->axis(QCPAxis::atTop)->ticks(),
           "the frame options reached the rect through the chain");
}

void TestQCPAxisRect::aTitleKeepsTheStyleItWasGiven()
{
    const auto redIn = [](const QImage& image, const QCPAxisRect* rect, int top, int bottom) {
        for (int y = std::max(0, top); y < std::min(image.height(), bottom); ++y)
            for (int x = rect->rect().left() + 1; x < rect->rect().right(); ++x)
            {
                const QColor c = image.pixelColor(x, y);
                if (c.red() > 150 && c.green() < 80 && c.blue() < 80)
                    return true;
            }
        return false;
    };

    QCustomPlot styled;
    styled.resize(400, 300);
    QCPAxisRect* rect = styled.axisRect().get();
    rect->setTitle(QStringLiteral("Regenerative Energies"),
                   QCPTextStyle { .font = QFont(QStringLiteral("sans"), 20, QFont::Bold),
                                  .color = QColor(Qt::red) });
    const QImage titled = exported(styled);
    const QRect styledInk = inkBox(titled, rect, rect->outerRect().top(), rect->rect().top() - 2);
    QVERIFY2(redIn(titled, rect, rect->outerRect().top(), rect->rect().top() - 2),
             "the title draws in the colour it was given");
    const int styledBand = rect->rect().top() - rect->outerRect().top();

    QCustomPlot plain;
    plain.resize(400, 300);
    QCPAxisRect* plainRect = plain.axisRect().get();
    plainRect->setTitle(QStringLiteral("Regenerative Energies"));
    const QImage plainImage = exported(plain);
    const QRect plainInk
        = inkBox(plainImage, plainRect, plainRect->outerRect().top(), plainRect->rect().top() - 2);
    QVERIFY2(styledInk.height() > plainInk.height(), "the title draws at the font it was given");

    styled.setTheme(QCPTheme::dark(&styled));
    const QImage rethemed = exported(styled);
    QVERIFY2(redIn(rethemed, rect, rect->outerRect().top(), rect->rect().top() - 2),
             "the title keeps the colour it was given across a theme change");
    QCOMPARE(rect->rect().top() - rect->outerRect().top(), styledBand);
}

void TestQCPAxisRect::aCentredTextIsHitWhereItIsDrawn()
{
    // A text element's hit box is the drawn text, wherever its flags put it in the element's rect.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.plotLayout()->insertRow(0);
    auto* text = new QCPTextElement(&plot, QStringLiteral("centred"));
    QVERIFY(plot.plotLayout()->addElement(0, 0,std::unique_ptr<QCPLayoutElement>(text)));
    exported(plot);
    plot.replot();
    const QRect area = text->rect();
    QVERIFY(area.width() > 200);
    QVERIFY2(text->selectTest(QPointF(area.center()), false) >= 0, "the text is hit where it is drawn");
    QVERIFY2(text->selectTest(QPointF(area.left() + 3, area.center().y()), false) < 0,
             "the empty left of the element is not the text");
}

void TestQCPAxisRect::titlesInARowAlign()
{
    QCustomPlot plot;
    plot.resize(400, 300); // the size exported() draws at: the layout read back is that one
    plot.setAxisRectGrid(1, 2);
    plot.axisRect(0, 1)->setTitle(QStringLiteral("right only"));
    exported(plot);
    QVERIFY(plot.axisRect(0, 1)->rect().top() > plot.axisRect(0, 1)->outerRect().top() + 15);
    QCOMPARE(plot.axisRect(0, 0)->rect().top(), plot.axisRect(0, 1)->rect().top());
}

namespace
{
// The ratio rect of \a parent's inner rect, (0, 0) top left, as addInset places an inset's data rect.
QRect ratioOf(const QCPAxisRect* parent, const QRectF& ratio)
{
    const QRect r = parent->rect();
    return QRect(int(r.x() + r.width() * ratio.x()), int(r.y() + r.height() * ratio.y()),
                 int(r.width() * ratio.width()), int(r.height() * ratio.height()));
}

bool near(const QRect& a, const QRect& b, int tolerance = 1)
{
    return std::abs(a.left() - b.left()) <= tolerance && std::abs(a.top() - b.top()) <= tolerance
        && std::abs(a.right() - b.right()) <= tolerance
        && std::abs(a.bottom() - b.bottom()) <= tolerance;
}

QString describe(const QRect& r)
{
    return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}

// A shown plot whose frames go through QRhi, or false: a GPU pixel test needs the real backend.
bool showOnTheGpu(QCustomPlot& plot)
{
    plot.show();
    if (!QTest::qWaitForWindowExposed(&plot))
        return false;
    QCoreApplication::processEvents();
    return plot.rhi() != nullptr;
}

// The pixels of \a rect of \a image that \a match accepts.
template <typename Match>
int countColour(const QImage& image, const QRect& rect, Match match)
{
    int count = 0;
    for (int y = rect.top(); y <= rect.bottom(); ++y)
        for (int x = rect.left(); x <= rect.right(); ++x)
            if (match(image.pixelColor(x, y)))
                ++count;
    return count;
}

// \a rect in plot pixels, in the pixels of a frame drawn at \a scale.
QRect scaledRect(const QRect& rect, double scale)
{
    return QRect(qRound(rect.left() * scale), qRound(rect.top() * scale),
                 qRound(rect.width() * scale), qRound(rect.height() * scale));
}

bool isRed(const QColor& c)
{
    return c.red() > 170 && c.green() < 90 && c.blue() < 90;
}

bool isBlue(const QColor& c)
{
    return c.blue() > 150 && c.red() < 120 && c.green() < 120;
}

bool isMagenta(const QColor& c)
{
    return c.red() > 150 && c.blue() > 150 && c.green() < 120;
}

// The layers an inset made, in plot order.
QStringList insetLayerNames(QCustomPlot& plot)
{
    QStringList names;
    for (int i = 0; i < plot.layerCount(); ++i)
    {
        const QString name = plot.layer(i)->name();
        if (name.startsWith(QLatin1String("inset ")))
            names.append(name);
    }
    return names;
}

} // namespace

void TestQCPAxisRect::anInsetSitsInTheParentsAxisRatio()
{
    // On the default rect, whose inset layout keeps 12 px from the frame for the legend: the inset's
    // data rect is placed in the parent's data rect itself, not in that smaller one.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* parent = plot.axisRect().get();
    const QRectF ratio(0.5, 0.03, 0.47, 0.47);
    auto inset = parent->addInset(QCP::AxisRatio { ratio.x(), ratio.y() },
                                  QCP::AxisRatio { ratio.right(), ratio.bottom() });
    QVERIFY(inset);
    QCOMPARE(inset->axes().size(), 4);
    plot.replot();
    QVERIFY2(near(inset->rect(), ratioOf(parent, ratio)),
             qPrintable(describe(inset->rect()) + " for " + describe(ratioOf(parent, ratio))));
    QVERIFY2(inset->outerRect().contains(inset->rect()), "its tick labels sit outside its data rect");
}

void TestQCPAxisRect::anInsetFollowsItsParent()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.setAxisRectGrid(1, 2);
    QCPAxisRect* parent = plot.axisRect(0, 0).get();
    const QRectF ratio(0.1, 0.1, 0.5, 0.5);
    auto inset = parent->addInset(QCP::AxisRatio { ratio.x(), ratio.y() },
                                  QCP::AxisRatio { ratio.right(), ratio.bottom() });
    plot.replot();
    plot.resize(600, 500);
    plot.replot();
    QVERIFY2(near(inset->rect(), ratioOf(parent, ratio)),
             qPrintable(describe(inset->rect()) + " for " + describe(ratioOf(parent, ratio))));
    const auto rects = plot.axisRects();
    QCOMPARE(rects.size(), 3);
    QCOMPARE(rects.last().get(), inset.get());
    QCOMPARE(plot.axisRect(0, 0).get(), parent);
    QCOMPARE(plot.axisRect(0).get(), parent);
}

void TestQCPAxisRect::anInsetDiesWithItsParent()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.setAxisRectGrid(2, 1);
    auto inset = plot.axisRect(1, 0)->addInset(QCP::AxisRatio{0.2, 0.2}, QCP::AxisRatio{0.7, 0.7});
    auto graph = inset->line(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    QVERIFY(graph);
    plot.setAxisRectGrid(1, 1);
    runDeferredDeletes(); // the graph leaves at once, and is freed after the operation
    QVERIFY2(!inset, "the inset goes with its parent");
    QVERIFY2(!graph, "and so does its plottable");
    QCOMPARE(plot.axisRectCount(), 1);
    QVERIFY(!plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
}

void TestQCPAxisRect::anInsetTakesTheMouseFirst()
{
    mPlot->resize(400, 300);
    mPlot->setInteractions(QCP::iRangeDrag);
    QCPAxisRect* parent = mPlot->axisRect().get();
    auto inset = parent->addInset(QCP::AxisRatio{0.4, 0.1}, QCP::AxisRatio{0.9, 0.6});
    mPlot->replot();
    const QCPRange parentX = parent->xAxis()->range();
    const QCPRange insetX = inset->xAxis()->range();
    const QPoint start = inset->rect().center();
    QTest::mousePress(mPlot, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(mPlot, start + QPoint(30, 0));
    QTest::mouseRelease(mPlot, Qt::LeftButton, Qt::NoModifier, start + QPoint(30, 0));
    QVERIFY2(inset->xAxis()->range() != insetX, "the drag moved the inset");
    QCOMPARE(parent->xAxis()->range(), parentX);
}

void TestQCPAxisRect::anInsetDrawsAboveItsParent()
{
    // A parent line added after the inset must not ink over the inset's data rect.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* parent = plot.axisRect().get();
    auto inset = parent->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    parent->xAxis()->setRange(0, 1);
    parent->yAxis()->setRange(0, 1);
    parent->line(std::vector<double> { 0, 1 }, std::vector<double> { 0.5, 0.5 },
                 { .pen = QPen(Qt::red, 9) });
    const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    const QRect inside = inset->rect().adjusted(3, 3, -3, -3);
    int red = 0;
    for (int y = inside.top(); y <= inside.bottom(); ++y)
        for (int x = inside.left(); x <= inside.right(); ++x)
        {
            const QColor c = image.pixelColor(x, y);
            if (c.red() > 150 && c.green() < 80 && c.blue() < 80)
                ++red;
        }
    QCOMPARE(red, 0);
    const QColor outside = image.pixelColor(parent->rect().left() + 5, parent->rect().center().y());
    QVERIFY2(outside.red() > 150 && outside.green() < 80, "the parent line is drawn outside the inset");
}

void TestQCPAxisRect::anInsetExportsLikeTheScreen()
{
    // Review Focus 5: a never-shown plot lays out a grid, titles and an inset as a shown one does.
    auto build = [](QCustomPlot& plot)
    {
        plot.resize(400, 300);
        plot.setAxisRectGrid(2, 1);
        plot.axisRect(0, 0)->setTitle(QStringLiteral("top"));
        plot.axisRect(1, 0)->setTitle(QStringLiteral("bottom"));
        return plot.axisRect(1, 0)->addInset(QCP::AxisRatio{0.5, 0.1}, QCP::AxisRatio{0.9, 0.6});
    };
    QCustomPlot shownPlot;
    auto shownInset = build(shownPlot);
    shownPlot.show();
    shownPlot.replot();
    QCustomPlot hiddenPlot;
    auto hiddenInset = build(hiddenPlot);
    QVERIFY(!hiddenPlot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(hiddenInset->rect(), shownInset->rect());
    QCOMPARE(hiddenPlot.axisRect(1, 0)->rect(), shownPlot.axisRect(1, 0)->rect());

    QCustomPlot pdfPlot;
    auto pdfInset = build(pdfPlot);
    QTemporaryDir dir;
    QVERIFY(pdfPlot.savePdf(dir.filePath(QStringLiteral("grid.pdf")), QCPExportOptions { .size = QSize(400, 300) }));
    QCOMPARE(pdfInset->rect(), shownInset->rect());
    QCOMPARE(pdfPlot.axisRect(1, 0)->rect(), shownPlot.axisRect(1, 0)->rect());
}

void TestQCPAxisRect::gridTitlesPicture()
{
    // A 2 x 2 grid, a title over each cell and a line in it.
    QCustomPlot plot;
    plot.resize(400, 300);
    QFont font = qcp::test::referenceFont();
    font.setPixelSize(10);
    plot.setFont(font);
    plot.setAxisRectGrid(2, 2);
    plot.legend->setVisible(false);
    const char* titles[2][2] = { { "top left", "top right" },
                                 { "bottom left", "bottom right" } };
    const std::vector<std::vector<double>> values { { 0.2, 0.9, 0.4, 0.8, 0.1 },
                                                     { 0.1, 0.4, 0.9, 0.5, 0.2 },
                                                     { 0.8, 0.2, 0.6, 0.1, 0.7 },
                                                     { 0.5, 0.1, 0.8, 0.3, 0.9 } };
    for (int row = 0; row < 2; ++row)
        for (int column = 0; column < 2; ++column)
        {
            auto rect = plot.axisRect(row, column);
            for (auto axis : rect->axes())
            {
                axis->setTickLabelFont(font);
                axis->setLabelFont(font);
            }
            rect->setTitle(QLatin1String(titles[row][column]));
            rect->xAxis()->setRange(0, 2);
            rect->yAxis()->setRange(0, 1);
            rect->line(std::vector<double> { 0, 0.5, 1, 1.5, 2 }, values[std::size_t(row * 2 + column)],
                       { .pen = QPen(QColor(31, 119, 180), 2), .name = QStringLiteral("signal") });
        }
    plot.replot();
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QString why;
    QVERIFY2(qcp::test::matchesReference(image, QStringLiteral("test-qcpaxisrect"),
                                         QStringLiteral("grid-titles.png"), &why),
             qPrintable(why));
}

void TestQCPAxisRect::insetZoomPicture()
{
    // A line over the whole parent, and the same data zoomed in an inset at the top right.
    QCustomPlot plot;
    plot.resize(400, 300);
    QFont font = qcp::test::referenceFont();
    font.setPixelSize(10);
    plot.setFont(font);
    plot.legend->setVisible(false);
    QCPAxisRect* parent = plot.axisRect().get();
    for (auto axis : parent->axes())
    {
        axis->setTickLabelFont(font);
        axis->setLabelFont(font);
    }
    parent->xAxis()->setLabel(QStringLiteral("time (s)"));
    parent->yAxis()->setLabel(QStringLiteral("signal"));
    std::vector<double> t, v;
    for (int i = 0; i <= 2000; ++i)
    {
        t.push_back(i * 0.01);
        v.push_back(std::sin(t.back() * 2 * std::numbers::pi) + 0.3 * std::sin(t.back() * 9));
    }
    parent->line(t, v, { .pen = QPen(QColor(31, 119, 180), 2), .name = QStringLiteral("signal") });
    parent->xAxis()->setRange(0, 20);
    parent->yAxis()->setRange(-1.6, 1.6);

    auto inset = parent->addInset(QCP::AxisRatio{0.55, 0.06}, QCP::AxisRatio{0.97, 0.48});
    for (auto axis : inset->axes())
    {
        axis->setTickLabelFont(font);
        axis->setLabelFont(font);
    }
    inset->line(t, v, { .pen = QPen(QColor(214, 39, 40), 2), .name = QStringLiteral("zoom") });
    inset->xAxis()->setRange(3, 5);
    inset->yAxis()->setRange(-1.6, 1.6);
    plot.replot();
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QString why;
    QVERIFY2(qcp::test::matchesReference(image, QStringLiteral("test-qcpaxisrect"),
                                         QStringLiteral("inset-zoom-single-rect.png"), &why),
             qPrintable(why));
}

void TestQCPAxisRect::anInsetGridShowsOnTheGpu()
{
    // An inset's grid is painted on its own background layer: the plot's GPU grid layer draws a
    // rect's grid at the "grid" layer, far under the inset's opaque background, where it never shows.
    QCustomPlot plot;
    plot.resize(400, 300);
    if (!showOnTheGpu(plot))
        QSKIP("no QRhi available in this environment");
    QCPAxisRect* parent = plot.axisRect().get();
    parent->xAxis()->setRange(0, 3);
    parent->yAxis()->setRange(0, 3);
    auto inset = parent->addInset(QCP::AxisRatio{0.3, 0.15}, QCP::AxisRatio{0.8999999999999999, 0.75});
    inset->xAxis()->setRange(0, 3);
    inset->yAxis()->setRange(0, 3);
    inset->xAxis()->grid()->setPen(QPen(Qt::blue));
    inset->yAxis()->grid()->setPen(QPen(Qt::blue));
    plot.replot();

    const QImage frame = plot.grabFramebuffer();
    const double scale = frame.width() / double(plot.width());
    const QRect data = inset->rect();
    const int row = qRound((data.top() + data.height() * 0.3) * scale);
    int drawn = 0;
    for (int x = qRound((data.left() + 2) * scale); x < qRound((data.right() - 1) * scale); ++x)
    {
        if (!isBlue(frame.pixelColor(x, row)))
            continue;
        ++drawn;
        double nearest = 1e9;
        for (double tick : inset->xAxis()->tickVector())
            nearest = std::min(nearest, std::abs(x - inset->xAxis()->coordToPixel(tick) * scale));
        QVERIFY2(nearest <= 2.5,
                 qPrintable(QStringLiteral("a grid pixel at %1 is not at a tick (%2)")
                                .arg(x)
                                .arg(nearest)));
    }
    QVERIFY2(drawn > 0, "the inset's grid must show on the GPU frame");
}

void TestQCPAxisRect::aLegendKeepsItsPixelsOverAnInset()
{
    // Only graphs and scatters reach an inset's GPU layer: a colour map is painted into the paint
    // buffer, so the colour map this test used to hold said nothing about the GPU pass. This inset
    // holds a red graph and sits under the legend; the legend and the inset's own axes draw after
    // its data layer, so neither may take the line's pixels.
    QCustomPlot plot;
    plot.resize(400, 300);
    if (!showOnTheGpu(plot))
        QSKIP("no QRhi available in this environment");
    QCPAxisRect* parent = plot.axisRect().get();
    parent->xAxis()->setRange(0, 1);
    parent->yAxis()->setRange(0, 1);
    plot.legend->setVisible(true);
    plot.legend->setBrush(QBrush(Qt::yellow));
    parent->line(std::vector<double> { 0, 1 }, std::vector<double> { 0.5, 0.5 },
                 { .pen = QPen(Qt::green, 3), .name = QStringLiteral("signal") });
    // The inset's own graph must not add a legend row: its red icon would be red legend pixels.
    plot.setAutoAddPlottableToLegend(false);

    auto inset = parent->addInset(QCP::AxisRatio{0.5, 0.03}, QCP::AxisRatio{0.97, 0.53});
    inset->xAxis()->setRange(0, 1);
    inset->yAxis()->setRange(0, 1);
    inset->setTitle(QStringLiteral("zoom"));
    inset->axis(QCPAxis::atTop)->setVisible(true);
    inset->axis(QCPAxis::atTop)->setLabelColor(QColor(Qt::magenta));
    for (QCPAxis* axis : inset->axes())
    {
        axis->setBasePen(QPen(QColor(Qt::magenta), 2));
        axis->setTickPen(QPen(QColor(Qt::magenta)));
        axis->setSubTickPen(QPen(QColor(Qt::magenta)));
        axis->setTickLabelColor(QColor(Qt::magenta));
    }
    // Near the top of the data rect, where the legend is: the line runs the full width, and its
    // thick pen reaches over the top spine.
    const auto line = inset->line(std::vector<double> { 0, 1 }, std::vector<double> { 0.97, 0.97 },
                                  { .pen = QPen(Qt::red, 18),
                                    .name = QStringLiteral("inset signal") });
    plot.replot();
    QCoreApplication::processEvents();
    QVERIFY(!plot.grabFramebuffer().isNull()); // the frame the graph's geometry lands in is the next one
    plot.replot();
    QCoreApplication::processEvents();

    const QImage frame = plot.grabFramebuffer();
    const double scale = frame.width() / double(plot.width());
    const QRect legendBox = scaledRect(plot.legend->rect().adjusted(1, 1, -1, -1), scale);
    const QRect data = scaledRect(inset->rect(), scale);
    QVERIFY2(!legendBox.intersected(data).isEmpty(), "the legend sits over the inset's data");
    auto* gpu = Internals::plottableRhiLayer(plot, line->layer());
    QVERIFY2(gpu && gpu->hasGeometry(), "the inset's line must take the GPU path");

    const int yellow = countColour(frame, legendBox,
                                   [](const QColor& c)
                                   { return c.red() > 170 && c.green() > 170 && c.blue() < 120; });
    QVERIFY2(yellow > 20, "the legend's background must still be there");
    const int red = countColour(frame, legendBox, isRed);
    QVERIFY2(red == 0, qPrintable(QStringLiteral("the inset's GPU line covers the legend: %1 red pixels").arg(red)));

    // The inset's axes paint after its data layer: the thick line reaches over the top spine and
    // the title, and both keep their pixels.
    const QRect topSpine(data.left(), data.top() - 1, data.width(), 1);
    QVERIFY2(countColour(frame, topSpine, isMagenta) > 100,
             "the inset's top spine is drawn above its data");
    QCOMPARE(countColour(frame, topSpine, isRed), 0);
    const QRect dataTop(data.left() + 20, data.top() + 4, data.width() / 4, 8);
    QVERIFY2(countColour(frame, dataTop, isRed) > 20, "the line draws inside the inset's data rect");
    const QRect titleBand = scaledRect(inset->outerRect(), scale)
                                .intersected(QRect(0, 0, frame.width(), data.top() - 2));
    QVERIFY2(countColour(frame, titleBand, isMagenta) > 0, "the inset's title sits above its data");
    QCOMPARE(countColour(frame, titleBand, isRed), 0);
}
void TestQCPAxisRect::anInsetDrawsAboveItsParentOnTheGpu()
{
    // The export path's anInsetDrawsAboveItsParent, on the screen frame: the inset's own layers
    // compose after the parent's GPU line.
    QCustomPlot plot;
    plot.resize(400, 300);
    if (!showOnTheGpu(plot))
        QSKIP("no QRhi available in this environment");
    QCPAxisRect* parent = plot.axisRect().get();
    parent->xAxis()->setRange(0, 1);
    parent->yAxis()->setRange(0, 1);
    auto inset = parent->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    parent->line(std::vector<double> { 0, 1 }, std::vector<double> { 0.5, 0.5 },
                 { .pen = QPen(Qt::red, 9) });
    plot.replot();

    const QImage frame = plot.grabFramebuffer();
    const double scale = frame.width() / double(plot.width());
    const QRect inside = inset->rect().adjusted(3, 3, -3, -3);
    QCOMPARE(countColour(frame, scaledRect(inside, scale), isRed), 0);
    const QPoint outside(parent->rect().left() + 5, parent->rect().center().y());
    QVERIFY2(isRed(frame.pixelColor(qRound(outside.x() * scale), qRound(outside.y() * scale))),
             "the parent's line is drawn outside the inset");
}

void TestQCPAxisRect::theNewestInsetIsOnTop()
{
    // Each inset inserts its layers above the older insets', so the one added last draws on top; an
    // inset of an inset stays inside its parent's stack.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* parent = plot.axisRect().get();
    auto older = parent->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.7, 0.7});
    auto newer = parent->addInset(QCP::AxisRatio{0.3, 0.3}, QCP::AxisRatio{0.8999999999999999, 0.8999999999999999});
    auto nested = older->addInset(QCP::AxisRatio{0.05, 0.05}, QCP::AxisRatio{0.35, 0.35});
    older->setBackground(QBrush(Qt::red));
    newer->setBackground(QBrush(Qt::green));
    nested->setBackground(QBrush(Qt::blue));
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);

    const QRect overlap = older->rect().intersected(newer->rect());
    QVERIFY2(!overlap.isEmpty(), "the two insets overlap");
    const QColor second = image.pixelColor(overlap.center());
    QVERIFY2(second.green() > 150 && second.red() < 100,
             qPrintable(QStringLiteral("the newest inset must be on top, found %1,%2,%3")
                            .arg(second.red())
                            .arg(second.green())
                            .arg(second.blue())));
    const QColor insideNested = image.pixelColor(nested->rect().center());
    QVERIFY2(insideNested.blue() > 150 && insideNested.red() < 100,
             "an inset of an inset draws above its parent inset");
}


void TestQCPAxisRect::aSecondNestedInsetIsOnTop()
{
    // Two insets made in one inset: each takes its layers above its container's whole subtree, so
    // the newer one draws above the older instead of under it.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto container = plot.axisRect()->addInset(QCP::AxisRatio{0.05, 0.05}, QCP::AxisRatio{0.9500000000000001, 0.9500000000000001});
    auto first = container->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.7, 0.7});
    auto second = container->addInset(QCP::AxisRatio{0.35, 0.35}, QCP::AxisRatio{0.95, 0.95});
    first->setBackground(QBrush(Qt::red));
    second->setBackground(QBrush(Qt::green));
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);

    const QRect overlap = first->rect().intersected(second->rect());
    QVERIFY2(!overlap.isEmpty(), "the two nested insets overlap");
    const QColor top = image.pixelColor(overlap.center());
    QVERIFY2(top.green() > 150 && top.red() < 100,
             qPrintable(QStringLiteral("the newer nested inset must be on top, found %1,%2,%3")
                            .arg(top.red())
                            .arg(top.green())
                            .arg(top.blue())));
}

void TestQCPAxisRect::aPlottableMovedOntoAnInsetIsDrawn()
{
    // A plottable moved onto an inset's axes joins the inset's layer, so its opaque background does
    // not hide it; moved off, it goes back to the plot's data layer.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* parent = plot.axisRect().get();
    parent->xAxis()->setRange(0, 1);
    parent->yAxis()->setRange(0, 1);
    auto inset = parent->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    inset->xAxis()->setRange(0, 1);
    inset->yAxis()->setRange(0, 1);
    auto graph = parent->line(std::vector<double> { 0, 1 }, std::vector<double> { 0.5, 0.5 },
                              { .pen = QPen(Qt::red, 9) });

    qcp::ops::setAxisRect(*graph, inset);
    plot.replot();
    QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QVERIFY2(countColour(image, inset->rect().adjusted(3, 3, -3, -3), isRed) > 0,
             "a plottable moved onto an inset is drawn in it");

    qcp::ops::setAxisRect(*graph, QCPHandle<QCPAxisRect>(parent));
    plot.replot();
    image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(countColour(image, inset->rect().adjusted(3, 3, -3, -3), isRed), 0);
    QCOMPARE(graph->layer(), plot.layer(QStringLiteral("main")).get());
}


void TestQCPAxisRect::anItemFollowsTheAreaItIsIn()
{
    // An item whose positions name an inset measures there and draws there; moved back to the
    // parent rect, it goes under the inset's opaque background again.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* parent = plot.axisRect().get();
    auto inset = parent->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    auto item = plot.add<QCPItemRect>();
    for (const QCPItemPositionOps& position : { item->topLeft, item->bottomRight })
    {
        position->setType(QCPItemPosition::ptAxisRectRatio);
        position->setAxisRect(inset);
    }
    item->topLeft->set(QCP::AxisRatio { 0.2, 0.2 });
    item->bottomRight->set(QCP::AxisRatio { 0.8, 0.8 });
    item->setBrush(QBrush(Qt::red));
    item->setPen(QPen(Qt::NoPen));

    plot.replot();
    QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QVERIFY2(countColour(image, inset->rect().adjusted(4, 4, -4, -4), isRed) > 100,
             "an item placed on an inset is drawn in it");

    for (const QCPItemPositionOps& position : { item->topLeft, item->bottomRight })
        position->setAxisRect(QCPHandle<QCPAxisRect>(parent));
    plot.replot();
    image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(countColour(image, inset->rect().adjusted(4, 4, -4, -4), isRed), 0);
    QCOMPARE(item->layer(), plot.layer(QStringLiteral("annotations")).get());
}


void TestQCPAxisRect::aDestroyedSlotMayDeleteThePlotUnderTwoInsets()
{
    // The inset layout's own loop takes the insets one at a time. A slot that deletes the plot on the
    // first of them must not leave the second one naming it: the sweep checks the plot between two.
    QCustomPlot* plot = new QCustomPlot;
    plot->resize(400, 300);
    const QCPHandle<QCPAxisRect> rect = plot->axisRect();
    const QCPHandle<QCPAxisRect> first = rect->addInset(QCP::AxisRatio{0.05, 0.05}, QCP::AxisRatio{0.45, 0.45});
    const QCPHandle<QCPAxisRect> second = rect->addInset(QCP::AxisRatio{0.55, 0.05}, QCP::AxisRatio{0.9500000000000001, 0.45});
    const QCPHandle<QCPGraph> graph
        = second->add<QCPGraph>(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    QVERIFY(rect && first && second && graph);
    connect(graph.get(), &QObject::destroyed, plot,
            [&plot]
            {
                QCustomPlot* const dying = plot;
                plot = nullptr;
                delete dying;
            });

    // The insets go oldest first, so the graph's inset is the last one dropped: the plot goes with it,
    // and the two insets are left to the plot's own sweep.
    QCustomPlot* const owner = plot;
    owner->plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect.get()));
    QVERIFY(!rect->layout());
    runDeferredDeletes(); // the graph's destroyed() slot deletes the plot

    QVERIFY2(!plot, "the slot did not delete the plot");
    QVERIFY(!rect);
    QVERIFY(!first);
    QVERIFY(!second);
    QVERIFY(!graph);
}

void TestQCPAxisRect::anAxisDestroyedSlotMayDeleteThePlot()
{
    // The axes go one at a time too, so a slot on the first one's destroyed() may take the plot before
    // the second is removed.
    QCustomPlot* plot = new QCustomPlot;
    plot->resize(400, 300);
    const QCPHandle<QCPAxisRect> rect = plot->axisRect();
    const QCPHandle<QCPAxis> axis = rect->axis(QCPAxis::atBottom);
    QVERIFY(rect && axis);
    connect(axis.get(), &QObject::destroyed, plot,
            [&plot]
            {
                QCustomPlot* const dying = plot;
                plot = nullptr;
                delete dying;
            });

    QCustomPlot* const owner = plot;
    owner->plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect.get()));
    QVERIFY(!rect->layout());

    // The rect leaves at once and is freed by the event loop; its axes go with its own destructor,
    // so the slot runs at the deferred delete and no longer inside the removal.
    QVERIFY2(plot, "the axes of a rect that left are freed with it, after the operation");
    runDeferredDeletes();

    QVERIFY2(!plot, "the slot did not delete the plot");
    QVERIFY(!rect);
    QVERIFY(!axis);
}

void TestQCPAxisRect::aRemovedInsetHandsItsLayerBack()
{
    // A graph of the parent's, put on the inset's data layer by name, goes back to its default layer
    // when the inset leaves: the layer it named goes with the inset.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* parent = plot.axisRect().get();
    auto inset = parent->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    const QCPHandle<QCPGraph> graph
        = parent->line(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    QCPLayer* insetData = plot.layer(QStringLiteral("inset 1 data")).get();
    QVERIFY(insetData);
    graph->setLayer(QCPHandle<QCPLayer>(insetData));
    QCOMPARE(graph->layer()->name(), QStringLiteral("inset 1 data"));

    inset.remove();
    QVERIFY2(graph, "the graph is drawn in the parent, so it outlives the inset");
    QCOMPARE(graph->layer()->name(), QStringLiteral("main"));
    plot.replot();
}

void TestQCPAxisRect::aDestroyedSlotMayDeleteThePlotUnderARect()
{
    // A rect deletes the plottables drawn in it from its own destructor. A slot on their destroyed()
    // may delete the plot, as the grid's own cell drop allows: the rest of the destruction must not
    // touch the plot afterwards.
    QCustomPlot* plot = new QCustomPlot;
    plot->resize(400, 300);
    const QCPHandle<QCPAxisRect> inset = plot->axisRect()->addInset(QCP::AxisRatio{0.2, 0.2}, QCP::AxisRatio{0.7, 0.7});
    const QCPHandle<QCPGraph> graph
        = inset->add<QCPGraph>(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    QVERIFY(inset && graph);
    connect(graph.get(), &QObject::destroyed, plot,
            [&plot]
            {
                QCustomPlot* const dying = plot;
                plot = nullptr;
                delete dying;
            });

    inset.remove();
    // The graph's destroyed() slot runs with its free, and deletes the plot there.
    runDeferredDeletes();

    QVERIFY2(!plot, "the slot did not delete the plot");
    QVERIFY(!graph);
    QVERIFY(!inset);
}

void TestQCPAxisRect::aDestroyedSlotMayRemoveTheRectBeingDeleted()
{
    // The same slot may take the rect being deleted out of the world: through its handle, or through
    // its layout. Neither may delete it a second time.
    {
        QCustomPlot plot;
        plot.resize(400, 300);
        const QCPHandle<QCPAxisRect> inset = plot.axisRect()->addInset(QCP::AxisRatio{0.2, 0.2}, QCP::AxisRatio{0.7, 0.7});
        const QCPHandle<QCPGraph> graph
            = inset->add<QCPGraph>(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
        QVERIFY(inset && graph);
        connect(graph.get(), &QObject::destroyed, &plot, [inset]() mutable { inset.remove(); });

        inset.remove();
        runDeferredDeletes(); // the graph's destroyed() slot runs with its free

        QVERIFY(!inset);
        QVERIFY(!graph);
        plot.replot();
    }
    {
        QCustomPlot plot;
        plot.resize(400, 300);
        const QCPHandle<QCPAxisRect> inset = plot.axisRect()->addInset(QCP::AxisRatio{0.2, 0.2}, QCP::AxisRatio{0.7, 0.7});
        const QCPHandle<QCPGraph> graph
            = inset->add<QCPGraph>(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
        QVERIFY(inset && graph);
        // Its own layout handle is gone by then (it detached first), so the slot goes through the
        // layout it was in.
        const QCPHandle<QCPLayoutInset> layout = plot.axisRect()->insetLayout();
        connect(graph.get(), &QObject::destroyed, &plot,
                [layout, inset]
                {
                    // The rect has already gone by then: the layout has nothing to remove.
                    QVERIFY(!inset.get());
                });

        inset.remove();
        runDeferredDeletes(); // the graph's destroyed() slot runs with its free

        QVERIFY(!inset);
        QVERIFY(!graph);
        plot.replot();
    }
}

void TestQCPAxisRect::aChosenLayerSurvivesAMoveOntoAnInset()
{
    // Only a default layer moves with the area: an object on a layer of the user's own stays there,
    // and the inset's opaque background then draws over it.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* parent = plot.axisRect().get();
    parent->xAxis()->setRange(0, 1);
    parent->yAxis()->setRange(0, 1);
    auto inset = parent->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    inset->xAxis()->setRange(0, 1);
    inset->yAxis()->setRange(0, 1);
    QVERIFY(plot.addLayer(QStringLiteral("mine"), QCPHandle<QCPLayer>(plot.layer(QStringLiteral("main")).get()),
                          QCustomPlot::limAbove));
    QCPLayer* mine = plot.layer(QStringLiteral("mine")).get();

    auto graph = parent->line(std::vector<double> { 0, 1 }, std::vector<double> { 0.5, 0.5 },
                              { .pen = QPen(Qt::red, 9) });
    graph->setLayer(QCPHandle<QCPLayer>(mine));
    qcp::ops::setAxisRect(*graph, inset);
    QCOMPARE(graph->layer(), mine);
    plot.replot();
    QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(countColour(image, inset->rect().adjusted(3, 3, -3, -3), isRed), 0);

    auto item = plot.add<QCPItemRect>();
    item->setLayer(QCPHandle<QCPLayer>(mine));
    for (const QCPItemPositionOps& position : { item->topLeft, item->bottomRight })
    {
        position->setType(QCPItemPosition::ptAxisRectRatio);
        position->setAxisRect(inset);
        QCOMPARE(item->layer(), mine);
    }
    item->topLeft->set(QCP::AxisRatio { 0.2, 0.2 });
    item->bottomRight->set(QCP::AxisRatio { 0.8, 0.8 });
    item->setBrush(QBrush(Qt::blue));
    item->setPen(QPen(Qt::NoPen));
    for (const QCPItemPositionOps& position : { item->topLeft, item->bottomRight })
    {
        position->setAxisRect(QCPHandle<QCPAxisRect>(parent));
        QCOMPARE(item->layer(), mine);
    }
}
void TestQCPAxisRect::aClearedPixmapLetsTheThemeBack()
{
    // Clearing the pixmap is not choosing a background: the inset goes on following the plot's
    // brush. A pixmap really set is a choice, and a later background leaves it alone.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    inset->setBackground(QPixmap());
    QVERIFY2(!inset->backgroundSetByUser(), "clearing the pixmap does not choose a background");
    plot.setBackground(QBrush(QColor(255, 255, 0)));
    QCOMPARE(inset->backgroundBrush().color(), QColor(255, 255, 0));

    QPixmap pixmap(4, 4);
    pixmap.fill(Qt::black);
    inset->setBackground(pixmap);
    QVERIFY(inset->backgroundSetByUser());
    plot.setBackground(QBrush(QColor(0, 0, 255)));
    QCOMPARE(inset->backgroundBrush().color(), QColor(255, 255, 0));
}
void TestQCPAxisRect::thePlotBackgroundReachesAnInset()
{
    // An inset that follows the theme follows a later setBackground() too.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    plot.setBackground(QBrush(QColor(255, 255, 0)));
    QCOMPARE(inset->backgroundBrush().color(), QColor(255, 255, 0));
    plot.replot();
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    const QColor inside = image.pixelColor(inset->rect().center());
    QVERIFY2(inside.red() > 200 && inside.green() > 200 && inside.blue() < 80,
             qPrintable(QStringLiteral("the inset follows the plot's background, found %1,%2,%3")
                            .arg(inside.red())
                            .arg(inside.green())
                            .arg(inside.blue())));
}


void TestQCPAxisRect::aUserBackgroundSurvivesTheTheme()
{
    // The theme colours an inset that never chose a background; one that did keeps it.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto plain = plot.axisRect()->addInset(QCP::AxisRatio{0.05, 0.05}, QCP::AxisRatio{0.35, 0.35});
    auto chosen = plot.axisRect()->addInset(QCP::AxisRatio{0.5, 0.5}, QCP::AxisRatio{0.8, 0.8});
    chosen->setBackground(QBrush(QColor(0, 200, 0)));
    const auto theme = QCPTheme::dark(&plot);
    plot.setTheme(theme);
    QCOMPARE(plain->backgroundBrush().color(), QColor(QStringLiteral("#1e1e1e")));
    QCOMPARE(chosen->backgroundBrush().color(), QColor(0, 200, 0));
}


void TestQCPAxisRect::anInsetsTitleAndScaleGoOnItsAxesLayer()
{
    // An inset's own title and colour scale draw on its axes layer, above its data and above its
    // parent inset's opaque background.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.6, 0.6});
    auto nested = inset->addInset(QCP::AxisRatio{0.3, 0.3}, QCP::AxisRatio{0.8999999999999999, 0.8999999999999999});
    nested->axis(QCPAxis::atTop)->setLabelColor(QColor(Qt::magenta));
    nested->setTitle(QStringLiteral("nested"));
    nested->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                     std::vector<double> { 0, 1, 2, 3 });
    plot.replot();

    QCOMPARE(nested->colorScale()->layer(), nested->xAxis()->layer());
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    const QRect band(nested->rect().left(), nested->rect().top() - 22, nested->rect().width(), 22);
    const int title = countColour(image, band.intersected(image.rect()),
                                  [](const QColor& c)
                                  { return c.red() > 150 && c.blue() > 150 && c.green() < 120; });
    QVERIFY2(title > 0, "the nested inset's title is drawn above its parent's background");
}


void TestQCPAxisRect::anInsetLayerNamesAreStable()
{
    // A layer name counts the plot's insets instead of naming where the rect landed in memory.
    QCustomPlot first;
    first.resize(400, 300);
    auto older = first.axisRect()->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.4, 0.4});
    QVERIFY(first.axisRect()->addInset(QCP::AxisRatio{0.2, 0.2}, QCP::AxisRatio{0.5, 0.5}));
    const QStringList expected { QStringLiteral("inset 1 back"), QStringLiteral("inset 1 maps"),
                                 QStringLiteral("inset 1 data"), QStringLiteral("inset 1 axes"),
                                 QStringLiteral("inset 2 back"), QStringLiteral("inset 2 maps"),
                                 QStringLiteral("inset 2 data"), QStringLiteral("inset 2 axes") };
    QCOMPARE(insetLayerNames(first), expected);

    QCustomPlot second;
    second.resize(400, 300);
    QVERIFY(second.axisRect()->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.4, 0.4}));
    QCOMPARE(insetLayerNames(second), expected.mid(0, 4));

    older.remove();
    QCOMPARE(insetLayerNames(first), expected.mid(4));
}


void TestQCPAxisRect::addInsetRefusesBadRatios()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    const int before = plot.axisRects().size();
    const auto previous = qcp::setMisuseHandler(recordMisuse);
    const QList<std::pair<QCP::AxisRatio, QCP::AxisRatio>> bad {
        { { 0, 0 }, { 0, 0.5 } },       { { 0, 0 }, { -0.2, 0.5 } },
        { { 0, 0 }, { 0.5, -1 } },      { { qQNaN(), 0 }, { 0.5, 0.5 } },
        { { 0, 0 }, { 0.5, qInf() } },
    };
    for (const auto& [topLeft, bottomRight] : bad)
    {
        gMisuses = 0;
        const auto inset = plot.axisRect()->addInset(topLeft, bottomRight);
        QVERIFY2(!inset, "a ratio rect of no positive, finite size makes no inset");
        QCOMPARE(gMisuses, 1);
    }
    QCOMPARE(plot.axisRects().size(), before);

    // A rect that never had a plot is not a teardown: an inset needs a live plot, and saying so is
    // the report round 13 lost. Only the rect or the plot being destroyed answers quietly.
    QCPAxisRect plotless(nullptr, false);
    gMisuses = 0;
    QVERIFY2(!plotless.addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.3, 0.3}),
             "an inset needs a rect of a live plot");
    QCOMPARE(gMisuses, 1);

    // A rect whose plot is being torn down makes nothing either, and says nothing: a plot being
    // destroyed is an owner under the same rule as any other, so a rect of it that still lives
    // answers quietly too (test-teardown holds the plot's own case).
    auto* doomed = new QCustomPlot;
    doomed->resize(400, 300);
    const QPointer<QCPAxisRect> first = doomed->axisRect().get();
    const QPointer<QCPAxisRect> second = doomed->add<QCPAxisRect>(1, 0).get();
    QObject collector;
    bool refused = false;
    int reported = 0;
    const auto askALiveRect = [&]
    {
        QCPAxisRect* const live = first && !first->isBeingDestroyed() ? first.get() : second.get();
        if (!live || live->isBeingDestroyed())
            return;
        gMisuses = 0;
        refused = !live->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.3, 0.3});
        reported = gMisuses;
    };
    QObject::connect(first->xAxis(), &QObject::destroyed, &collector, askALiveRect);
    QObject::connect(second->xAxis(), &QObject::destroyed, &collector, askALiveRect);
    delete doomed;
    qcp::setMisuseHandler(previous);
    QVERIFY2(refused, "an inset needs a rect of a live plot");
    QCOMPARE(reported, 0);
}


void TestQCPAxisRect::aBrokenInsetLayerLeavesNothingBehind()
{
    // A layer already named like the inset's: the layers made before the failure go too, and so
    // does the rect.
    QCustomPlot plot;
    plot.resize(400, 300);
    QVERIFY(plot.addLayer(QStringLiteral("inset 1 data")));
    const auto previous = qcp::setMisuseHandler(recordMisuse);
    gMisuses = 0;
    const auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.4, 0.4});
    qcp::setMisuseHandler(previous);
    QVERIFY2(!inset, "the inset is not made when its layers cannot be");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(!plot.layer(QStringLiteral("inset 1 back")),
             "the layers made before the failure are removed");
    QCOMPARE(insetLayerNames(plot), QStringList { QStringLiteral("inset 1 data") });
    QCOMPARE(plot.axisRects().size(), 1);
}


void TestQCPAxisRect::lineTakesDataAndOptions()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const std::vector<double> keys { 0, 1, 2 };
  const std::vector<double> values { 3, 2, 1 };
  const QCPLineOptions options { .pen = QPen(Qt::red, 3), .name = QStringLiteral("signal") };

  // The data goes through the graph's data constructor: one pass over the ranges, no setData after.
  const QCPHandle<QCPGraph> graph = ar->line(keys, values, options);
  QVERIFY(graph);
  QCOMPARE(graph->pen(), options.pen);
  QCOMPARE(graph->name(), QStringLiteral("signal"));
  QCOMPARE(graph->dataCount(), 3);
  QCOMPARE(graph->dataMainValue(0), 3.0);
  QCOMPARE(graph->dataMainValue(2), 1.0);
  QCOMPARE(graph->keyAxis().get(), ar->xAxis().get());
}

void TestQCPAxisRect::lineWithNoPenDrawsMarkersOnly()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const QCPHandle<QCPGraph> markers =
      ar->line(std::vector<double> { 0, 1 }, std::vector<int> { 0, 1 },
               { .pen = QPen(Qt::NoPen),
                 .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 5 }) });
  QVERIFY(markers);
  QCOMPARE(markers->pen().style(), Qt::NoPen);
  QCOMPARE(markers->scatterStyle().shape(), QCPScatterStyle::ssDisc);
  QCOMPARE(markers->scatterStyle().size().px, 5.0);
  QVERIFY(markers->name().isEmpty());
}

void TestQCPAxisRect::textTakesAPositionAndAStyle()
{
  QCPAxisRect *ar = mPlot->axisRect();
  QCPTextStyle style;
  style.font = QFont(QStringLiteral("Serif"), 14);
  style.color = QColor(Qt::darkGreen);
  style.pen = QPen(Qt::darkBlue);
  style.brush = QBrush(QColor(255, 255, 255, 200));
  style.alignment = Qt::AlignRight | Qt::AlignBottom;
  style.rotation = QCP::Degrees { 12.0 };
  style.padding = QMarginsF(4, 5, 6, 7);

  const QCPHandle<QCPItemText> label =
      ar->text(QCP::AxisRatio { 0.05, 0.25 }, QStringLiteral("t"), style);
  QVERIFY(label);
  QCOMPARE(label->text(), QStringLiteral("t"));
  QCOMPARE(label->font(), style.font);
  QCOMPARE(label->color(), style.color);
  QCOMPARE(label->pen(), style.pen);
  QCOMPARE(label->brush(), style.brush);
  QCOMPARE(label->positionAlignment(), style.alignment);
  QCOMPARE(label->rotation(), style.rotation);
  QCOMPARE(label->padding(), QMargins(4, 5, 6, 7));

  // The position keeps the space it was given: a ratio of the rect, not the plot's axes.
  QCOMPARE(label->position->type(), QCPItemPosition::ptAxisRectRatio);
  QCOMPARE(label->position->coords(), QPointF(0.05, 0.25));
  QVERIFY(label->clipToAxisRect());
}

void TestQCPAxisRect::textAppliesEveryStyleField()
{
  QCPAxisRect *ar = mPlot->axisRect();
  QCPTextStyle style;
  // These equal QCPTextStyle's own defaults, which the item does not share: the call must still
  // apply them, not compare against the defaults and skip.
  QCOMPARE(style.alignment, Qt::Alignment(Qt::AlignLeft | Qt::AlignTop));
  style.textFlags = Qt::AlignRight | Qt::AlignVCenter;
  style.color = QColor(); // unset: the plot's foreground shows through

  const QCPHandle<QCPItemText> label =
      ar->text(QCP::Pixels { 20, 20 }, QStringLiteral("plain"), style);
  QVERIFY(label);
  QCOMPARE(label->positionAlignment(), Qt::Alignment(Qt::AlignLeft | Qt::AlignTop));
  QCOMPARE(label->textAlignment(), Qt::Alignment(Qt::AlignRight | Qt::AlignVCenter));
  QCOMPARE(label->color(), QColor(Qt::black)); // no theme on this plot, so black is its foreground
}

void TestQCPAxisRect::textItemMathTextIsOnByDefault()
{
  const QCPHandle<QCPItemText> label = mPlot->add<QCPItemText>();
  QVERIFY(label);
  // Today's look: the item has always been measured and drawn through the label renderer.
  QCOMPARE(label->mathText(), true);
}

void TestQCPAxisRect::textCopiesTheStyleMathText()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const QCPHandle<QCPItemText> plain = ar->text(
      QCP::Pixels { 20, 20 }, QStringLiteral("x"), { .mathText = false });
  QVERIFY(plain);
  QCOMPARE(plain->mathText(), false);

  const QCPHandle<QCPItemText> math = ar->text(
      QCP::Pixels { 20, 20 }, QStringLiteral("$x$"), { .mathText = true });
  QVERIFY(math);
  QCOMPARE(math->mathText(), true);

  // The flag the shortcut copies is the one the item measures with, not a field kept beside it.
  mPlot->replot();
  const int plainFlags = int(Qt::TextDontClip | plain->textAlignment());
  QCOMPARE(textBoxSize(*plain),
           QCP::paintedMetrics(plain->font())
               .boundingRect(0, 0, 0, 0, plainFlags, QStringLiteral("x"))
               .size());
  const int mathFlags = int(Qt::TextDontClip | math->textAlignment());
  QCOMPARE(textBoxSize(*math),
           QCPLabelRenderer::measureRectWith(QCPLabelRenderer::defaultRenderer().get(), math->font(),
                                             QStringLiteral("$x$"), mathFlags)
               .size());
}

void TestQCPAxisRect::flippingMathTextChangesTheMeasuredBox()
{
  const QFont font(QStringLiteral("Serif"), 14);
  const QString text = QStringLiteral("MMMM a text item");
  const QCPHandle<QCPItemText> label = mPlot->add<QCPItemText>();
  label->setFont(font);
  label->setText(text);
  label->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
  mPlot->replot();
  QVERIFY(label->mathText());
  const QSize measured = textBoxSize(*label);

  // The renderer measures a plain string a pixel wider and taller than the font's own metrics on
  // some platform fonts, the same on others: a flip after a measurement must land on the plain
  // measurement, and move the box wherever the two differ, never keep the first one.
  label->setMathText(false);
  mPlot->replot();
  const QSize plainBox = textBoxSize(*label);
  const int flags = int(Qt::TextDontClip | label->textAlignment());
  const QSize plainMetrics
      = QCP::paintedMetrics(font).boundingRect(0, 0, 0, 0, flags, text).size();
  QCOMPARE(plainBox, plainMetrics);
  QCOMPARE(plainBox == measured, measured == plainMetrics);
}

void TestQCPAxisRect::aPlainTextItemMeasuresWithFontMetrics()
{
  const QFont font(QStringLiteral("Serif"), 14);
  const QString text = QStringLiteral("MMMM a text item");
  const QCPHandle<QCPItemText> label = mPlot->add<QCPItemText>();
  label->setFont(font);
  label->setText(text);
  label->setMathText(false);
  label->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);

  const int flags = int(Qt::TextDontClip | label->textAlignment());
  QCOMPARE(textBoxSize(*label),
           QCP::paintedMetrics(font).boundingRect(0, 0, 0, 0, flags, text).size());
}

void TestQCPAxisRect::aMathTextItemMeasuresThroughTheRenderer()
{
  const QFont font(QStringLiteral("Serif"), 14);
  const QString text = QStringLiteral("MMMM a text item");
  const QCPHandle<QCPItemText> label = mPlot->add<QCPItemText>();
  label->setFont(font);
  label->setText(text);
  label->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
  QVERIFY(label->mathText());

  const int flags = int(Qt::TextDontClip | label->textAlignment());
  QCOMPARE(textBoxSize(*label),
           QCPLabelRenderer::measureRectWith(QCPLabelRenderer::defaultRenderer().get(), font, text, flags)
               .size());
}

void TestQCPAxisRect::aMathTextItemTypesetsLatex()
{
#if NEOQCP_WITH_LATEX
  const QFont font(QStringLiteral("Serif"), 14);
  const QString math = QStringLiteral("$\\alpha^2$");
  const QCPHandle<QCPItemText> label = mPlot->add<QCPItemText>();
  label->setFont(font);
  label->setText(math);
  label->setTextAlignment(Qt::AlignLeft);
  label->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);

  const int flags = int(Qt::TextDontClip | Qt::AlignLeft);
  QCOMPARE(textBoxSize(*label),
           QCPLabelRenderer::measureRectWith(QCPLatexLabelRenderer::instance().get(), font, math, flags)
               .size());
  // The typeset span is not the literal source a font would measure.
  QVERIFY(textBoxSize(*label).width()
          != QCP::paintedMetrics(font).boundingRect(0, 0, 0, 0, flags, math).width());
#else
  QSKIP("built without LaTeX");
#endif
}

void TestQCPAxisRect::ellipseTakesTwoCornersInTheirOwnSpaces()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const QBrush fill(QColor(0, 0, 255, 40));
  const QCPHandle<QCPItemEllipse> shaded = ar->ellipse(
      QCP::Data { 1, 2 }, QCP::Pixels { 300, 220 }, { .pen = QPen(Qt::darkCyan), .brush = fill });
  QVERIFY(shaded);
  QCOMPARE(shaded->topLeft->type(), QCPItemPosition::ptPlotCoords);
  QCOMPARE(shaded->topLeft->coords(), QPointF(1, 2));
  QCOMPARE(shaded->bottomRight->type(), QCPItemPosition::ptAbsolute);
  QCOMPARE(shaded->bottomRight->coords(), QPointF(300, 220));
  QCOMPARE(shaded->pen().color(), QColor(Qt::darkCyan));
  QCOMPARE(shaded->brush(), fill);
  QVERIFY(shaded->clipToAxisRect());
}

void TestQCPAxisRect::multiAxis()
{
  QCPAxisRect *ar = mPlot->axisRect();
  QCOMPARE(ar->axisCount(QCPAxis::atLeft), 1);
  QCOMPARE(ar->axisCount(QCPAxis::atRight), 1);
  QCOMPARE(ar->axisCount(QCPAxis::atBottom), 1);
  QCOMPARE(ar->axisCount(QCPAxis::atTop), 1);
  
  // test adding of axes:
  QList<qcp::HandleFor<QCPAxis>> newAxes = ar->addAxes(QCPAxis::atLeft | QCPAxis::atBottom);
  QCOMPARE(newAxes.size(), 2);
  QCOMPARE(ar->axisCount(QCPAxis::atLeft), 2);
  QCOMPARE(ar->axisCount(QCPAxis::atBottom), 2);
  
  // test removal of axes:
  ar->removeAxis(ar->axis(QCPAxis::atLeft, 0));
  QCOMPARE(mPlot->yAxis, (QCPAxis*)0);
  QCOMPARE(ar->axisCount(QCPAxis::atLeft), 1);
  QCOMPARE(ar->axis(QCPAxis::atLeft, 0), newAxes.at(0));
  QCPAxisRect stray(mPlot, false);
  const QCPHandle<QCPAxis> foreign = stray.addAxis(QCPAxis::atLeft);
  const auto previous = qcp::setMisuseHandler(test_misuse::record);
  test_misuse::calls.clear();
  ar->removeAxis(foreign);
  qcp::setMisuseHandler(previous);
  QCOMPARE(test_misuse::calls.size(), std::size_t(1));
  QCOMPARE(stray.axisCount(QCPAxis::atLeft), 1);
}

void TestQCPAxisRect::multiAxisMargins()
{
  QCPAxisRect *ar = mPlot->axisRect();
  
  // test the increasing margin when axes are added:
  mPlot->replot();
  int leftMarginOneAxis = ar->margins().left();
  int bottomMarginOneAxis = ar->margins().bottom();
  QCOMPARE(ar->addAxes(QCPAxis::atLeft | QCPAxis::atBottom).size(), 2);
  mPlot->replot();
  int leftMarginTwoAxes = ar->margins().left();
  int bottomMarginTwoAxes = ar->margins().bottom();
  QCOMPARE(leftMarginOneAxis*2+ar->axis(QCPAxis::atLeft, 1)->tickLengthIn().px, leftMarginTwoAxes);
  QCOMPARE(bottomMarginOneAxis*2+ar->axis(QCPAxis::atBottom, 1)->tickLengthIn().px, bottomMarginTwoAxes);
  
  // test increasing margin when offset is added to first axis:
  int secondAxisOffsetBefore = int(ar->axis(QCPAxis::atLeft, 1)->offset().px);
  ar->axis(QCPAxis::atLeft, 0)->setOffset(QCP::PixelLength { 5 });
  mPlot->replot();
  QCOMPARE(leftMarginTwoAxes+5, ar->margins().left());
  QCOMPARE(secondAxisOffsetBefore+5, ar->axis(QCPAxis::atLeft, 1)->offset().px);
  
  // test increasing margin when padding is added to either axis:
  ar->axis(QCPAxis::atLeft, 0)->setOffset(QCP::PixelLength { 0 });
  ar->axis(QCPAxis::atLeft, 0)->setPadding(QCP::PixelLength { 10 });
  mPlot->replot();
  QCOMPARE(leftMarginTwoAxes+5, ar->margins().left()); // +5 because padding is 5 by default and thus included in leftMarginTwoAxes already
  ar->axis(QCPAxis::atLeft, 1)->setPadding(QCP::PixelLength { 10 });
  mPlot->replot();
  QCOMPARE(leftMarginTwoAxes+10, ar->margins().left()); // +10 because padding is 5 by default and thus included in leftMarginTwoAxes already
}

void TestQCPAxisRect::xAxisAndYAxisAreTheFirstBottomAndLeft()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const QCPHandle<QCPAxis> bottom = ar->xAxis();
  const QCPHandle<QCPAxis> left = ar->yAxis();
  QCOMPARE(bottom.get(), ar->axis(QCPAxis::atBottom).get());
  QCOMPARE(left.get(), ar->axis(QCPAxis::atLeft).get());

  // The pair add<T> binds to: a plottable added without axes lands on xAxis() and yAxis().
  const QCPHandle<QCPGraph> graph = ar->add<QCPGraph>();
  QVERIFY(graph);
  QCOMPARE(graph->keyAxis().get(), bottom.get());
  QCOMPARE(graph->valueAxis().get(), left.get());

  // A second axis of a side comes after the first: the rect hands out the first, not the last.
  QVERIFY(ar->addAxis(QCPAxis::atBottom));
  QVERIFY(ar->addAxis(QCPAxis::atLeft));
  QCOMPARE(ar->xAxis().get(), bottom.get());
  QCOMPARE(ar->yAxis().get(), left.get());
}

void TestQCPAxisRect::xAxisAndYAxisAreEmptyOnceTheAxisIsRemoved()
{
  QCPAxisRect *ar = mPlot->axisRect();
  ar->removeAxis(ar->xAxis());
  // Asking for an axis the rect no longer has is a question, not misuse: empty, and silent.
  gMisuses = 0;
  const auto previous = qcp::setMisuseHandler(countMisuse);
  QVERIFY(!ar->xAxis());
  QCOMPARE(gMisuses, 0);
  qcp::setMisuseHandler(previous);
  QVERIFY(ar->yAxis());

  ar->removeAxis(ar->yAxis());
  QVERIFY(!ar->yAxis());

  // The rect regained its bottom axis: xAxis() hands the new one out again.
  QCPAxis *again = ar->addAxis(QCPAxis::atBottom);
  QCOMPARE(ar->xAxis().get(), again);
}

void TestQCPAxisRect::aPlotLessRectMakesItsDefaultAxes()
{
  // A plot-less element is the idiom: its default axes are made without a plot to read a font from.
  QCPAxisRect rect(nullptr);
  for (QCPAxis::AxisType type : { QCPAxis::atBottom, QCPAxis::atLeft, QCPAxis::atTop, QCPAxis::atRight })
    QCOMPARE(rect.axisCount(type), 1);
}

void TestQCPAxisRect::aPlotLessRectTakesThePlotsFontWhenItJoins()
{
  QCustomPlot plot;
  plot.setFont(QFont(QStringLiteral("Serif"), 20));
  const auto rect = plot.plotLayout()
                        ->addElement(1, 0, std::make_unique<QCPAxisRect>(nullptr))
                        .as<QCPAxisRect>();
  QVERIFY(rect);
  const auto bottom = rect->axis(QCPAxis::atBottom);
  QCOMPARE(bottom->labelFont(), plot.font());
  QCOMPARE(bottom->tickLabelFont(), plot.font());
  QCOMPARE(bottom->layer().get(), plot.layer(QStringLiteral("axes")).get());
  QCOMPARE(bottom->grid()->layer().get(), plot.layer(QStringLiteral("grid")).get());

  // An explicit font made before the join is the caller's, not the plot's.
  auto explicitRect = std::make_unique<QCPAxisRect>(nullptr);
  const QFont courier(QStringLiteral("Courier"), 8);
  explicitRect->axis(QCPAxis::atBottom)->setLabelFont(courier);
  const auto placed = plot.plotLayout()->addElement(2, 0, std::move(explicitRect));
  QCOMPARE(placed.as<QCPAxisRect>()->axis(QCPAxis::atBottom)->labelFont(), courier);
}

void TestQCPAxisRect::axisRemovalConsequencesToPlottables()
{
  // test consequences to plottables when one of their axes is removed:
  QCPGraph *graph = mPlot->addGraph(mPlot->xAxis, mPlot->yAxis);
  graph->setData(QVector<double>() << 1 << 2 << 3, QVector<double>() << 1 << 0 << -1);
  mPlot->replot();

  mPlot->axisRect()->removeAxis(mPlot->xAxis);
  gMisuses = 0;
  const auto previous = qcp::setMisuseHandler(countMisuse);
  mPlot->replot();
  qcp::setMisuseHandler(previous);
  QCOMPARE(gMisuses, 1); // the graph without a key axis is not drawn
  mPlot->rescaleAxes();
  // A frame that lost its axes rescales quietly: the plottable is inert, and saying so once is
  // drawableAxes()'s job, not the rescale's.
  graph->rescaleAxes();

  // test replacement of previously removed axis:
  QCPAxis *newAxis = mPlot->axisRect()->addAxis(QCPAxis::atBottom);
  graph->setKeyAxis(QCPHandle<QCPAxis>(newAxis));
  mPlot->replot();
  mPlot->rescaleAxes();
  graph->rescaleAxes();
}

void TestQCPAxisRect::axisRemovalConsequencesToItems()
{
  // test consequences to items when their axes are removed:
  QCPItemLine *item = mPlot->add<QCPItemLine>();
  mPlot->replot();

  mPlot->axisRect()->removeAxis(mPlot->xAxis);
  // The item is recorded from its axes: without them the recording is refused, once for the item,
  // and it draws nothing.
  expectMissingAxis();
  mPlot->replot();
  mPlot->axisRect()->removeAxis(mPlot->yAxis);
  mPlot->replot(); // the item already reported its missing axis
  
  
  gMisuses = 0;
  const auto previousHandler = qcp::setMisuseHandler(countMisuse);
  item->start->setPixelPosition(QCP::Pixels { 1, 2 });
  qcp::setMisuseHandler(previousHandler);
  QCOMPARE(gMisuses, 1); // one report for the position, not one per slot
  
  // change type to axis-independent coordinates:
  item->start->setType(QCPItemPosition::ptAxisRectRatio);
  item->end->setType(QCPItemPosition::ptAxisRectRatio);
  mPlot->replot(); // shouldn't output any debug messages now because we've changed the type to be independent of axes
  // change back to axis-dependent coordinates:
  item->start->setType(QCPItemPosition::ptPlotCoords);
  item->end->setType(QCPItemPosition::ptPlotCoords);
  
  // test replacement of previously removed axis:
  QCPAxis *newXAxis = mPlot->axisRect()->addAxis(QCPAxis::atBottom);
  QCPAxis *newYAxis = mPlot->axisRect()->addAxis(QCPAxis::atLeft);
  item->start->setAxes(QCPHandle<QCPAxis>(newXAxis), QCPHandle<QCPAxis>(newYAxis));
  item->end->setAxes(QCPHandle<QCPAxis>(newXAxis), QCPHandle<QCPAxis>(newYAxis));
  mPlot->replot();
}

void TestQCPAxisRect::axisRectRemovalConsequencesToPlottables()
{
  // A rect owns what is drawn in it: removing the rect takes the graph whose frame it was.
  const QCPHandle<QCPGraph> graph = mPlot->addGraph(mPlot->xAxis, mPlot->yAxis);
  graph->setData(QVector<double>() << 1 << 2 << 3, QVector<double>() << 1 << 0 << -1);
  mPlot->replot();

  mPlot->plotLayout()->removeAt(0);
  mPlot->plotLayout()->simplify();
  QCOMPARE(mPlot->plotLayout()->elementCount(), 0);
  runDeferredDeletes(); // the rect let its graph go at once; Qt frees it after the removal
  QVERIFY2(!graph, "the graph outlived the rect it was drawn in");
  gMisuses = 0;
  const auto previous = qcp::setMisuseHandler(countMisuse);
  mPlot->layer("main")->markDirty();
  mPlot->replot();
  qcp::setMisuseHandler(previous);
  QCOMPARE(gMisuses, 0); // nothing was left behind to report

  // A rect added afterwards draws its own graph.
  QVERIFY(qobject_cast<QCPLayoutGrid*>(mPlot->plotLayout())->addElement(0, 0,std::unique_ptr<QCPLayoutElement>(new QCPAxisRect(mPlot))));
  const QCPHandle<QCPGraph> fresh = mPlot->axisRect()->line(QVector<double>() << 1 << 2 << 3,
                                                            QVector<double>() << 1 << 0 << -1);
  QVERIFY(fresh);
  mPlot->replot();
  mPlot->rescaleAxes();
}

void TestQCPAxisRect::axisRectRemovalConsequencesToItems()
{
  // A rect owns the items bound to it, as it does its plottables.
  const QCPHandle<QCPItemLine> item = mPlot->add<QCPItemLine>();
  item->setClipAxisRect(mPlot->axisRect());
  item->setClipToAxisRect(true);
  item->start->setAxisRect(mPlot->axisRect());
  item->start->setType(QCPItemPosition::ptAxisRectRatio);
  mPlot->replot();

  mPlot->plotLayout()->removeAt(0);
  mPlot->plotLayout()->simplify();
  QCOMPARE(mPlot->plotLayout()->elementCount(), 0);
  runDeferredDeletes(); // the rect let its item go at once; Qt frees it after the removal
  QVERIFY2(!item, "the item outlived the rect it was drawn in");

  gMisuses = 0;
  const auto previous = qcp::setMisuseHandler(countMisuse);
  mPlot->replot(); // nothing left in a frame, nothing to report
  qcp::setMisuseHandler(previous);
  QCOMPARE(gMisuses, 0);

  // A rect added afterwards draws its own items.
  QVERIFY(qobject_cast<QCPLayoutGrid*>(mPlot->plotLayout())->addElement(0, 0,std::unique_ptr<QCPLayoutElement>(new QCPAxisRect(mPlot))));
  const QCPHandle<QCPItemLine> fresh = mPlot->add<QCPItemLine>();
  fresh->start->setAxisRect(mPlot->axisRect());
  fresh->start->setType(QCPItemPosition::ptAxisRectRatio);
  QVERIFY(fresh);
  mPlot->replot();
}

void TestQCPAxisRect::axisRectRemovalConveniencePointers()
{
  mPlot->plotLayout()->removeAt(0);
  mPlot->plotLayout()->simplify();
  QCOMPARE(mPlot->plotLayout()->elementCount(), 0);
  
  QCOMPARE(mPlot->xAxis, (QCPAxis*)0);
  QCOMPARE(mPlot->yAxis, (QCPAxis*)0);
  QCOMPARE(mPlot->xAxis2, (QCPAxis*)0);
  QCOMPARE(mPlot->yAxis2, (QCPAxis*)0);
  QCOMPARE(mPlot->legend, (QCPLegend*)0);
  
  QCPAxisRect *axRect = new QCPAxisRect(mPlot, false);
  QVERIFY(mPlot->plotLayout()->addElement(0, 0,std::unique_ptr<QCPLayoutElement>(axRect)));
  QCOMPARE(mPlot->xAxis, (QCPAxis*)0);
  QCOMPARE(mPlot->yAxis, (QCPAxis*)0);
  QCOMPARE(mPlot->xAxis2, (QCPAxis*)0);
  QCOMPARE(mPlot->yAxis2, (QCPAxis*)0);
  
  QCPAxis *ab = axRect->addAxis(QCPAxis::atBottom);
  QCOMPARE(mPlot->xAxis, ab);
  QCOMPARE(mPlot->yAxis, (QCPAxis*)0);
  QCOMPARE(mPlot->xAxis2, (QCPAxis*)0);
  QCOMPARE(mPlot->yAxis2, (QCPAxis*)0);
  QCPAxis *al = axRect->addAxis(QCPAxis::atLeft);
  QCOMPARE(mPlot->xAxis, ab);
  QCOMPARE(mPlot->yAxis, al);
  QCOMPARE(mPlot->xAxis2, (QCPAxis*)0);
  QCOMPARE(mPlot->yAxis2, (QCPAxis*)0);
  QCPAxis *at = axRect->addAxis(QCPAxis::atTop);
  QCOMPARE(mPlot->xAxis, ab);
  QCOMPARE(mPlot->yAxis, al);
  QCOMPARE(mPlot->xAxis2, at);
  QCOMPARE(mPlot->yAxis2, (QCPAxis*)0);
  QCPAxis *ar = axRect->addAxis(QCPAxis::atRight);
  QCOMPARE(mPlot->xAxis, ab);
  QCOMPARE(mPlot->yAxis, al);
  QCOMPARE(mPlot->xAxis2, at);
  QCOMPARE(mPlot->yAxis2, ar);
  
  QCOMPARE(mPlot->legend, (QCPLegend*)0);
  QCPLegend *leg = new QCPLegend();
  QVERIFY(axRect->insetLayout()->addElement(std::unique_ptr<QCPLegend>(leg),
                                    Qt::AlignRight | Qt::AlignTop));
  QCOMPARE(mPlot->legend, leg);
}














void TestQCPAxisRect::axisLabelLaidOutOncePerChange()
{
  // SciQLop#143: a full text layout of the axis label on every replot was ~40 % of
  // QCPAxis::draw. The label rarely changes, so a pan must reuse it.
  const auto shared = std::make_shared<CountingLabelRenderer>();
  const CountingLabelRenderer& renderer = *shared;
  mPlot->yAxis->setLabelRenderer(shared);
  mPlot->yAxis->setLabel("B_gse\n[nT]");
  mPlot->replot();
  QVERIFY(renderer.draws > 0);
  const int draws = renderer.draws, measures = renderer.measures;

  for (int i = 0; i < 5; ++i)
  {
    mPlot->yAxis->setRange(i, i + 10);
    mPlot->replot();
  }
  QCOMPARE(renderer.draws, draws);
  QCOMPARE(renderer.measures, measures);

  mPlot->yAxis->setLabel("B_gsm\n[nT]");
  mPlot->replot();
  QVERIFY(renderer.draws > draws);
  const int afterText = renderer.draws;

  mPlot->yAxis->setLabelColor(Qt::red);
  mPlot->replot();
  QVERIFY(renderer.draws > afterText);
}

void TestQCPAxisRect::axisLabelRedrawnForExports()
{
  // Exports stay vector: a PDF must get the text, not a cached pixmap of it.
  const auto shared = std::make_shared<CountingLabelRenderer>();
  const CountingLabelRenderer& renderer = *shared;
  mPlot->xAxis->setLabelRenderer(shared);
  mPlot->xAxis->setLabel("time");
  mPlot->replot();
  const int draws = renderer.draws;
  QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
  QVERIFY(renderer.draws > draws);
}

static QRect inkBounds(const QImage& image)
{
  QRect bounds;
  for (int y = 0; y < image.height(); ++y)
    for (int x = 0; x < image.width(); ++x)
      if (qGray(image.pixel(x, y)) < 200)
        bounds |= QRect(x, y, 1, 1);
  return bounds;
}

void TestQCPAxisRect::axisLabelPictureMatchesDirectText()
{
  // The cached picture must land exactly where drawText would put the text, rotated
  // sides included, and a label longer than the axis must not be cropped.
  for (auto type : {QCPAxis::atLeft, QCPAxis::atRight, QCPAxis::atTop, QCPAxis::atBottom})
  {
    for (const QString& label : {QStringLiteral("B_gse\n[nT]"),
                                 QStringLiteral("a label much longer than this short axis is")})
    {
      auto render = [&](bool exportMode) {
        QCPAxisPainterPrivate axis(mPlot);
        axis.type = type;
        axis.label = label;
        axis.labelFont = QFont("sans", 10);
        axis.labelColor = Qt::black;
        axis.labelPadding = 5;
        axis.tickLabelPadding = 5;
        axis.tickLabelRotation = 0;
        axis.tickLabelSide = QCPAxis::lsOutside;
        axis.substituteExponent = false;
        axis.numberMultiplyCross = false;
        axis.tickLengthIn = axis.tickLengthOut = axis.subTickLengthIn = axis.subTickLengthOut = 0;
        axis.offset = 0;
        axis.abbreviateDecimalPowers = false;
        axis.reversedEndings = false;
        axis.viewportRect = QRect(0, 0, 400, 300);
        axis.axisRect = QRect(150, 120, 100, 60);
        QImage image(400, 300, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        QCPPainter painter(&image);
        if (exportMode)
          painter.setMode(QCPPainter::pmNoCaching);
        axis.draw(&painter);
        axis.draw(&painter); // second draw goes through the cached picture
        return image;
      };
      // Glyph antialiasing differs (upright text turned as a picture vs text drawn rotated),
      // so compare where the ink lands, to the pixel an antialiased edge may add or drop.
      const QImage cachedImage = render(false), directImage = render(true);
      const QRect cached = inkBounds(cachedImage), direct = inkBounds(directImage);
      if (qAbs(cached.left() - direct.left()) > 1 || qAbs(cached.right() - direct.right()) > 1
          || qAbs(cached.top() - direct.top()) > 1 || qAbs(cached.bottom() - direct.bottom()) > 1)
        keepImagesForCi(QString("axis-label-side%1-%2").arg(int(type)).arg(label.size()), cachedImage, directImage);
      QVERIFY2(qAbs(cached.left() - direct.left()) <= 1 && qAbs(cached.right() - direct.right()) <= 1
                   && qAbs(cached.top() - direct.top()) <= 1
                   && qAbs(cached.bottom() - direct.bottom()) <= 1,
               qPrintable(QString("side %1, label '%2'").arg(int(type)).arg(label)));
    }
  }
}

void TestQCPAxisRect::logAxisMarginIsRightOnTheFirstFrame()
{
  // The margin is measured before the first draw: it must already see the log axis's
  // abbreviated powers ("10^8", not "1·10^8"), or the first frame lays out wider than the next.
  QCustomPlot plot;
  plot.resize(400, 300);
  plot.setLocale(QLocale(QLocale::English, QLocale::UnitedStates));
  plot.yAxis->setScale(QCPScale::log());
  plot.yAxis->setTicker(QSharedPointer<QCPAxisTickerLog>::create());
  plot.yAxis->setNumberFormat(QCP::NumberFormat { 'e', true, false });
  plot.yAxis->setNumberPrecision(0);
  plot.yAxis->setTickLabelFont(QFont("sans", 30)); // makes the "1·" prefix hard to miss
  plot.yAxis->setRange(1e-3, 1e8);
  plot.replot();
  const int firstFrame = plot.axisRect()->left();
  plot.yAxis->setNumberFormat(QCP::NumberFormat { 'e', true, true }); // measured again, now after a draw
  plot.yAxis->setNumberFormat(QCP::NumberFormat { 'e', true, false });
  plot.replot();
  QCOMPARE(firstFrame, plot.axisRect()->left());
}

void TestQCPAxisRect::beautifulPowersInEveryLocale()
{
  // QLocale::exponential() is "E" for most locales, while number formatting writes "1e+08":
  // beautiful powers must not depend on the case of the exponent character.
  for (const QLocale& locale : {QLocale::c(), QLocale(QLocale::English, QLocale::UnitedStates),
                                QLocale(QLocale::French, QLocale::France)})
  {
    QCustomPlot plot;
    plot.setLocale(locale);
    auto measure = [&](bool beautiful) {
      QCPAxisPainterPrivate axis(&plot);
      axis.type = QCPAxis::atLeft;
      axis.tickLabelFont = QFont("sans", 30);
      axis.tickLabelSide = QCPAxis::lsOutside;
      axis.substituteExponent = beautiful;
      axis.abbreviateDecimalPowers = true;
      axis.tickLabels = {QStringLiteral("1e+08")};
      return axis.size();
    };
    QVERIFY2(measure(true) < measure(false), qPrintable(locale.name()));
  }
}

void TestQCPAxisRect::longPlainLabelIsElidedToTheAxis()
{
  // A label longer than its axis used to overflow it at both ends, into the
  // neighbouring plots of a stack. It is elided to the axis length now.
  QCPAxisPainterPrivate axis(mPlot);
  axis.type = QCPAxis::atBottom;
  axis.label = QStringLiteral("Magnetic field vector in GSE plus Btotal (8 or 16 S/s) [nT (all flags)]");
  axis.labelFont = QFont("sans", 10);
  axis.labelColor = Qt::black;
  axis.labelPadding = 5;
  axis.tickLabelSide = QCPAxis::lsOutside;
  axis.tickLengthIn = axis.tickLengthOut = axis.subTickLengthIn = axis.subTickLengthOut = 0;
  axis.viewportRect = QRect(0, 0, 400, 300);
  axis.axisRect = QRect(150, 120, 100, 60);
  QImage image(400, 300, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::white);
  QCPPainter painter(&image);
  axis.draw(&painter);
  painter.end();
  const QRect ink = inkBounds(image.copy(0, 185, 400, 115)); // below the axis: the label
  QVERIFY(!ink.isEmpty());
  QVERIFY2(ink.left() >= 149 && ink.right() <= 251,
           qPrintable(QStringLiteral("label ink spans %1..%2").arg(ink.left()).arg(ink.right())));
}

void TestQCPAxisRect::labelRenderersDecideWhatCanBeElided()
{
  const QFont font("sans", 10);
  const QString plain = QStringLiteral("a label much longer than the room it is given");
  const QString elided = QCPLabelRenderer::elideWith(nullptr, font, plain, 80);
  QVERIFY(elided != plain);
  QVERIFY(QFontMetrics(font).horizontalAdvance(elided) <= 80);

  // A custom renderer's markup must not be cut: by default it is kept whole.
  CountingLabelRenderer custom;
  QCOMPARE(QCPLabelRenderer::elideWith(&custom, font, plain, 80), plain);

#if NEOQCP_WITH_LATEX
  const auto latexRenderer = QCPLatexLabelRenderer::instance();
  const QCPLabelRenderer* latex = latexRenderer.get();
  QCOMPARE(QCPLabelRenderer::elideWith(latex, font, plain, 80), elided);
  const QString math = QStringLiteral("$B_{gse}$ a label much longer than the room it is given");
  QCOMPARE(QCPLabelRenderer::elideWith(latex, font, math, 80), math);
#endif
}

void TestQCPAxisRect::dragMovesEveryAxisByDefault()
{
  mPlot->setInteractions(QCP::iRangeDrag);
  mPlot->resize(400, 300);
  QCPAxis* secondLeft = mPlot->axisRect()->addAxis(QCPAxis::atLeft);
  mPlot->replot();

  const QPointF centre = rectCentre(mPlot);
  const QPointF to = centre - QPointF(0, 50);
  const QCPRange startLeft = mPlot->yAxis->range();
  const QCPRange expectedLeft = draggedByPixels(mPlot->yAxis, centre.y(), to.y());
  const QCPRange expectedSecond = draggedByPixels(secondLeft, centre.y(), to.y());

  dragOn(mPlot, centre.toPoint(), to.toPoint());

  QVERIFY2(!sameRange(mPlot->yAxis->range(), startLeft), "the primary left axis did not move");
  QVERIFY2(sameRange(mPlot->yAxis->range(), expectedLeft),
           "the primary left axis did not move by its own 50 px");
  QVERIFY2(sameRange(secondLeft->range(), expectedSecond),
           "the second left axis did not move by its own 50 px");
}

void TestQCPAxisRect::defaultSetKeepsThePrimaryAxisFirst()
{
  mPlot->resize(400, 300);
  mPlot->replot();
  QCPAxisRect* ar = mPlot->axisRect();

  QCOMPARE(ar->rangeDragAxis(Qt::Horizontal), mPlot->xAxis);
  QCOMPARE(ar->rangeDragAxis(Qt::Vertical), mPlot->yAxis);
  QCOMPARE(ar->rangeZoomAxis(Qt::Horizontal), mPlot->xAxis);
  QCOMPARE(ar->rangeZoomAxis(Qt::Vertical), mPlot->yAxis);
  QCOMPARE(qcp::pointers(ar->rangeDragAxes(Qt::Horizontal)), (QList<QCPAxis*> { mPlot->xAxis, mPlot->xAxis2 }));
  QCOMPARE(qcp::pointers(ar->rangeDragAxes(Qt::Vertical)), (QList<QCPAxis*> { mPlot->yAxis, mPlot->yAxis2 }));
  QCOMPARE(qcp::pointers(ar->rangeZoomAxes(Qt::Horizontal)), (QList<QCPAxis*> { mPlot->xAxis, mPlot->xAxis2 }));
  QCOMPARE(qcp::pointers(ar->rangeZoomAxes(Qt::Vertical)), (QList<QCPAxis*> { mPlot->yAxis, mPlot->yAxis2 }));
}

void TestQCPAxisRect::optedOutAxisStaysPut()
{
  mPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
  mPlot->resize(400, 300);
  mPlot->replot();
  const QPointF centre = rectCentre(mPlot);

  mPlot->xAxis->setRangeDraggable(false);
  const QCPRange start = mPlot->xAxis->range();
  const QCPRange topStart = mPlot->xAxis2->range();
  dragOn(mPlot, centre.toPoint(), (centre + QPointF(40, 0)).toPoint());
  QCOMPARE(mPlot->xAxis->range(), start);
  QVERIFY2(!sameRange(mPlot->xAxis2->range(), topStart), "the other horizontal axis stayed put too");

  mPlot->xAxis->setRangeDraggable(true);
  mPlot->xAxis->setRangeZoomable(false);
  const QCPRange zoomStart = mPlot->xAxis->range();
  const QCPRange topZoomStart = mPlot->xAxis2->range();
  wheelOn(mPlot, centre);
  QCOMPARE(mPlot->xAxis->range(), zoomStart);
  QVERIFY2(!sameRange(mPlot->xAxis2->range(), topZoomStart),
           "the other horizontal axis did not zoom");
}

void TestQCPAxisRect::explicitListWinsWhole()
{
  mPlot->setInteractions(QCP::iRangeDrag);
  mPlot->resize(400, 300);
  mPlot->replot();
  QCPAxisRect* ar = mPlot->axisRect();
  const QPointF centre = rectCentre(mPlot);

  mPlot->xAxis->setRangeDraggable(false);
  ar->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { mPlot->xAxis });
  const QCPRange xStart = mPlot->xAxis->range();
  const QCPRange yStart = mPlot->yAxis->range();
  const QCPRange y2Start = mPlot->yAxis2->range();

  dragOn(mPlot, centre.toPoint(), (centre + QPointF(50, 50)).toPoint());

  QVERIFY2(!sameRange(mPlot->xAxis->range(), xStart),
           "the explicit list did not override the axis opt-out");
  QCOMPARE(mPlot->yAxis->range(), yStart);
  QCOMPARE(mPlot->yAxis2->range(), y2Start);
}

void TestQCPAxisRect::resetRestoresTheDefault()
{
  mPlot->setInteractions(QCP::iRangeDrag);
  mPlot->resize(400, 300);
  mPlot->replot();
  QCPAxisRect* ar = mPlot->axisRect();
  const QPointF centre = rectCentre(mPlot);

  mPlot->xAxis->setRangeDraggable(false);
  ar->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { mPlot->xAxis });
  ar->resetRangeDragAxes();

  const QCPRange xStart = mPlot->xAxis->range();
  const QCPRange yStart = mPlot->yAxis->range();
  dragOn(mPlot, centre.toPoint(), (centre + QPointF(50, 50)).toPoint());

  QCOMPARE(mPlot->xAxis->range(), xStart);
  QVERIFY2(!sameRange(mPlot->yAxis->range(), yStart),
           "the reset did not bring the default set back");
}

void TestQCPAxisRect::linkedAxisMovesItsSourceOnce()
{
  mPlot->setInteractions(QCP::iRangeZoom);
  mPlot->resize(400, 300);
  mPlot->replot();
  mPlot->xAxis2->linkTo(mPlot->xAxis);

  const QPointF centre = rectCentre(mPlot);
  const double factor = mPlot->axisRect()->rangeZoomFactor(Qt::Horizontal);
  const QCPRange expected = zoomedBy(mPlot->xAxis, factor, centre.x());

  wheelOn(mPlot, centre);

  QVERIFY2(sameRange(mPlot->xAxis->range(), expected),
           qPrintable(QStringLiteral("source is (%1, %2)")
                          .arg(mPlot->xAxis->range().lower)
                          .arg(mPlot->xAxis->range().upper)));
  QVERIFY2(sameRange(mPlot->xAxis2->range(), mPlot->xAxis->range()),
           "the linked axis and its source disagree after one wheel step");
}

void TestQCPAxisRect::draggingOnlyTheLinkedAxisMovesTheSource()
{
  mPlot->setInteractions(QCP::iRangeDrag);
  mPlot->resize(400, 300);
  mPlot->replot();
  mPlot->xAxis2->linkTo(mPlot->xAxis, [](double v) { return 2.0 * v; },
                        [](double v) { return v / 2.0; });
  mPlot->axisRect()->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { mPlot->xAxis2 });

  const QPointF centre = rectCentre(mPlot);
  const QCPRange start = mPlot->xAxis->range();
  const double diff
      = mPlot->xAxis->pixelToCoord(centre.x()) - mPlot->xAxis->pixelToCoord(centre.x() + 40);
  const QCPRange expected(start.lower + diff, start.upper + diff);

  dragOn(mPlot, centre.toPoint(), (centre + QPointF(40, 0)).toPoint());

  QVERIFY2(sameRange(mPlot->xAxis->range(), expected),
           qPrintable(QStringLiteral("source is (%1, %2)")
                          .arg(mPlot->xAxis->range().lower)
                          .arg(mPlot->xAxis->range().upper)));
  QVERIFY2(sameRange(mPlot->xAxis2->range(),
                     QCPRange(2.0 * expected.lower, 2.0 * expected.upper)),
           "the linked axis no longer shows twice its source");
}

void TestQCPAxisRect::optingASourceOutStopsItsLinkedAxis()
{
    mPlot->resize(400, 300);
    mPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    mPlot->axisRect()->setFrame();
    mPlot->xAxis->setRangeDraggable(false);
    mPlot->replot();
    const QPoint from = rectCentre(mPlot).toPoint();
    const QCPRange before = mPlot->xAxis->range();
    dragOn(mPlot, from, from + QPoint(40, 0));
    QCOMPARE(mPlot->xAxis->range(), before); // the source opted out...
    QCOMPARE(mPlot->xAxis2->range(), before); // ...so its linked axis stays put too
    mPlot->xAxis->setRangeDraggable(true);
    mPlot->xAxis->setRangeZoomable(false);
    wheelOn(mPlot, rectCentre(mPlot));
    QCOMPARE(mPlot->xAxis->range(), before);
    QCOMPARE(mPlot->xAxis2->range(), before);
}

void TestQCPAxisRect::aFrameShowsTheFourAxes()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPAxis* top = rect->axis(QCPAxis::atTop).get();
    QCPAxis* right = rect->axis(QCPAxis::atRight).get();
    rect->setFrame();

    QCOMPARE(rect->axes().size(), 4);
    for (QCPAxis* axis : rect->axes())
        QVERIFY(axis->visible());
    QCOMPARE(top->linkSource(), rect->xAxis().get());
    QCOMPARE(right->linkSource(), rect->yAxis().get());
    QVERIFY2(!top->tickLabels(), "the top axis follows the bottom one without labels");
    QVERIFY2(!right->tickLabels(), "the right axis follows the left one without labels");

    rect->xAxis()->setRange(2, 4);
    QCOMPARE(top->range(), QCPRange(2, 4));
    rect->yAxis()->setRange(1, 3);
    QCOMPARE(right->range(), QCPRange(1, 3));
}

void TestQCPAxisRect::aBareFrameHasNoTicksAndNoGrid()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    rect->setFrame({ .ticks = false, .grid = false });

    QCOMPARE(rect->axes().size(), 4);
    for (QCPAxis* axis : rect->axes())
    {
        QVERIFY(axis->visible());
        QVERIFY2(!axis->ticks(), "the bare frame keeps no tick");
        QVERIFY2(!axis->grid()->visible(), "the bare frame draws no grid");
    }
}

void TestQCPAxisRect::aSecondFrameCallIsHarmless()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    const QList<qcp::HandleFor<QCPAxis>> axes = rect->axes();
    rect->setFrame();
    gMisuses = 0;

    rect->setFrame({ .ticks = false, .grid = false });
    rect->setFrame();

    QCOMPARE(rect->axes(), axes);
    QCOMPARE(gMisuses, 0);
    QCOMPARE(rect->axis(QCPAxis::atTop)->linkSource(), rect->xAxis().get());
    QVERIFY2(!rect->axis(QCPAxis::atTop)->ticks(),
             "an option takes a part of the frame away; a plain call does not put it back");
}

void TestQCPAxisRect::aFrameReusesTheAxesThatAreThere()
{
    QCustomPlot plot;
    auto* rect = new QCPAxisRect(&plot, false);
    QVERIFY(plot.plotLayout()->addElement(1, 0,std::unique_ptr<QCPLayoutElement>(rect)));
    QCPAxis* top = rect->addAxis(QCPAxis::atTop);
    QCPAxis* bottom = rect->addAxis(QCPAxis::atBottom);
    top->setRange(5, 6);
    bottom->setRange(1, 2);

    rect->setFrame();

    QCOMPARE(rect->axes().size(), 4);
    QCOMPARE(rect->axis(QCPAxis::atTop).get(), top);
    QCOMPARE(rect->axis(QCPAxis::atBottom).get(), bottom);
    QCOMPARE(top->range(), QCPRange(1, 2));
    QCOMPARE(top->linkSource(), bottom);
}

void TestQCPAxisRect::aFrameZoomsOnce()
{
  mPlot->setInteractions(QCP::iRangeZoom);
  mPlot->resize(400, 300);
  mPlot->replot();
  mPlot->axisRect()->setFrame();
  mPlot->replot();

  const QPointF centre = rectCentre(mPlot);
  const double factor = mPlot->axisRect()->rangeZoomFactor(Qt::Horizontal);
  const QCPRange expected = zoomedBy(mPlot->xAxis, factor, centre.x());

  wheelOn(mPlot, centre);

  QVERIFY2(sameRange(mPlot->xAxis->range(), expected),
           qPrintable(QStringLiteral("source is (%1, %2)")
                          .arg(mPlot->xAxis->range().lower)
                          .arg(mPlot->xAxis->range().upper)));
  QVERIFY2(sameRange(mPlot->xAxis2->range(), mPlot->xAxis->range()),
           "the frame zoomed its two horizontal axes apart");
}

void TestQCPAxisRect::aDragOnALinkedAxisMovesItsSourceBySourcePixels()
{
    mPlot->resize(400, 300);
    mPlot->setInteractions(QCP::iRangeDrag);
    auto* linkedRect = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1,std::unique_ptr<QCPLayoutElement>(linkedRect)));
    mPlot->plotLayout()->setColumnStretchFactor(0, 2);
    mPlot->plotLayout()->setColumnStretchFactor(1, 1);
    QCPAxis* linked = linkedRect->axis(QCPAxis::atBottom);
    linked->linkTo(
        mPlot->xAxis, [](double v) { return 1.0 / v; }, [](double v) { return 1.0 / v; });
    mPlot->xAxis->setRange(1, 10);
    linkedRect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>(linked) });
    mPlot->replot();

    const double sourceWidth = mPlot->axisRect()->rect().width();
    const double linkedWidth = linkedRect->rect().width();
    QVERIFY2(linkedWidth < sourceWidth, "the linked rect is the narrower one");
    const QPointF centre = QRectF(linkedRect->rect()).center();
    // The same fraction of the data: 40 px on the half-width rect is 80 px on the source.
    const double sourceTravel = 40.0 * sourceWidth / linkedWidth;
    const QCPRange expected
        = draggedByPixels(mPlot->xAxis, centre.x(), centre.x() - sourceTravel);
    const double sizeBefore = mPlot->xAxis->range().size();

    dragOn(mPlot, centre.toPoint(), centre.toPoint() - QPoint(40, 0));

    QVERIFY2(qAbs(mPlot->xAxis->range().size() - sizeBefore) < 1e-9,
             "a drag translates the source, it does not scale it");
    QVERIFY2(sameRange(mPlot->xAxis->range(), expected),
             qPrintable(QStringLiteral("got (%1, %2), expected (%3, %4)")
                            .arg(mPlot->xAxis->range().lower)
                            .arg(mPlot->xAxis->range().upper)
                            .arg(expected.lower)
                            .arg(expected.upper)));
}

void TestQCPAxisRect::aWheelOnALinkedAxisZoomsItsSourceAroundTheSourceValue()
{
    mPlot->resize(400, 300);
    mPlot->setInteractions(QCP::iRangeZoom);
    auto* linkedRect = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1,std::unique_ptr<QCPLayoutElement>(linkedRect)));
    mPlot->plotLayout()->setColumnStretchFactor(0, 2);
    mPlot->plotLayout()->setColumnStretchFactor(1, 1);
    QCPAxis* linked = linkedRect->axis(QCPAxis::atBottom);
    linked->linkTo(
        mPlot->xAxis, [](double v) { return 1.0 / v; }, [](double v) { return 1.0 / v; });
    mPlot->xAxis->setRange(1, 10);
    linkedRect->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>(linked) });
    mPlot->replot();

    const QRect linkedArea = linkedRect->rect();
    const QPointF pos = QRectF(linkedArea).center();
    const double fraction = (pos.x() - linkedArea.left()) / double(linkedArea.width());
    const QRect sourceArea = mPlot->axisRect()->rect();
    const double sourcePixel = sourceArea.left() + fraction * sourceArea.width();
    const QCPRange expected = zoomedBy(
        mPlot->xAxis, mPlot->axisRect()->rangeZoomFactor(Qt::Horizontal), sourcePixel);

    wheelOn(mPlot, pos);

    QVERIFY2(sameRange(mPlot->xAxis->range(), expected),
             qPrintable(QStringLiteral("got (%1, %2), expected (%3, %4)")
                            .arg(mPlot->xAxis->range().lower)
                            .arg(mPlot->xAxis->range().upper)
                            .arg(expected.lower)
                            .arg(expected.upper)));
}

void TestQCPAxisRect::aLinkedScaledAxisDragMovesItsSourceLinearly()
{
    mPlot->resize(400, 300);
    mPlot->setInteractions(QCP::iRangeDrag);
    QCPAxis* linked = mPlot->axisRect()->addAxis(QCPAxis::atTop);
    // Identity functions spelled out: a link through functions keeps its own scale, so the log
    // follower of a linear source (what this test drags) exists. An identity link shares the scale.
    linked->linkTo(mPlot->xAxis, [](double v) { return v; }, [](double v) { return v; });
    mPlot->xAxis->setRange(1, 10);
    linked->setScale(QCPScale::log());
    mPlot->axisRect()->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>(linked) });
    mPlot->replot();

    const QPointF centre = rectCentre(mPlot);
    const QCPRange expected = draggedByPixels(mPlot->xAxis, centre.x(), centre.x() - 40.0);

    dragOn(mPlot, centre.toPoint(), centre.toPoint() - QPoint(40, 0));

    // The linked axis' own scale type picks its ticks; the source moves by its own linear pixels.
    QVERIFY2(sameRange(mPlot->xAxis->range(), expected),
             qPrintable(QStringLiteral("got (%1, %2), expected (%3, %4)")
                            .arg(mPlot->xAxis->range().lower)
                            .arg(mPlot->xAxis->range().upper)
                            .arg(expected.lower)
                            .arg(expected.upper)));
}

void TestQCPAxisRect::aLineWithNoOptionsKeepsTheGraphsOwnColour()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const QCPHandle<QCPGraph> plain
      = ar->line(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
  QVERIFY(plain);
  QCOMPARE(plain->component(0).pen.color(), plain->cycleColor(0));
  QCOMPARE(plain->cycleIndex(), 0);
  QCOMPARE(plain->component(0).pen.width(), 0);
  QVERIFY(plain->name().isEmpty());
}

void TestQCPAxisRect::aLineWithABlackPenDrawsBlack()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const QCPHandle<QCPGraph> black = ar->line(std::vector<double> { 0, 1 },
                                            std::vector<double> { 0, 1 },
                                            { .pen = QPen(Qt::black) });
  QVERIFY(black);
  QCOMPARE(black->component(0).pen.color(), QColor(Qt::black));
  QCOMPARE(black->component(0).pen.width(), 1);
}

void TestQCPAxisRect::lineOnSecondValueAxis()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const QCPHandle<QCPAxis> right = ar->axis(QCPAxis::atRight);
  const QCPHandle<QCPGraph> graph = ar->line(std::vector<double> { 0, 1 },
                                            std::vector<double> { 5, 7 },
                                            { .valueAxis = right });
  QVERIFY(graph);
  QCOMPARE(graph->keyAxis().get(), ar->xAxis().get());
  QCOMPARE(graph->valueAxis().get(), right.get());
}

void TestQCPAxisRect::lineOnForeignAxisRefused()
{
  QCustomPlot other;
  const QCPHandle<QCPAxis> foreign = other.axisRect()->axis(QCPAxis::atRight);
  QCPAxisRect *ar = mPlot->axisRect();
  gMisuses = 0;
  const auto previous = qcp::setMisuseHandler(recordMisuse);
  const QCPHandle<QCPGraph> graph = ar->line(std::vector<double> { 0, 1 },
                                            std::vector<double> { 0, 1 },
                                            { .valueAxis = foreign });
  qcp::setMisuseHandler(previous);
  QVERIFY2(!graph, "a line on another rect's axis was made");
  QCOMPARE(gMisuses, 1);
}

void TestQCPAxisRect::colorMapInOneCall()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const std::vector<double> x { 0, 1, 2 };
    const std::vector<double> y { 10, 20, 30, 40 };
    const std::vector<double> z = gridValues();

    const QCPHandle<QCPColorMap> map = ar->colorMap(
        x, y, z, { .gradient = QCPColorGradient::gpJet, .dataScale = QCPScale::symlog(2) });
    QVERIFY(map);

    // The data reaches the map's own storage, x-major: z[i * ySize() + j].
    const QCPDataSource2D *source = map->dataSource().get();
    QCOMPARE(source->xSize(), 3);
    QCOMPARE(source->ySize(), 4);
    QCOMPARE(source->zAt(0, 0), 0.0);
    QCOMPARE(source->zAt(0, 3), 3.0);
    QCOMPARE(source->zAt(1, 0), 10.0);
    QCOMPARE(source->zAt(2, 3), z.back());
    QCOMPARE(map->keyAxis().get(), ar->xAxis().get());

    // The options went through the map's setters, which forward to the rect's shared colour scale,
    // and the range was fitted on the data given.
    const auto scale = ar->colorScale();
    QVERIFY(scale);
    QCOMPARE(map->colorScale().get(), scale.get());
    QCOMPARE(scale->gradient(), QCPColorGradient(QCPColorGradient::gpJet));
    QCOMPARE(scale->dataScale(), QCPScale::symlog(2));
    QCOMPARE(scale->dataRange(), QCPRange(0, 23));
    QCOMPARE(map->gradient(), QCPColorGradient(QCPColorGradient::gpJet));
    QCOMPARE(map->dataScale(), QCPScale::symlog(2));
    QCOMPARE(map->dataRange(), QCPRange(0, 23));
}

void TestQCPAxisRect::colorMapFromColumns()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const std::vector<double> x { 0, 1, 2 };
    const std::vector<double> y { 10, 20, 30, 40 };
    // One column of z per x value: columns[i][j] is z at x[i], y[j].
    std::vector<std::vector<double>> columns(3, std::vector<double>(4));
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            columns[i][j] = 10.0 * i + j;

    const QCPHandle<QCPColorMap> map = ar->colorMap(x, y, columns);
    QVERIFY(map);

    // The columns flatten x-major: the same source values as the flat form.
    const QCPDataSource2D *source = map->dataSource().get();
    QCOMPARE(source->xSize(), 3);
    QCOMPARE(source->ySize(), 4);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            QCOMPARE(source->zAt(i, j), 10.0 * i + j);
}

void TestQCPAxisRect::raggedColumnsAreRefused()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const std::vector<double> y { 10, 20 };

    gMisuses = 0;
    const auto previous = qcp::setMisuseHandler(recordMisuse);
    const QCPHandle<QCPColorMap> ragged =
        ar->colorMap(std::vector<double> { 0, 1 }, y, std::vector<std::vector<double>> { { 1, 2 }, { 3 } });
    qcp::setMisuseHandler(previous);
    QVERIFY2(!ragged, "ragged columns make no map");
    QCOMPARE(gMisuses, 1); // one report says why
    QVERIFY2(gLastMisuse.contains("ragged"), gLastMisuse.constData());

    // Two whole columns for three x values: the count is what is wrong, not a column.
    gMisuses = 0;
    const auto again = qcp::setMisuseHandler(recordMisuse);
    const QCPHandle<QCPColorMap> tooFew = ar->colorMap(
        std::vector<double> { 0, 1, 2, 3 }, y,
        std::vector<std::vector<double>> { { 1, 2 }, { 3, 4 } });
    qcp::setMisuseHandler(again);
    QVERIFY2(!tooFew, "one column per x value, or no map");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(gLastMisuse.contains("one per x value"), gLastMisuse.constData());
}

void TestQCPAxisRect::colorMapTakesCellEdges()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const QCPHandle<QCPColorMap> map
        = ar->colorMap(std::vector<double> { 0, 1, 10 }, std::vector<double> { 0, 2, 5 },
                       std::vector<double> { 1, 2, 3, 4 }, { .colorBar = false });
    QVERIFY(map);
    const QCPDataSource2D *source = map->dataSource().get();
    QCOMPARE(source->xSize(), 2);
    QCOMPARE(source->ySize(), 2);
    QVERIFY(source->hasXEdges());
    QVERIFY(source->hasYEdges());
    QCOMPARE(source->xAt(0), 0.5);
    QCOMPARE(source->yAt(0, 1), 3.5);
    bool found = false;
    QCOMPARE(source->xRange(found), QCPRange(0, 10));
    found = false;
    QCOMPARE(source->yRange(found), QCPRange(0, 5));

    gMisuses = 0;
    const auto previous = qcp::setMisuseHandler(recordMisuse);
    const QCPHandle<QCPColorMap> loneCentre
        = ar->colorMap(std::vector<double> { 5 }, std::vector<double> { 0, 1 },
                       std::vector<double> { 1, 2 }, { .colorBar = false });
    qcp::setMisuseHandler(previous);
    QVERIFY2(loneCentre, "one centre alone is accepted and installed");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(gLastMisuse.contains("edge"), gLastMisuse.constData());
    QVERIFY(loneCentre->dataSource() != nullptr);
    QCOMPARE(loneCentre->dataSource()->xSize(), qsizetype(1));
}

void TestQCPAxisRect::anAmbiguousColorMapNamesBothForms()
{
    QCPAxisRect *ar = mPlot->axisRect();
    gMisuses = 0;
    const auto previous = qcp::setMisuseHandler(recordMisuse);
    const QCPHandle<QCPColorMap> ambiguous
        = ar->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                       std::vector<double> { 1, 2 }, { .colorBar = false });
    qcp::setMisuseHandler(previous);
    QVERIFY2(!ambiguous, "two readings fit and one was chosen silently");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(gLastMisuse.contains("2-D"), gLastMisuse.constData());
    QVERIFY2(gLastMisuse.contains("columns"), gLastMisuse.constData());

    const QCPHandle<QCPColorMap> xCentres
        = ar->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                       std::vector<std::vector<double>> { { 1 }, { 2 } },
                       { .colorBar = false });
    QVERIFY(xCentres);
    const QCPDataSource2D* xSource = xCentres->dataSource().get();
    QVERIFY(xSource);
    QCOMPARE(xSource->xSize(), 2);
    QVERIFY(!xSource->hasXEdges());
    QVERIFY(xSource->hasYEdges());

    const QCPHandle<QCPColorMap> xEdges
        = ar->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                       std::vector<std::vector<double>> { { 1, 2 } }, { .colorBar = false });
    QVERIFY(xEdges);
    const QCPDataSource2D* edgeSource = xEdges->dataSource().get();
    QVERIFY(edgeSource);
    QCOMPARE(edgeSource->ySize(), 2);
    QVERIFY(edgeSource->hasXEdges());
    QVERIFY(!edgeSource->hasYEdges());
}

void TestQCPAxisRect::colorMapWithoutColorBar()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const QCPHandle<QCPColorMap> map =
        ar->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                     std::vector<double> { 1, 2, 3, 4 }, { .colorBar = false });
    QVERIFY(map);

    // Joined to no colour scale, and its own range still fits the data.
    QVERIFY(!map->colorScale());
    QCOMPARE(map->dataRange(), QCPRange(1, 4));

    // The rect's bar is the one the add made; nothing uses it, so it takes no room.
    const auto scale = ar->colorScale();
    QVERIFY(scale);
    mPlot->replot();
    QVERIFY2(!scale->visible(), "the bar of an unused colour scale stays hidden");
}

void TestQCPAxisRect::colorMapFromAView()
{
    QCPAxisRect *ar = mPlot->axisRect();
    // A view goes in like a container: one pass over it fills the map's x column.
    const auto keys = std::views::iota(0, 3);
    const QCPHandle<QCPColorMap> map = ar->colorMap(keys, std::vector<double> { 10, 20, 30, 40 },
                                                     gridValues());
    QVERIFY(map);
    const QCPDataSource2D *source = map->dataSource().get();
    QCOMPARE(source->xSize(), 3);
    QCOMPARE(source->xAt(2), 2.0);
    QCOMPARE(source->zAt(2, 3), 23.0);
}

void TestQCPAxisRect::spectrogramSingleRect()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QFont font = qcp::test::referenceFont();
    font.setPixelSize(10);
    plot.setFont(font);
    for (QCPAxis *axis : plot.axisRect()->axes())
    {
        axis->setTickLabelFont(font);
        axis->setLabelFont(font);
    }
    drawSpectrogram(plot);
    plot.replot();
    QVERIFY2(waitUntilIdle(plot), "the colour map did not finish its first picture in 10 s");
    plot.replot();
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);

    QString why;
    QVERIFY2(qcp::test::matchesReference(image, QStringLiteral("test-qcpaxisrect"),
                                         QStringLiteral("spectrogram-single-rect.png"), &why),
             qPrintable(why));
}

// examples/user-code/shared-x/main.cpp, drawn as the target draws it: two panels sharing x, the
// upper one's x tick labels hidden and drawn only under the lower one.
void TestQCPAxisRect::sharedXTargetPicture()
{
    QCustomPlot plot;
    plot.resize(640, 480);
    plot.setAxisRectGrid(2, 1, { .shareX = true });
    useReferenceFont(plot);

    constexpr double pi = std::numbers::pi;
    std::vector<double> t1, y1, t2, y2;
    for (int i = 0; i <= 200; ++i)
    {
        t1.push_back(8.0 * i / 200);
        y1.push_back(std::sin(2 * pi * t1.back()));
        t2.push_back(2 + 8.0 * i / 200);
        y2.push_back(20 * std::pow(std::cos(2 * pi * t2.back()), 2) * std::exp(-0.3 * t2.back()));
    }
    auto ax1 = plot.axisRect(0, 0);
    auto ax2 = plot.axisRect(1, 0);
    const QPen blue(QColor(31, 119, 180), 1.5);
    ax1->line(t1, y1, { .pen = blue });
    ax1->yAxis()->setLabel("Signal 1");
    ax2->line(t2, y2, { .pen = blue });
    ax2->yAxis()->setLabel("Signal 2");
    ax2->xAxis()->setLabel("Time (s)");
    plot.rescaleAxes();

    plot.replot();
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(640, 480) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QString why;
    QVERIFY2(qcp::test::matchesReference(image, QStringLiteral("test-qcpaxisrect"),
                                         QStringLiteral("shared-x-target.png"), &why),
             qPrintable(why));
}

// examples/user-code/symlog/main.cpp: three panels, the symmetric log on x, on y, then on both.
void TestQCPAxisRect::symlogTargetPicture()
{
    QCustomPlot plot;
    plot.resize(640, 720);
    plot.setAxisRectGrid(3, 1);
    useReferenceFont(plot);

    std::vector<double> x, y, wave;
    for (int i = 0; i < 10000; ++i)
    {
        x.push_back(-50.0 + 0.01 * i);
        y.push_back(0.01 * i);
        wave.push_back(std::sin(x.back() / 3.0));
    }
    auto ax0 = plot.axisRect(0, 0);
    auto ax1 = plot.axisRect(1, 0);
    auto ax2 = plot.axisRect(2, 0);
    const QPen blue(QColor(31, 119, 180), 1.5);
    ax0->line(x, y, { .pen = blue });
    ax0->xAxis()->setScale(QCPScale::symlog());
    ax0->xAxis()->grid()->setSubGridVisible(true);
    ax0->yAxis()->setLabel("symlogx");
    ax1->line(y, x, { .pen = blue });
    ax1->yAxis()->setScale(QCPScale::symlog());
    ax1->yAxis()->setLabel("symlogy");
    ax1->xAxis()->grid()->setVisible(false);
    ax1->yAxis()->grid()->setVisible(false);
    ax2->line(x, wave, { .pen = blue });
    ax2->xAxis()->setScale(QCPScale::symlog());
    ax2->yAxis()->setScale(QCPScale::symlog(0.015));
    ax2->yAxis()->setLabel("symlog both");
    plot.rescaleAxes();

    plot.replot();
    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(640, 720) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QString why;
    QVERIFY2(qcp::test::matchesReference(image, QStringLiteral("test-qcpaxisrect"),
                                         QStringLiteral("symlog-target.png"), &why),
             qPrintable(why));
}

// examples/user-code/spectrogram/main.cpp: the spectrogram over the signal, sharing time. Review
// Focus 2: the column's data edges line up although only the top rect carries the colour bar, and
// the bar stays at the top row's height.
void TestQCPAxisRect::spectrogramTargetPicture()
{
    QCustomPlot plot;
    plot.resize(720, 560);
    std::vector<double> t;
    const std::vector<double> x = targetSignal(t);
    const Spectrogram s = spectrogram(x, 1024, 1 / 0.0005, 128);

    plot.setAxisRectGrid(2, 1, { .shareX = true });
    useReferenceFont(plot);
    auto spectrum = plot.axisRect(0, 0);
    auto signal = plot.axisRect(1, 0);
    spectrum->colorMap(s.time, s.frequency, s.power,
                       { .gradient = QCPColorGradient::gpViridis, .dataScale = QCPScale::log() });
    spectrum->yAxis()->setScale(QCPScale::log());
    spectrum->yAxis()->setLabel("Frequency (Hz)");
    spectrum->colorScale()->setLabel("power (1/Hz)");
    signal->line(t, x, { .pen = QPen(QColor(31, 119, 180)) });
    signal->yAxis()->setLabel("Signal");
    signal->xAxis()->setLabel("Time (s)");
    plot.rescaleAxes();
    signal->xAxis()->setRange(0, 20);
    plot.replot();
    QVERIFY2(waitUntilIdle(plot), "the colour map did not finish its first picture in 10 s");
    plot.replot();

    QCOMPARE(signal->rect().left(), spectrum->rect().left());
    QCOMPARE(signal->rect().right(), spectrum->rect().right());
    const auto scale = spectrum->colorScale();
    QVERIFY(scale);
    QVERIFY2(scale->outerRect().left() > spectrum->rect().right(),
             "the colour bar sits beside the top rect, not over it");
    QVERIFY2(scale->outerRect().bottom() < signal->rect().top(),
             "the colour bar spans the top row only");

    const QImage image
        = plot.toPixmap(QCPExportOptions { .size = QSize(720, 560) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QString why;
    QVERIFY2(qcp::test::matchesReference(image, QStringLiteral("test-qcpaxisrect"),
                                         QStringLiteral("spectrogram-target.png"), &why),
             qPrintable(why));
}

void TestQCPAxisRect::flatDataOfTheWrongSizeIsRefused()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const std::vector<double> x { 0, 1 };
    const std::vector<double> y { 10, 20 };

    // Five values for a 2 x 2 grid. The map alone would drop them with a bare warning and stay
    // empty, so the shortcut refuses the shapes and says why.
    gMisuses = 0;
    const auto previous = qcp::setMisuseHandler(recordMisuse);
    const QCPHandle<QCPColorMap> mismatched
        = ar->colorMap(x, y, std::vector<double> { 1, 2, 3, 4, 5 });
    qcp::setMisuseHandler(previous);
    QVERIFY2(!mismatched, "a z that is not one value per grid point makes no map");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(gLastMisuse.contains("one value per grid point"), gLastMisuse.constData());

    // A grid needs both axes: no x value or no y value is refused the same way.
    gMisuses = 0;
    const auto noKeysHandler = qcp::setMisuseHandler(recordMisuse);
    const QCPHandle<QCPColorMap> noKeys
        = ar->colorMap(std::vector<double> { }, y, std::vector<double> { });
    qcp::setMisuseHandler(noKeysHandler);
    QVERIFY2(!noKeys, "no x values, no grid, no map");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(gLastMisuse.contains("at least one value"), gLastMisuse.constData());

    gMisuses = 0;
    const auto noValuesHandler = qcp::setMisuseHandler(recordMisuse);
    const QCPHandle<QCPColorMap> noValues
        = ar->colorMap(x, std::vector<double> { }, std::vector<double> { });
    qcp::setMisuseHandler(noValuesHandler);
    QVERIFY2(!noValues, "no y values, no grid, no map");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(gLastMisuse.contains("at least one value"), gLastMisuse.constData());
}

void TestQCPAxisRect::columnsOfTheWrongLengthAreRefused()
{
    QCPAxisRect *ar = mPlot->axisRect();
    // Three whole columns of five for four y values: the columns agree with each other, so neither
    // the ragged check nor the count check has anything to say; the grid is the mismatch.
    const std::vector<std::vector<double>> columns(3, std::vector<double> { 1, 2, 3, 4, 5 });
    gMisuses = 0;
    const auto previous = qcp::setMisuseHandler(recordMisuse);
    const QCPHandle<QCPColorMap> map = ar->colorMap(std::vector<double> { 0, 1, 2 },
                                                    std::vector<double> { 10, 20, 30, 40 }, columns);
    qcp::setMisuseHandler(previous);
    QVERIFY2(!map, "a column needs one value per y value");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(gLastMisuse.contains("one value per y value"), gLastMisuse.constData());
}

void TestQCPAxisRect::aRemovedInsetTakesItsDataWithIt()
{
    // A rect owns what is drawn in it: an inset takes the graph on its axes and the item bound to it.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    auto graph = inset->line(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    auto item = plot.add<QCPItemRect>();
    for (const QCPItemPositionOps& position : { item->topLeft, item->bottomRight })
    {
        position->setType(QCPItemPosition::ptAxisRectRatio);
        position->setAxisRect(inset);
    }
    QCOMPARE(graph->layer()->name(), QStringLiteral("inset 1 data"));
    QCOMPARE(item->layer()->name(), QStringLiteral("inset 1 data"));

    inset.remove();
    // The rect takes its content out of the plot at once: what it held is retired with it, not
    // still listed until its own free.
    QCOMPARE(graph.state(), qcp::HandleState::GoingAway);
    QCOMPARE(item.state(), qcp::HandleState::GoingAway);
    // The rect is freed first, and what it took with it is freed by the round that frees it.
    runDeferredDeletes();
    runDeferredDeletes();
    QVERIFY2(!graph, "the inset's graph outlived it");
    QVERIFY2(!item, "the item drawn in the inset outlived it");
    gMisuses = 0;
    const auto previous = qcp::setMisuseHandler(countMisuse);
    plot.replot();
    qcp::setMisuseHandler(previous);
    QCOMPARE(gMisuses, 0);
}
void TestQCPAxisRect::shortcutsChainTheirSetters()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const std::vector<double> keys { 0, 1 };
    const auto line = ar->line(keys, std::vector<double> { 0, 1 })
                          .setBrush(QBrush(Qt::red))
                          .setName(QStringLiteral("red"));
    QVERIFY(line);
    QCOMPARE(line->brush().color(), QColor(Qt::red));
    QCOMPARE(line->name(), QStringLiteral("red"));

    const auto lower = ar->line(keys, std::vector<double> { 0, 0 });
    const auto upper = ar->line(keys, std::vector<double> { 1, 1 });
    const auto band = ar->fillBetween(lower, upper).setName(QStringLiteral("band"));
    QVERIFY(band);
    QCOMPARE(band->name(), QStringLiteral("band"));

    const auto map = ar->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                                  std::vector<double> { 0, 1, 2, 3 })
                         .setName(QStringLiteral("map"));
    QVERIFY(map);
    QCOMPARE(map->name(), QStringLiteral("map"));

    const auto label = ar->text(QCP::Data { 0.5, 0.5 }, QStringLiteral("text")).setVisible(false);
    QVERIFY(label);
    QVERIFY2(!label->visible(), "a text item chains its visibility");
}

void TestQCPAxisRect::aLinkToADeadHandleIsReported()
{
  QCPAxisRect *ar = mPlot->axisRect();
  ar->axis(QCPAxis::atRight).linkTo(ar->yAxis());
  QCOMPARE(ar->axis(QCPAxis::atRight)->linkSource(), ar->yAxis().get());

  auto dead = ar->addAxis(QCPAxis::atRight);
  ar->removeAxis(dead);
  // The axis left at once and is freed by the event loop: until then the handle is going away.
  QCOMPARE(dead.state(), qcp::HandleState::GoingAway);
  runDeferredDeletes();
  QVERIFY(!dead);
  const auto previous = qcp::setMisuseHandler(countMisuse);
  gMisuses = 0;
  ar->axis(QCPAxis::atRight).linkTo(dead);
  qcp::setMisuseHandler(previous);

  QCOMPARE(gMisuses, 1);
  QCOMPARE(ar->axis(QCPAxis::atRight)->linkSource(), ar->yAxis().get());
}

void TestQCPAxisRect::anInsetTakesItsElementToAlign()
{
  QCPAxisRect *ar = mPlot->axisRect();
  QCPLayoutInset *insets = ar->insetLayout();
  const auto legend = mPlot->legend;
  QVERIFY(insets->elementCount() > 0);
  insets->setInsetAlignment(legend, Qt::AlignBottom | Qt::AlignRight);
  QCOMPARE(insets->insetAlignment(0), Qt::AlignBottom | Qt::AlignRight);

  const auto previous = qcp::setMisuseHandler(countMisuse);
  gMisuses = 0;
  QCPLayoutInset other;
  insets->setInsetAlignment(QCPHandle<QCPLayoutElement>(&other), Qt::AlignTop);
  qcp::setMisuseHandler(previous);
  QCOMPARE(gMisuses, 1);
  QCOMPARE(insets->insetAlignment(0), Qt::AlignBottom | Qt::AlignRight);
}

void TestQCPAxisRect::aClearedTitleComesBackWhenItsElementIsWritten()
{
  QCPAxisRect *ar = mPlot->axisRect();
  QSignalSpy changed(ar, &QCPAxisRect::titleChanged);

  ar->setTitle(QStringLiteral("a"));
  const auto title = ar->titleElement();
  QVERIFY(title);
  QVERIFY2(title->visible(), "a title with text draws");
  QCOMPARE(changed.count(), 1);

  ar->setTitle(QString());
  QCOMPARE(changed.count(), 2);
  QVERIFY2(!title->visible(), "a cleared title draws nothing");

  title->setText(QStringLiteral("x"));
  QVERIFY2(title->visible(), "a title written after a clear draws again");
  QCOMPARE(ar->title(), QStringLiteral("x"));
  QCOMPARE(changed.count(), 3);

  title.remove();
  QCOMPARE(ar->title(), QString());
  ar->setTitle(QStringLiteral("y"));
  QCOMPARE(ar->title(), QStringLiteral("y"));
  QVERIFY2(ar->titleElement()->visible(), "a title set after the element went draws");
}

void TestQCPAxisRect::aTitleInALayoutIsDroppedWhenItLeaves()
{
  // The title in a cell leaves through the layout, and the rect stops naming it then, not when the
  // pending free lands.
  QCPAxisRect *ar = mPlot->axisRect();
  ar->setTitle(QStringLiteral("x"));
  auto title = ar->titleElement();
  QVERIFY(title);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPTextElement>(title.get())));

  title.remove();

  QCOMPARE(ar->title(), QString());
}

void TestQCPAxisRect::aTitleInALayoutLeavesTheRectsMarginAtOnce()
{
  // The room the title took goes with it, not with its pending free: the rect reads a title that
  // left as none, wherever it reads one.
  QCPAxisRect *ar = mPlot->axisRect();
  ar->setTitle(QStringLiteral("a title that takes room"));
  auto title = ar->titleElement();
  QVERIFY(title);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPTextElement>(title.get())));
  mPlot->replot();
  const qreal withTitle = ar->margins().top();
  QVERIFY2(withTitle > 0, "the title took no room to begin with");

  title.remove();

  mPlot->replot();
  QVERIFY2(ar->margins().top() < withTitle, "the margin the title needed went with it");

  // And it is gone for good: a title that left is never reparented to the rect again, nor joined to a
  // plot again when the rect is.
  QVERIFY(!ar->titleElement());
  auto taken = mPlot->plotLayout()->take(QCPHandle<QCPLayoutElement>(ar));
  QVERIFY(taken);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::move(taken)));
  mPlot->replot();
  QCOMPARE(ar->title(), QString());
  QVERIFY2(!ar->titleElement(), "a title that left came back with the rect");
  QVERIFY2(title.object() && title->parent() == nullptr,
           "a title that left was made a child of the rect again");
  QVERIFY2(!title->parentPlot(), "a title that left was joined to a plot again");
}

void TestQCPAxisRect::aTitleAfterAnApplicationFontChangeStaysScaled()
{
  QCPAxisRect *ar = mPlot->axisRect();
  const QFont applicationFont = QApplication::font();
  QFont other = applicationFont;
  other.setPointSizeF(applicationFont.pointSizeF() + 7);
  QApplication::setFont(other);

  ar->setTitle(QStringLiteral("title"));
  mPlot->replot();
  const qreal labelSize = ar->axis(QCPAxis::atTop)->labelFont().pointSizeF();
  const qreal titleSize = ar->titleElement()->font().pointSizeF();
  QApplication::setFont(applicationFont);

  QCOMPARE(titleSize, labelSize * 1.2);
}

void TestQCPAxisRect::aTitleWithoutATopAxisDrawsTheThemeForeground()
{
  const auto dark = QCPTheme::dark(mPlot);
  mPlot->setTheme(dark);

  QCPAxisRect *ar = mPlot->axisRect();
  ar->removeAxis(ar->axis(QCPAxis::atTop));
  ar->setTitle(QStringLiteral("title"));
  mPlot->replot();
  QCOMPARE(ar->titleElement()->textColor(), dark->foreground());

  mPlot->setTheme(nullptr);
}

void TestQCPAxisRect::aTitleElementHearsADoubleClick()
{
  QCPAxisRect *ar = mPlot->axisRect();
  ar->setTitle(QStringLiteral("click me"));
  const auto title = ar->titleElement();
  title->setSelectable(QCP::stWhole);
  mPlot->resize(400, 300);
  mPlot->replot();

  QVERIFY2(title->visible(), "the title draws");
  const QPointF centre = title->rect().center();
  QVERIFY2(centre.x() > 0 && centre.y() > 0, "the title has a place on the plot");

  QSignalSpy clicked(title.get(), &QCPTextElement::doubleClicked);
  QTest::mouseDClick(mPlot, Qt::LeftButton, Qt::NoModifier, centre.toPoint());
  QCOMPARE(clicked.count(), 1);
}

void TestQCPAxisRect::aTitleElementIsTheOneTheTitleMade()
{
  QCPAxisRect *ar = mPlot->axisRect();
  QVERIFY(!ar->titleElement());

  ar->setTitle(QStringLiteral("Hello"));
  const auto title = ar->titleElement();
  QVERIFY(title);
  QCOMPARE(title->text(), QStringLiteral("Hello"));

  QSignalSpy changed(ar, &QCPAxisRect::titleChanged);
  title->setText(QStringLiteral("Changed"));
  QCOMPARE(ar->title(), QStringLiteral("Changed"));
  QCOMPARE(changed.count(), 1);
}

void TestQCPAxisRect::aPlottableTakesItsAxesAsHandles()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const auto bottom = ar->xAxis();
    const auto left = ar->axis(QCPAxis::atLeft);
    const auto graph = ar->add<QCPGraph>(left, bottom);
    QVERIFY(graph);
    QCOMPARE(graph->keyAxis(), left.get());
    QCOMPARE(graph->valueAxis(), bottom.get());
    const auto selectable = ar->add<QCPGraph>(left, bottom).setSelectable(QCP::stSingleData);
    QCOMPARE(selectable->selectable(), QCP::stSingleData);

    const auto styled = ar->add<QCPGraph>(left, bottom)
                            .setLineStyle(QCPGraph::lsStepLeft)
                            .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCross,QCP::PixelLength { 4 }));
    QCOMPARE(styled->lineStyle(), QCPGraph::lsStepLeft);
    QCOMPARE(styled->scatterStyle().shape(), QCPScatterStyle::ssCross);
}
void TestQCPAxisRect::aBarStacksFromItsHandles()
{
    QCPAxisRect *ar = mPlot->axisRect();
    const auto lower = ar->add<QCPBars>(std::vector<double> { 0, 1 }, std::vector<double> { 1, 1 })
                           .setName(QStringLiteral("lower"))
                           .setAntialiased(false)
                           .setStackingGap(QCP::PixelLength { 1 });
    auto upper = ar->add<QCPBars>(std::vector<double> { 0, 1 }, std::vector<double> { 2, 2 })
                           .setName(QStringLiteral("upper"))
                           .setAntialiased(false)
                           .setStackingGap(QCP::PixelLength { 1 });
    QVERIFY(lower);
    QVERIFY(upper);
    QVERIFY2(!lower->antialiased(), "a bar chains its antialiasing off");
    upper.moveAbove(lower);
    QCOMPARE(upper->barBelow().get(), lower.get());
    QCOMPARE(lower->barAbove().get(), upper.get());

    auto bottom = ar->add<QCPBars>(std::vector<double> { 0, 1 }, std::vector<double> { 3, 3 })
                          .setName(QStringLiteral("bottom"));
    bottom.moveBelow(lower);
    QCOMPARE(bottom->barAbove().get(), lower.get());
    QCOMPARE(lower->barBelow().get(), bottom.get());
}

namespace
{
template <typename Axis>
concept TakesABareRenderer
    = requires(Axis& axis, QCPLabelRenderer* renderer) { axis.setLabelRenderer(renderer); };

//! Puts the default renderer back at the end of a test that replaced it.
struct DefaultRendererScope
{
    std::shared_ptr<QCPLabelRenderer> before = QCPLabelRenderer::defaultRenderer();
    ~DefaultRendererScope() { QCPLabelRenderer::setDefaultRenderer(before); }
};
}

void TestQCPAxisRect::theDefaultRendererIsNeverNull()
{
    const DefaultRendererScope scope;
    const QFont font = mPlot->font();
    const QString text = QStringLiteral("a label far too long for ten pixels");
    QVERIFY(QCPLabelRenderer::defaultRenderer()->measure(font, text).width() > 0);

    QCPLabelRenderer::setDefaultRenderer(nullptr);
    QCOMPARE(QCPLabelRenderer::defaultRenderer(), QCPLabelRenderer::plainRenderer());
    QVERIFY(QCPLabelRenderer::defaultRenderer()->measure(font, text).width() > 0);
    QVERIFY(QCPLabelRenderer::defaultRenderer()->elide(font, text, 10) != text);
}

void TestQCPAxisRect::anAxisSharesItsLabelRenderer()
{
    static_assert(!TakesABareRenderer<QCPAxis> && !TakesABareRenderer<qcp::HandleFor<QCPAxis>>);

    QCustomPlot plot;
    std::weak_ptr<CountingLabelRenderer> watched;
    {
        const auto renderer = std::make_shared<CountingLabelRenderer>();
        watched = renderer;
        plot.axisRect()->xAxis().setLabelRenderer(renderer).setLabel(QStringLiteral("time"));
        plot.yAxis->setLabelRenderer(renderer);
        QCOMPARE(plot.xAxis->labelRenderer(), renderer);
    }
    plot.replot();
    QVERIFY(!watched.expired() && watched.lock()->draws > 0);

    plot.xAxis->setLabelRenderer(nullptr);
    plot.replot();
    QVERIFY2(!watched.expired(), "the other axis still draws with it");
    plot.yAxis->setLabelRenderer(nullptr);
    plot.replot();
    QVERIFY(watched.expired());
}

namespace
{
struct TallRenderer final : QCPLabelRenderer
{
    QSize measure(const QFont&, const QString&) const override { return { 40, 90 }; }
    void draw(QCPPainter*, const QRect&, const QFont&, const QColor&, const QString&,
              int) const override { }
};
}

void TestQCPAxisRect::anAxisWithoutARendererFollowsTheDefaultOne()
{
    const DefaultRendererScope scope;
    auto axis = mPlot->xAxis;
    axis->setLabel(QStringLiteral("time"));
    QCOMPARE(axis->labelRenderer(), QCPLabelRenderer::defaultRenderer());
    using Shared = std::shared_ptr<QCPLabelRenderer>;
    QCOMPARE(axis->property("labelRenderer").value<Shared>(), nullptr);
    mPlot->replot();

    const int height = mPlot->axisRect()->height();
    const auto tall = std::make_shared<TallRenderer>();
    QCPLabelRenderer::setDefaultRenderer(tall);
    mPlot->replot();
    QCOMPARE(axis->labelRenderer(), Shared(tall));
    QVERIFY2(mPlot->axisRect()->height() < height - 40, "the margin kept the old label's size");

    const auto own = std::make_shared<CountingLabelRenderer>();
    axis->setLabelRenderer(own);
    QCOMPARE(axis->property("labelRenderer").value<Shared>(), Shared(own));
    axis->setLabelRenderer(nullptr);
    QCOMPARE(axis->labelRenderer(), Shared(tall));
}

void TestQCPAxisRect::aLayerDrawnAloneKeepsNoMarginOfTheRendererBefore()
{
    const DefaultRendererScope scope;
    mPlot->xAxis->setLabel(QStringLiteral("time"));
    mPlot->xAxis->layer()->setMode(QCPLayer::lmBuffered); // any other layer redraws the plot
    mPlot->replot();
    const int height = mPlot->axisRect()->height();
    QCPLabelRenderer::setDefaultRenderer(std::make_shared<TallRenderer>());
    mPlot->xAxis->layer()->replot();
    mPlot->replot();
    QVERIFY2(mPlot->axisRect()->height() < height - 40, "the margin kept the old label's size");
}

void TestQCPAxisRect::nullTypesetsAndPlainDrawsTheDollars()
{
#if !NEOQCP_WITH_LATEX
    QSKIP("built without LaTeX");
#endif
    auto axis = mPlot->xAxis;
    axis->setLabel(QStringLiteral("$\\frac{a}{b}$"));
    const auto labelHeight = [&]
    { return axis->labelRenderer()->measure(axis->labelFont(), axis->label()).height(); };
    axis->setLabelRenderer(QCPLabelRenderer::plainRenderer());
    const int plain = labelHeight();
    mPlot->replot();
    const int plainRect = mPlot->axisRect()->height();

    axis->setLabelRenderer(nullptr);
    mPlot->replot();
    QVERIFY(labelHeight() > plain);
    QVERIFY(mPlot->axisRect()->height() < plainRect);
}

void TestQCPAxisRect::aFontSetBeforeTheJoinStaysThroughIt()
{
  QCustomPlot plot;
  plot.setFont(QFont(QStringLiteral("Serif"), 20));
  const QFont courier(QStringLiteral("Courier"), 8);
  auto rect = std::make_unique<QCPAxisRect>(nullptr);
  QCPAxis* axis = rect->axis(QCPAxis::atBottom);
  axis->setSelectedLabelFont(courier);
  axis->setSelectedTickLabelFont(courier);

  const auto placed = plot.plotLayout()->addElement(1, 0, std::move(rect));

  QVERIFY(placed);
  QCPAxis* joined = placed.as<QCPAxisRect>()->axis(QCPAxis::atBottom);
  QCOMPARE(joined->selectedLabelFont(), courier);
  QCOMPARE(joined->selectedTickLabelFont(), courier);
  // What the caller did not set is the plot's, as for a rect made with one.
  QCOMPARE(joined->labelFont(), plot.font());
  QCOMPARE(joined->tickLabelFont(), plot.font());
}

void TestQCPAxisRect::theJoinAnnouncesTheFontsItTakes()
{
  QCustomPlot plot;
  plot.setFont(QFont(QStringLiteral("Serif"), 20));
  auto rect = std::make_unique<QCPAxisRect>(nullptr);
  QCPAxis* axis = rect->axis(QCPAxis::atBottom);
  QSignalSpy label(axis, &QCPAxis::labelFontChanged);
  QSignalSpy ticks(axis, &QCPAxis::tickLabelFontChanged);
  QSignalSpy selectedLabel(axis, &QCPAxis::selectedLabelFontChanged);
  QSignalSpy selectedTicks(axis, &QCPAxis::selectedTickLabelFontChanged);

  QVERIFY(plot.plotLayout()->addElement(1, 0, std::move(rect)));

  QCOMPARE(label.count(), 1);
  QCOMPARE(label.at(0).at(0).value<QFont>(), plot.font());
  QCOMPARE(ticks.count(), 1);
  QCOMPARE(ticks.at(0).at(0).value<QFont>(), plot.font());
  QCOMPARE(selectedLabel.count(), 1);
  QCOMPARE(selectedLabel.at(0).at(0).value<QFont>(), QCP::boldFont(plot.font()));
  QCOMPARE(selectedTicks.count(), 1);
  QCOMPARE(selectedTicks.at(0).at(0).value<QFont>(), QCP::boldFont(plot.font()));
}

// The title and the colour scale of a rect that joins a plot go where a rect keeps them, not on the
// plot's current layer: a join assigns that layer before the rect can say otherwise.
void TestQCPAxisRect::aJoinedRectKeepsItsTitleAndScaleOffTheCurrentLayer()
{
  QCustomPlot first;
  QCustomPlot second;
  auto rect = std::make_unique<QCPAxisRect>(&first);
  QCPAxisRect* shared = rect.get();
  QVERIFY(first.plotLayout()->addElement(1, 0, std::move(rect)));
  shared->setTitle(QStringLiteral("Joined"));
  const auto scale = shared->colorScale();
  QVERIFY(scale);
  QVERIFY(second.currentLayer()->name() != QStringLiteral("axes"));

  std::unique_ptr<QCPLayoutElement> taken
      = first.plotLayout()->take(QCPHandle<QCPLayoutElement>(shared));
  QVERIFY(taken);
  QVERIFY(second.plotLayout()->addElement(1, 0, std::move(taken)));

  QCOMPARE(shared->titleElement()->layer(), second.layer(QStringLiteral("axes")));
  QCOMPARE(scale->layer(), second.layer(QStringLiteral("axes")));
}

// An inset's title belongs on its own axes layer, above the data it covers: taken out and put back,
// which remakes the inset's layers, it goes there again.
void TestQCPAxisRect::aReturningInsetPutsItsTitleBackOnItsOwnAxesLayer()
{
  QCustomPlot plot;
  const auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.6, 0.1}, QCP::AxisRatio{0.95, 0.44999999999999996});
  QVERIFY(inset);
  inset->setTitle(QStringLiteral("Inset"));
  QVERIFY(inset->titleElement()->layer());
  QVERIFY(inset->titleElement()->layer()->name().startsWith(QStringLiteral("inset ")));

  std::unique_ptr<QCPLayoutElement> taken
      = plot.axisRect()->insetLayout()->take(QCPHandle<QCPLayoutElement>(inset.get()));
  QVERIFY(taken);
  QVERIFY(plot.axisRect()->insetLayout()->addElement(std::move(taken), QRectF(0.6, 0.1, 0.35, 0.35)));

  QVERIFY2(inset->titleElement()->layer(), "the returning inset's title has no layer");
  // Exactly this inset's own axes layer, the one its axes draw on: another inset's layer is not it.
  QCOMPARE(inset->titleElement()->layer().get(), inset->axis(QCPAxis::atBottom)->layer().get());
  // And by name: a back or data layer also starts with "inset ".
  const QString titleLayer = inset->titleElement()->layer()->name();
  QVERIFY2(titleLayer.startsWith(QStringLiteral("inset "))
               && titleLayer.endsWith(QStringLiteral(" axes")),
           qPrintable(QStringLiteral("the returning inset's title is on \"%1\", not an "
                                     "\"inset N axes\" layer")
                          .arg(titleLayer)));
}

void TestQCPAxisRect::twinAxesHaveTheirOwnRange()
{
  const auto rect = mPlot->axisRect();
  const std::vector<double> x { 0, 1 };
  rect->line(x, std::vector<double> { 0, 1 });
  const auto pressure = rect->twinY();
  QVERIFY(pressure == mPlot->yAxis2);
  QVERIFY(pressure->visible());
  QVERIFY(!pressure->grid()->visible());
  rect->line(x, std::vector<double> { 1000, 1020 }, { .valueAxis = pressure });
  mPlot->replot();
  QVERIFY(pressure->range().lower > 990 && mPlot->yAxis->range().upper < 2);
  const auto humidity = rect->twinY();
  QVERIFY(humidity && humidity != pressure);
  QCOMPARE(rect->axisCount(QCPAxis::atRight), 2);
  QVERIFY(rect->twinX() == mPlot->xAxis2);
}

void TestQCPAxisRect::aTwinIsNotALinkedAxisOfTheFrame()
{
  const auto rect = mPlot->axisRect();
  rect->setFrame({});
  mPlot->yAxis2->setVisible(false);
  const auto twin = rect->twinY();
  QVERIFY(twin && twin != mPlot->yAxis2);
  QVERIFY(twin->tickLabels());
  mPlot->yAxis->setRange(0, 1);
  twin->setRange(10, 20);
  QCOMPARE(mPlot->yAxis->range(), QCPRange(0, 1));
  QCOMPARE(twin->range(), QCPRange(10, 20));

  twin->setVisible(false); // free again, although it is not the first of its side
  QVERIFY(rect->twinY() == twin);
}

void TestQCPAxisRect::anAxisIsStyledInOneChain()
{
  auto axis = mPlot->axisRect()->twinY();
  axis.setLabel(QStringLiteral("p")).setLabelColor(Qt::red).setTickPen(QPen(Qt::blue)).setNumberPrecision(3)
      .setTickLabelSide(QCPAxis::lsInside).setRangeLower(1).setMouseTransparent(true).rescale();
  QCOMPARE(axis->labelColor(), QColor(Qt::red));
  QCOMPARE(axis->tickPen().color(), QColor(Qt::blue));
  QCOMPARE(axis->numberPrecision(), 3);
  QCOMPARE(axis->tickLabelSide(), QCPAxis::lsInside);
  QVERIFY(axis->mouseTransparent());
}

void TestQCPAxisRect::aSelectedLabelDoesNotMoveTheFrame()
{
  // The margin is measured with the fonts of an axis that is not selected, whenever it is measured.
  mPlot->setGeometry(0, 0, 400, 300);
  QFont large = mPlot->font();
  large.setPointSize(40);
  mPlot->xAxis->setSelectableParts(QCPAxis::spAxis | QCPAxis::spTickLabels | QCPAxis::spAxisLabel);
  mPlot->xAxis->setSelectedLabelFont(large);
  mPlot->xAxis->setLabel(QStringLiteral("time"));
  mPlot->replot();
  const QRect frame = mPlot->axisRect()->rect();

  mPlot->xAxis->setSelectedParts(QCPAxis::spAxisLabel);
  mPlot->xAxis->setLabel(QStringLiteral("mite")); // measures the margin again
  mPlot->replot();
  QCOMPARE(mPlot->axisRect()->rect(), frame);
}

void TestQCPAxisRect::aPlottableLeavingAnInsetTakesItsOwnLayer()
{
    // Off an inset, a plottable goes back to its own default layer, "maps" for a colour map and
    // "main" for a graph, whatever the current layer is then.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPAxisRect* parent = plot.axisRect().get();
    auto inset = parent->addInset(QCP::AxisRatio{0.25, 0.25}, QCP::AxisRatio{0.75, 0.75});
    auto graph = parent->line(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    auto map = parent->add<QCPColorMap>();
    QCOMPARE(map->layer()->name(), QStringLiteral("maps"));
    qcp::ops::setAxisRect(*graph, inset);
    qcp::ops::setAxisRect(*map, inset);
    QCOMPARE(graph->layer()->name(), QStringLiteral("inset 1 data"));
    QCOMPARE(map->layer()->name(), QStringLiteral("inset 1 maps"));

    plot.addLayer(QStringLiteral("mine"));
    plot.setCurrentLayer(QStringLiteral("mine"));
    qcp::ops::setAxisRect(*graph, QCPHandle<QCPAxisRect>(parent));
    qcp::ops::setAxisRect(*map, QCPHandle<QCPAxisRect>(parent));
    QCOMPARE(graph->layer()->name(), QStringLiteral("main"));
    QCOMPARE(map->layer()->name(), QStringLiteral("maps"));

    // A graph the user put on "maps" chose that layer: a move onto the inset leaves it there.
    graph->setLayer(QStringLiteral("maps"));
    qcp::ops::setAxisRect(*graph, inset);
    QCOMPARE(graph->layer()->name(), QStringLiteral("maps"));
}

void TestQCPAxisRect::aMapInAnInsetGoesUnderTheLinesAddedBeforeIt()
{
    // One data layer for both would draw them in creation order: the map covered the line.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.2, 0.2}, QCP::AxisRatio{0.8, 0.8});
    auto graph = inset->line(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    auto map = inset->add<QCPColorMap>();
    QCOMPARE(map->layer()->name(), QStringLiteral("inset 1 maps"));
    QCOMPARE(graph->layer()->name(), QStringLiteral("inset 1 data"));
    QVERIFY(map->layer()->index() < graph->layer()->index());
    QVERIFY(map->layer()->index() > inset->layer()->index());

    // Without that layer the map goes on the inset's data layer, still above its background.
    plot.removeLayer(plot.layer(QStringLiteral("inset 1 maps")));
    QCOMPARE(inset->add<QCPColorMap>()->layer()->name(), QStringLiteral("inset 1 data"));
}

void TestQCPAxisRect::aRemovedInsetHandsAMapBackToTheMapsLayer()
{
    // A map of the parent's, put on the inset's layers by name: the layers it named go with the inset.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.2, 0.2}, QCP::AxisRatio{0.8, 0.8});
    auto onMaps = plot.axisRect()->add<QCPColorMap>();
    auto onData = plot.axisRect()->add<QCPColorMap>();
    onMaps->setLayer(QStringLiteral("inset 1 maps"));
    onData->setLayer(QStringLiteral("inset 1 data"));
    inset.remove();
    QCOMPARE(onMaps->layer()->name(), QStringLiteral("maps"));
    QCOMPARE(onData->layer()->name(), QStringLiteral("maps"));
}
