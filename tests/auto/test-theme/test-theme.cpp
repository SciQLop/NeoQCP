#include "test-theme.h"
#include <chrono>
#include "misuse-recorder.h"

#include <QMetaProperty>
#include <functional>

void TestTheme::lightFactoryDefaults()
{
    const auto theme = QCPTheme::light(mPlot);
    QCOMPARE(theme->background(), QColor(Qt::white));
    QCOMPARE(theme->foreground(), QColor(Qt::black));
    QCOMPARE(theme->grid(), QColor(200, 200, 200));
    QCOMPARE(theme->subGrid(), QColor(220, 220, 220));
    QCOMPARE(theme->selection(), QColor(Qt::blue));
    QCOMPARE(theme->legendBackground(), QColor(Qt::white));
    QCOMPARE(theme->legendBorder(), QColor(Qt::black));
}

// The handle cannot own the theme, so the factory refuses a missing owner instead of handing out
// an object nobody would ever delete.
void TestTheme::aThemeFactoryNeedsAnOwner()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    const auto light = QCPTheme::light(nullptr);
    const auto dark = QCPTheme::dark(nullptr);
    qcp::setMisuseHandler(nullptr);

    QVERIFY2(!light, "the light factory refuses a theme with no owner");
    QVERIFY2(!dark, "the dark factory refuses a theme with no owner");
    QCOMPARE(test_misuse::calls.size(), 2);
}

void TestTheme::createGivesAnOwnedHandle()
{
    auto owner = std::make_unique<QObject>();
    const auto theme = QCPTheme::create(owner.get());
    QVERIFY(theme);
    QCOMPARE(theme->parent(), owner.get());
    QCOMPARE(theme->background(), QColor(Qt::white));
    QCOMPARE(theme->foreground(), QColor(Qt::black));

    owner.reset();
    QVERIFY(!theme);
}

void TestTheme::darkFactoryColors()
{
    const auto theme = QCPTheme::dark(mPlot);
    QCOMPARE(theme->background(), QColor("#1e1e1e"));
    QCOMPARE(theme->foreground(), QColor("#e0e0e0"));
    QCOMPARE(theme->grid(), QColor("#3a3a3a"));
    QCOMPARE(theme->subGrid(), QColor("#2a2a2a"));
    QCOMPARE(theme->selection(), QColor("#4a9eff"));
    QCOMPARE(theme->legendBackground(), QColor("#2a2a2a"));
    QCOMPARE(theme->legendBorder(), QColor("#555555"));
}

void TestTheme::changedSignalEmitted()
{
    QCPTheme theme;
    QSignalSpy spy(&theme, &QCPTheme::changed);
    theme.setBackground(Qt::red);
    QCOMPARE(spy.count(), 1);
    theme.setForeground(Qt::green);
    QCOMPARE(spy.count(), 2);
}

void TestTheme::init()
{
    mPlot = new QCustomPlot(nullptr);
    mPlot->show();
}

void TestTheme::cleanup()
{
    delete mPlot;
}

void TestTheme::applyThemePropagatesBackground()
{
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    QCOMPARE(mPlot->backgroundBrush().color(), QColor("#1e1e1e"));
}

void TestTheme::applyThemePropagatesAxisColors()
{
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    QCPAxis* axis = mPlot->xAxis;
    QCOMPARE(axis->basePen().color(), QColor("#e0e0e0"));
    QCOMPARE(axis->tickPen().color(), QColor("#e0e0e0"));
    QCOMPARE(axis->subTickPen().color(), QColor("#e0e0e0"));
    QCOMPARE(axis->labelColor(), QColor("#e0e0e0"));
    QCOMPARE(axis->tickLabelColor(), QColor("#e0e0e0"));
}

void TestTheme::applyThemePropagatesGridColors()
{
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    QCPGrid* grid = mPlot->xAxis->grid();
    QCOMPARE(grid->pen().color(), QColor("#3a3a3a"));
    QCOMPARE(grid->subGridPen().color(), QColor("#2a2a2a"));
    QCOMPARE(grid->zeroLinePen().color(), QColor("#3a3a3a"));
}

void TestTheme::applyThemePropagatesLegendColors()
{
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    QCOMPARE(mPlot->legend->brush().color(), QColor("#2a2a2a"));
    QCOMPARE(mPlot->legend->borderPen().color(), QColor("#555555"));
    QCOMPARE(mPlot->legend->textColor(), QColor("#e0e0e0"));
}

void TestTheme::applyThemePropagatesTextElementColor()
{
    auto* title = new QCPTextElement(mPlot, "Test Title");
    mPlot->plotLayout()->insertRow(0);
    QVERIFY(mPlot->plotLayout()->addElement(0, 0, std::unique_ptr<QCPTextElement>(title)));
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    QCOMPARE(title->textColor(), QColor("#e0e0e0"));
    QCOMPARE(title->selectedTextColor(), QColor("#4a9eff"));
}

void TestTheme::applyThemePreservesPenStyle()
{
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    QCOMPARE(mPlot->xAxis->grid()->pen().style(), Qt::DotLine);
    QCOMPARE(mPlot->xAxis->basePen().capStyle(), Qt::SquareCap);
}

void TestTheme::perElementOverrideAfterTheme()
{
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    mPlot->xAxis->setLabelColor(Qt::yellow);
    QCOMPARE(mPlot->xAxis->labelColor(), QColor(Qt::yellow));
    QCOMPARE(mPlot->xAxis->basePen().color(), QColor("#e0e0e0"));
}

void TestTheme::themeSharing()
{
    auto* plot2 = new QCustomPlot(nullptr);
    plot2->show();
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    plot2->setTheme(theme);

    QCOMPARE(mPlot->backgroundBrush().color(), QColor("#1e1e1e"));
    QCOMPARE(plot2->backgroundBrush().color(), QColor("#1e1e1e"));

    theme->setBackground(Qt::red);
    QCoreApplication::processEvents();

    QCOMPARE(mPlot->backgroundBrush().color(), QColor(Qt::red));
    QCOMPARE(plot2->backgroundBrush().color(), QColor(Qt::red));

    mPlot->setTheme(nullptr);
    plot2->setTheme(nullptr);
    delete plot2;
}

void TestTheme::setThemeNull_revertsToOwned()
{
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    QCOMPARE(mPlot->backgroundBrush().color(), QColor("#1e1e1e"));

    mPlot->setTheme(nullptr);
    QCOMPARE(mPlot->theme()->background(), QColor(Qt::white));

}

void TestTheme::qssProxyProperties()
{
    mPlot->setProperty("themeBackground", QColor("#1e1e1e"));
    mPlot->setProperty("themeForeground", QColor("#e0e0e0"));
    QCoreApplication::processEvents();

    QCOMPARE(mPlot->backgroundBrush().color(), QColor("#1e1e1e"));
    QCOMPARE(mPlot->xAxis->basePen().color(), QColor("#e0e0e0"));
}

void TestTheme::themeShortcutOnSharedThemeCopiesOwn()
{
    const auto shared = QCPTheme::dark(mPlot);
    shared->setColorCycle(QList<QColor>{ QColor(Qt::red), QColor(Qt::green) });
    shared->setTooltipBackground(QColor(1, 2, 3));
    shared->setTooltipBorder(QColor(4, 5, 6));
    shared->setTooltipText(QColor(7, 8, 9));
    shared->setTooltipCornerRadius(QCP::PixelLength { 9.0 });
    shared->setCrosshairColor(QColor(10, 11, 12));
    shared->setBusyIndicatorSymbol(QStringLiteral("*"));
    shared->setBusyFadeAlpha(0.7);
    shared->setBusyShowDelay(std::chrono::milliseconds { 123 });
    shared->setBusyHideDelay(std::chrono::milliseconds { 456 });

    auto* other = new QCustomPlot(nullptr);
    other->show();
    mPlot->setTheme(shared);
    other->setTheme(shared);

    const QColor sharedForeground = shared->foreground();
    int themeChanges = 0;
    connect(mPlot, &QCustomPlot::themeChanged, mPlot, [&themeChanges] { ++themeChanges; });
    QSignalSpy sharedChanges(shared, &QCPTheme::changed);

    mPlot->setProperty("themeForeground", QColor(Qt::magenta));

    QCOMPARE(themeChanges, 1);
    QCOMPARE(sharedChanges.count(), 0);
    QCOMPARE(shared->foreground(), sharedForeground);
    QCOMPARE(other->theme()->foreground(), sharedForeground);
    QCOMPARE(other->themeForeground(), sharedForeground);

    const auto own = mPlot->theme();
    QVERIFY(own != shared);
    QCOMPARE(own->foreground(), QColor(Qt::magenta));
    const QMetaObject* const metaObject = shared->metaObject();
    for (int i = 0; i < metaObject->propertyCount(); ++i)
    {
        const QMetaProperty property = metaObject->property(i);
        if (!property.isReadable() || !property.isWritable() || !property.isStored())
            continue;
        const QVariant sharedValue = property.read(shared.get());
        QCOMPARE(property.read(own.get()), property.name() == QByteArrayLiteral("foreground")
                                              ? QVariant(QColor(Qt::magenta))
                                              : sharedValue);
        QCOMPARE(property.read(other->theme().get()), sharedValue);
    }

    delete other;
}

void TestTheme::coalescing()
{
    int replotCount = 0;
    connect(mPlot, &QCustomPlot::afterReplot, [&replotCount]() { ++replotCount; });

    const auto theme = mPlot->theme();
    theme->setBackground(Qt::red);
    theme->setForeground(Qt::green);
    theme->setGrid(Qt::blue);
    QCOMPARE(replotCount, 0);

    // Two processEvents() calls needed: the first processes the coalesced
    // theme timer (which calls applyTheme → requestReplot()),
    // the second processes the queued replot timer.
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    QCOMPARE(replotCount, 1);
}

void TestTheme::applyThemePropagatesColorScaleAxis()
{
    auto* colorScale = new QCPColorScale(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(colorScale)));
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);

    QCOMPARE(colorScale->axis()->basePen().color(), QColor("#e0e0e0"));
    QCOMPARE(colorScale->axis()->labelColor(), QColor("#e0e0e0"));
    QCOMPARE(colorScale->axis()->tickLabelColor(), QColor("#e0e0e0"));

}

// The rect's own scale sits outside the layout tree, and a rect may make it after the theme was
// applied: both must come out themed.
void TestTheme::applyThemeReachesTheRectsOwnScale()
{
    auto* map = mPlot->add<QCPColorMap>().get();
    Q_UNUSED(map);
    auto scale = mPlot->axisRect()->colorScale();
    QVERIFY(scale);
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    QCOMPARE(scale->axis()->tickLabelColor(), QColor("#e0e0e0"));

    auto* other = new QCustomPlot;
    other->setTheme(theme);
    auto* otherMap = other->add<QCPColorMap>().get();
    Q_UNUSED(otherMap);
    auto otherScale = other->axisRect()->colorScale();
    QVERIFY(otherScale);
    QCOMPARE(otherScale->axis()->tickLabelColor(), QColor("#e0e0e0"));
    delete other;

}

void TestTheme::busyIndicatorDefaults()
{
    QCPTheme theme;
    QCOMPARE(theme.busyIndicatorSymbol(), QStringLiteral("⟳"));
    QCOMPARE(theme.busyFadeAlpha(), 0.3);
    QCOMPARE(theme.busyShowDelay(), std::chrono::milliseconds(500));
    QCOMPARE(theme.busyHideDelay(), std::chrono::milliseconds(500));
}

void TestTheme::busyIndicatorLightFactory()
{
    const auto theme = QCPTheme::light(mPlot);
    QCOMPARE(theme->busyIndicatorSymbol(), QStringLiteral("⟳"));
    QCOMPARE(theme->busyFadeAlpha(), 0.3);
    QCOMPARE(theme->busyShowDelay(), std::chrono::milliseconds(500));
    QCOMPARE(theme->busyHideDelay(), std::chrono::milliseconds(500));
}

namespace
{
//! Sets its colour in its constructor, as a user item does: the theme leaves it alone.
class RedTextItem : public QCPItemText
{
public:
    RedTextItem() { setColor(Qt::red); }
};
} // namespace

// What a caller set before the add wins: the theme fills only the colours never set.
void TestTheme::itemColorsGivenBeforeTheAdd()
{
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);

    auto given = std::make_unique<QCPItemText>();
    given->setColor(Qt::red);
    given->setSelectedColor(Qt::green);
    const auto kept = mPlot->add(std::move(given));
    QVERIFY(kept);
    QCOMPARE(kept->color(), QColor(Qt::red));
    QCOMPARE(kept->selectedColor(), QColor(Qt::green));

    const auto fromConstructor = mPlot->add(std::make_unique<RedTextItem>());
    QVERIFY(fromConstructor);
    QCOMPARE(fromConstructor->color(), QColor(Qt::red));

    const auto themed = mPlot->add(std::make_unique<QCPItemText>());
    QVERIFY(themed);
    QCOMPARE(themed->color(), theme->foreground());
    QCOMPARE(themed->selectedColor(), theme->selection());

    const auto annotation = mPlot->axisRect()->text(QCP::Pixels { 10, 10 }, QStringLiteral("t"));
    QVERIFY(annotation);
    QCOMPARE(annotation->color(), theme->foreground());
}

namespace
{
QRect pixelBox(const QCPItemText& item)
{
    return QRectF(item.topLeft->pixelPosition(), item.bottomRight->pixelPosition())
        .toRect()
        .adjusted(-2, -2, 2, 2);
}

int luminance(const QColor& colour)
{
    return (colour.red() + colour.green() + colour.blue()) / 3;
}

bool holdsColour(const QImage& image, const QRect& box, const QColor& colour)
{
    const QRect area = box.intersected(image.rect());
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
        {
            const QColor pixel = image.pixelColor(x, y);
            if (qAbs(pixel.red() - colour.red()) <= 20
                && qAbs(pixel.green() - colour.green()) <= 20
                && qAbs(pixel.blue() - colour.blue()) <= 20)
                return true;
        }
    return false;
}

int brightest(const QImage& image, const QRect& box)
{
    const QRect area = box.intersected(image.rect());
    int bright = 0;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            bright = qMax(bright, luminance(image.pixelColor(x, y)));
    return bright;
}

int darkest(const QImage& image, const QRect& box)
{
    const QRect area = box.intersected(image.rect());
    int dark = 255;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            dark = qMin(dark, luminance(image.pixelColor(x, y)));
    return dark;
}
} // namespace

void TestTheme::textColourSurvivesSetTheme()
{
    auto text = mPlot->axisRect()->text(QCP::Pixels { 10, 10 }, QStringLiteral("t"));
    text->setColor(Qt::red);
    const auto dark = QCPTheme::dark(mPlot);
    const auto light = QCPTheme::light(mPlot);
    mPlot->setTheme(dark);
    QCOMPARE(text->color(), QColor(Qt::red));
    mPlot->setTheme(light);
    QCOMPARE(text->color(), QColor(Qt::red));
    mPlot->setTheme(nullptr);
}

void TestTheme::unsetTextColourFollowsTheTheme()
{
    auto text = mPlot->axisRect()->text(QCP::Pixels { 10, 10 }, QStringLiteral("t"));
    const auto dark = QCPTheme::dark(mPlot);
    const auto light = QCPTheme::light(mPlot);
    mPlot->setTheme(dark);
    QCOMPARE(text->color(), dark->foreground());
    QCOMPARE(text->selectedColor(), dark->selection());
    mPlot->setTheme(light);
    QCOMPARE(text->color(), light->foreground());
    mPlot->setTheme(nullptr);
}

void TestTheme::textColourOffAPlot()
{
    QCPItemText text;
    QCOMPARE(text.color(), QColor(Qt::black));
    QCOMPARE(text.selectedColor(), QColor(Qt::blue));
}

void TestTheme::aTextColourReachesThePicture()
{
    for (const auto& axis : mPlot->axisRect()->axes())
        axis->setVisible(false);

    auto red = mPlot->axisRect()->text(QCP::Pixels { 110, 70 }, QStringLiteral("R"));
    auto unset = mPlot->axisRect()->text(QCP::Pixels { 110, 130 }, QStringLiteral("U"));
    QFont large;
    large.setPointSize(24);
    large.setBold(true);
    red->setFont(large);
    unset->setFont(large);
    red->setColor(Qt::red);

    const auto dark = QCPTheme::dark(mPlot);
    const auto light = QCPTheme::light(mPlot);
    mPlot->setTheme(dark);
    const QImage darkShot = mPlot->toPixmap(QCPExportOptions { .size = QSize(240, 200) }).toImage();
    QVERIFY2(holdsColour(darkShot, pixelBox(*red), QColor(Qt::red)),
             "a text given red draws red on a dark theme");
    QVERIFY2(holdsColour(darkShot, pixelBox(*unset), dark->foreground()),
             "a text given no colour draws the dark foreground");
    QVERIFY2(brightest(darkShot, pixelBox(*unset)) > 190,
             "no dark ink inside it: it did not keep the light theme's colour");

    mPlot->setTheme(light);
    const QImage lightShot = mPlot->toPixmap(QCPExportOptions { .size = QSize(240, 200) }).toImage();
    QVERIFY2(holdsColour(lightShot, pixelBox(*red), QColor(Qt::red)),
             "a text given red keeps it on a light theme");
    QVERIFY2(holdsColour(lightShot, pixelBox(*unset), light->foreground()),
             "a text given no colour draws the light foreground");
    QVERIFY2(darkest(lightShot, pixelBox(*unset)) < 60,
             "no light ink inside it: it did not keep the dark theme's colour");
    mPlot->setTheme(nullptr);
}

void TestTheme::aRichTextFollowsTheColour()
{
    for (const auto& axis : mPlot->axisRect()->axes())
        axis->setVisible(false);

    QFont large;
    large.setPointSize(24);
    large.setBold(true);

    auto unset = mPlot->add<QCPItemRichText>();
    unset->setHtml("<b>U</b>");
    unset->setFont(large);
    unset->position->set(QCP::Data { 1, 4 });

    auto red = mPlot->add<QCPItemRichText>();
    red->setHtml("<b>R</b>");
    red->setFont(large);
    red->setColor(Qt::red);
    red->position->set(QCP::Data { 1, 1 });

    const QRect topHalf(0, 0, 240, 100), bottomHalf(0, 100, 240, 100);
    const auto dark = QCPTheme::dark(mPlot);
    const auto light = QCPTheme::light(mPlot);
    mPlot->setTheme(dark);
    const QImage darkShot = mPlot->toPixmap(QCPExportOptions { .size = QSize(240, 200) }).toImage();
    QVERIFY2(holdsColour(darkShot, topHalf, dark->foreground()),
             "html given no colour draws the theme foreground");
    QVERIFY2(holdsColour(darkShot, bottomHalf, QColor(Qt::red)), "html given red draws red");

    mPlot->setTheme(light);
    const QImage lightShot = mPlot->toPixmap(QCPExportOptions { .size = QSize(240, 200) }).toImage();
    QVERIFY2(holdsColour(lightShot, topHalf, light->foreground()),
             "html follows the light theme too");
    mPlot->setTheme(nullptr);
}

void TestTheme::anInvalidTextColourFollowsTheThemeAgain()
{
    auto text = mPlot->axisRect()->text(QCP::Pixels { 10, 10 }, QStringLiteral("t"));
    const auto dark = QCPTheme::dark(mPlot);
    mPlot->setTheme(dark);

    text->setColor(Qt::red);
    QCOMPARE(text->color(), QColor(Qt::red));
    text->setColor(QColor());
    QCOMPARE(text->color(), dark->foreground());

    text->setSelectedColor(Qt::red);
    QCOMPARE(text->selectedColor(), QColor(Qt::red));
    text->setSelectedColor(QColor());
    QCOMPARE(text->selectedColor(), dark->selection());

    QSignalSpy colorSpy(text.get(), &QCPItemText::colorChanged);
    QSignalSpy selectedSpy(text.get(), &QCPItemText::selectedColorChanged);
    text->setColor(QColor());
    text->setSelectedColor(QColor());
    text->setColor(dark->foreground());
    text->setColor(QColor());
    QCOMPARE(colorSpy.count(), 0);
    QCOMPARE(selectedSpy.count(), 0);

    mPlot->setTheme(nullptr);
}

void TestTheme::aColourGivenOffAPlotIsKeptWhenPlaced()
{
    const auto dark = QCPTheme::dark(mPlot);
    const auto light = QCPTheme::light(mPlot);
    mPlot->setTheme(dark);

    auto text = std::make_unique<QCPItemText>();
    text->setColor(Qt::black);
    text->setSelectedColor(Qt::blue);
    const auto placed = mPlot->add(std::move(text));
    QVERIFY(placed);
    QCOMPARE(placed->color(), QColor(Qt::black));
    QCOMPARE(placed->selectedColor(), QColor(Qt::blue));

    mPlot->setTheme(light);
    QCOMPARE(placed->color(), QColor(Qt::black));
    QCOMPARE(placed->selectedColor(), QColor(Qt::blue));
    mPlot->setTheme(nullptr);
}

void TestTheme::aColourEqualToTheThemeIsKeptAcrossASwitch()
{
    const auto dark = QCPTheme::dark(mPlot);
    const auto light = QCPTheme::light(mPlot);
    mPlot->setTheme(dark);
    const auto text = mPlot->axisRect()->text(QCP::Pixels { 10, 10 }, QStringLiteral("t"));
    text->setColor(dark->foreground());
    text->setSelectedColor(dark->selection());

    mPlot->setTheme(light);
    QCOMPARE(text->color(), dark->foreground());
    QCOMPARE(text->selectedColor(), dark->selection());
    mPlot->setTheme(nullptr);
}

void TestTheme::aDeletedThemeLeavesBlackText()
{
    const auto dark = QCPTheme::dark(mPlot);
    mPlot->setTheme(dark);
    const auto text = mPlot->axisRect()->text(QCP::Pixels { 10, 10 }, QStringLiteral("t"));
    delete dark.get();

    QCOMPARE(text->color(), QColor(Qt::black));
    QCOMPARE(text->selectedColor(), QColor(Qt::blue));
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 150) }).isNull());
}

namespace
{
struct Colour
{
    const char* property;
    const char* role;
};

struct Part
{
    const char* name;
    std::function<QCPLayerable*(QCustomPlot&)> make;
    QList<Colour> colours;
    bool movable = true;
};

const QList<Colour> axisColours {
    { "basePen", "foreground" },          { "tickPen", "foreground" },
    { "subTickPen", "foreground" },       { "labelColor", "foreground" },
    { "tickLabelColor", "foreground" },   { "selectedBasePen", "selection" },
    { "selectedTickPen", "selection" },   { "selectedSubTickPen", "selection" },
    { "selectedLabelColor", "selection" }, { "selectedTickLabelColor", "selection" },
};
const QList<Colour> gridColours {
    { "pen", "grid" }, { "subGridPen", "subGrid" }, { "zeroLinePen", "grid" }
};
const QList<Colour> legendColours {
    { "borderPen", "legendBorder" },      { "brush", "legendBackground" },
    { "textColor", "foreground" },        { "selectedBorderPen", "selection" },
    { "selectedBrush", "legendBackground" }, { "selectedTextColor", "selection" },
    { "selectedIconBorderPen", "selection" },
};
const QList<Colour> textColours {
    { "textColor", "foreground" }, { "selectedTextColor", "selection" }
};
const QList<Colour> itemColours { { "pen", "foreground" }, { "selectedPen", "selection" } };

const QList<Colour> borderColours { { "borderPen", "foreground" },
                                    { "selectedBorderPen", "selection" } };

template <class T>
QCPLayerable* added(QCustomPlot& plot)
{
    return plot.add<T>().get();
}

template <class T>
T* inTheLayout(QCustomPlot& plot, std::unique_ptr<T> element)
{
    T* const raw = element.get();
    return plot.plotLayout()->addElement(1, 0, std::move(element)) ? raw : nullptr;
}

QCPPolarArea* polarArea(QCustomPlot& plot)
{
    return inTheLayout(plot, std::make_unique<QCPPolarArea>(&plot));
}

const QList<Part>& parts()
{
    static const QList<Part> all {
        { "first axis", [](QCustomPlot& p) { return p.xAxis.get(); }, axisColours },
        { "third axis",
          [](QCustomPlot& p)
          {
              p.axisRect()->twinY();
              return p.axisRect()->twinY().get();
          },
          axisColours },
        { "axis of an added rect",
          [](QCustomPlot& p) { return p.add<QCPAxisRect>(1, 0)->xAxis().get(); }, axisColours },
        { "axis of an inset",
          [](QCustomPlot& p)
          { return p.axisRect()->addInset({ 0.5, 0.5 }, { 0.9, 0.9 })->xAxis().get(); },
          axisColours },
        { "axis of the rect's colour scale",
          [](QCustomPlot& p)
          {
              p.add<QCPColorMap>();
              return p.axisRect()->colorScale()->axis().get();
          },
          axisColours },
        { "axis of an added colour scale",
          [](QCustomPlot& p)
          { return inTheLayout(p, std::make_unique<QCPColorScale>(&p))->axis().get(); },
          axisColours },
        { "angular axis", [](QCustomPlot& p) { return polarArea(p)->angularAxis().get(); },
          axisColours },
        { "radial axis", [](QCustomPlot& p) { return polarArea(p)->radialAxis().get(); },
          axisColours },
        { "second radial axis",
          [](QCustomPlot& p) { return polarArea(p)->addRadialAxis().get(); }, axisColours },
        { "grid", [](QCustomPlot& p) { return p.xAxis->grid().get(); }, gridColours },
        { "grid of an added rect",
          [](QCustomPlot& p) { return p.add<QCPAxisRect>(1, 0)->yAxis()->grid().get(); },
          gridColours },
        { "polar grid",
          [](QCustomPlot& p) { return polarArea(p)->grid().get(); },
          { { "angularPen", "grid" },
            { "angularSubGridPen", "subGrid" },
            { "radialPen", "grid" },
            { "radialSubGridPen", "subGrid" },
            { "radialZeroLinePen", "grid" } } },
        { "legend", [](QCustomPlot& p) { return p.legend.get(); }, legendColours },
        { "second legend",
          [](QCustomPlot& p) { return inTheLayout(p, std::make_unique<QCPLegend>()); },
          legendColours },
        { "legend row",
          [](QCustomPlot& p)
          {
              p.addGraph();
              return p.legend->item(0).get();
          },
          textColours, false },
        { "text element",
          [](QCustomPlot& p)
          { return inTheLayout(p, std::make_unique<QCPTextElement>(&p, QStringLiteral("t"))); },
          textColours },
        { "selection rect", [](QCustomPlot& p) { return p.selectionRect().get(); },
          { { "pen", "selectionRect" } }, false },
        { "second selection rect",
          [](QCustomPlot& p)
          {
              p.setSelectionRect(QCPHandle<QCPSelectionRect>(new QCPSelectionRect(&p)));
              return p.selectionRect().get();
          },
          { { "pen", "selectionRect" } }, false },
        { "line", added<QCPItemLine>, itemColours },
        { "straight line", added<QCPItemStraightLine>, itemColours },
        { "curve", added<QCPItemCurve>, itemColours },
        { "ellipse", added<QCPItemEllipse>, itemColours },
        { "rectangle", added<QCPItemRect>, itemColours },
        { "bracket", added<QCPItemBracket>, itemColours },
        { "tracer", added<QCPItemTracer>, itemColours },
        { "annotation", added<QCPItemAnnotation>, itemColours },
        { "zoom indicator", added<QCPItemZoomIndicator>, { { "pen", "foreground" } } },
        { "crosshair", added<QCPItemCrosshair>, { { "pen", "foreground" } } },
        { "pixmap", added<QCPItemPixmap>, { { "selectedPen", "selection" } } },
        { "text", added<QCPItemText>,
          { { "color", "foreground" }, { "selectedColor", "selection" } } },
        { "span", [](QCustomPlot& p) { return p.add<QCPItemSpan>(Qt::Vertical).get(); },
          borderColours },
        { "range span", added<QCPItemRSpan>, borderColours },
        { "one-coloured candles", added<QCPFinancial>, { { "pen", "foreground" } } },
        { "error bars", added<QCPErrorBars>, { { "pen", "foreground" } } },
        { "statistical box", added<QCPStatisticalBox>,
          { { "pen", "foreground" },
            { "whiskerPen", "foreground" },
            { "whiskerBarPen", "foreground" },
            { "medianPen", "foreground" } } },
    };
    return all;
}

QColor colourOf(const QCPLayerable* part, const Colour& colour)
{
    const QVariant value = part->property(colour.property);
    switch (value.typeId())
    {
        case QMetaType::QPen: return value.value<QPen>().color();
        case QMetaType::QBrush: return value.value<QBrush>().color();
        default: return value.value<QColor>();
    }
}

void give(QCPLayerable* part, const Colour& colour, const QColor& wanted)
{
    QVariant value = part->property(colour.property);
    if (value.typeId() == QMetaType::QPen)
    {
        QPen pen = value.value<QPen>();
        pen.setColor(wanted);
        value = pen;
    }
    else if (value.typeId() == QMetaType::QBrush)
        value = QBrush(wanted);
    else
        value = wanted;
    QVERIFY(part->setProperty(colour.property, value));
}

QColor roleOf(const QCPTheme& theme, const Colour& colour)
{
    // The light theme's rectangle is the grey it always was, not the blue of selected parts.
    if (colour.role == QByteArrayView("selectionRect"))
        return theme.selection() == QColor(Qt::blue) ? QColor(Qt::gray) : theme.selection();
    return theme.property(colour.role).value<QColor>();
}

//! Every colour of \a part is \a theme's, but for the one called \a own, which is \a kept.
void verifyFollows(const QCPLayerable* part, const QList<Colour>& colours, const QCPTheme& theme,
                   const char* own = nullptr, const QColor& kept = QColor())
{
    for (const Colour& colour : colours)
    {
        const QColor wanted = colour.property == own ? kept : roleOf(theme, colour);
        const QColor drawn = colourOf(part, colour);
        QVERIFY2(drawn == wanted,
                 qPrintable(QStringLiteral("%1 is %2, not %3")
                                .arg(QLatin1String(colour.property), drawn.name(QColor::HexArgb),
                                     wanted.name(QColor::HexArgb))));
    }
}

//! Takes the element of the layout that holds \a part, or the part itself, over to \a to.
void moveToOtherPlot(QCustomPlot& from, QCustomPlot& to, QCPLayerable* part)
{
    if (auto* item = qobject_cast<QCPItem*>(part))
    {
        QVERIFY(to.add(from.take(QCPHandle<QCPItem>(item))));
        return;
    }
    if (auto* plottable = qobject_cast<QCPPlottable*>(part))
    {
        QVERIFY(to.add(from.take(QCPHandle<QCPPlottable>(plottable))));
        return;
    }
    QCPLayerable* top = part;
    while (top->parentLayerable().get() != from.plotLayout().get())
        top = top->parentLayerable().get();
    auto taken = from.plotLayout()->take(
        QCPHandle<QCPLayoutElement>(qobject_cast<QCPLayoutElement*>(top)));
    QVERIFY(taken);
    QVERIFY(to.plotLayout()->addElement(2, 0, std::move(taken)));
}

const QColor own(Qt::red);

using Scenario = void (*)(const Part&);

void themeFirst(const Part& part)
{
    QCustomPlot plot;
    const auto dark = QCPTheme::dark(&plot);
    plot.setTheme(dark);
    verifyFollows(part.make(plot), part.colours, *dark);
}

void partFirst(const Part& part)
{
    QCustomPlot plot;
    QCPLayerable* const made = part.make(plot);
    verifyFollows(made, part.colours, *plot.theme());
    const auto dark = QCPTheme::dark(&plot);
    plot.setTheme(dark);
    verifyFollows(made, part.colours, *dark);
}

void themeTwice(const Part& part)
{
    QCustomPlot plot;
    const auto dark = QCPTheme::dark(&plot);
    plot.setTheme(dark);
    QCPLayerable* const made = part.make(plot);
    plot.setTheme(nullptr);
    verifyFollows(made, part.colours, *plot.theme());
    plot.setTheme(dark);
    verifyFollows(made, part.colours, *dark);
}

void themeValueLater(const Part& part)
{
    QCustomPlot plot;
    QCPLayerable* const made = part.make(plot);
    const auto theme = plot.theme();
    theme->setForeground(Qt::darkGreen);
    theme->setSelection(Qt::magenta);
    theme->setGrid(Qt::cyan);
    theme->setSubGrid(Qt::darkCyan);
    theme->setLegendBorder(Qt::darkYellow);
    theme->setLegendBackground(Qt::yellow);
    plot.applyTheme();
    verifyFollows(made, part.colours, *theme);
}

void ownBefore(const Part& part)
{
    for (const Colour& colour : part.colours)
    {
        QCustomPlot plot;
        QCPLayerable* const made = part.make(plot);
        give(made, colour, own);
        const auto dark = QCPTheme::dark(&plot);
        plot.setTheme(dark);
        verifyFollows(made, part.colours, *dark, colour.property, own);
    }
}

void ownAfter(const Part& part)
{
    for (const Colour& colour : part.colours)
    {
        QCustomPlot plot;
        const auto dark = QCPTheme::dark(&plot);
        plot.setTheme(dark);
        QCPLayerable* const made = part.make(plot);
        give(made, colour, own);
        plot.applyTheme();
        verifyFollows(made, part.colours, *dark, colour.property, own);
        plot.setTheme(nullptr);
        verifyFollows(made, part.colours, *plot.theme(), colour.property, own);
    }
}

void ownEqualToTheThemes(const Part& part)
{
    for (const Colour& colour : part.colours)
    {
        QCustomPlot plot;
        QCPLayerable* const made = part.make(plot);
        const QColor shown = colourOf(made, colour);
        give(made, colour, shown);
        const auto dark = QCPTheme::dark(&plot);
        plot.setTheme(dark);
        verifyFollows(made, part.colours, *dark, colour.property, shown);
    }
}

void takenToAnotherPlot(const Part& part)
{
    if (!part.movable)
        return;
    QCustomPlot from, to;
    const auto dark = QCPTheme::dark(&to);
    to.setTheme(dark);
    QCPLayerable* const made = part.make(from);
    moveToOtherPlot(from, to, made);
    verifyFollows(made, part.colours, *dark);
}

void ownTakenToAnotherPlot(const Part& part)
{
    if (!part.movable)
        return;
    for (const Colour& colour : part.colours)
    {
        QCustomPlot from, to;
        const auto dark = QCPTheme::dark(&to);
        to.setTheme(dark);
        QCPLayerable* const made = part.make(from);
        give(made, colour, own);
        moveToOtherPlot(from, to, made);
        verifyFollows(made, part.colours, *dark, colour.property, own);
    }
}
} // namespace

Q_DECLARE_METATYPE(Scenario)

void TestTheme::aColourNobodySetFollowsTheTheme_data()
{
    struct Named
    {
        const char* name;
        Scenario run;
    };
    const QList<Named> scenarios {
        { "theme first", themeFirst },
        { "part first", partFirst },
        { "theme changed twice", themeTwice },
        { "a value of the theme changed", themeValueLater },
        { "own colour before the theme", ownBefore },
        { "own colour after the theme", ownAfter },
        { "own colour equal to the theme's", ownEqualToTheThemes },
        { "taken to another plot", takenToAnotherPlot },
        { "taken to another plot with its own colour", ownTakenToAnotherPlot },
    };
    QTest::addColumn<int>("part");
    QTest::addColumn<Scenario>("scenario");
    for (int i = 0; i < parts().size(); ++i)
        for (const Named& scenario : scenarios)
            QTest::addRow("%s: %s", parts()[i].name, scenario.name) << i << scenario.run;
}

// A colour nobody set follows the theme, at any time and in any order of calls; a colour the user
// set stays.
void TestTheme::aColourNobodySetFollowsTheTheme()
{
    QFETCH(int, part);
    QFETCH(Scenario, scenario);
    scenario(parts()[part]);
}

void TestTheme::axisSetColorKeepsEveryColourItWrites()
{
    const auto dark = QCPTheme::dark(mPlot);
    QCPAxis* const red = mPlot->xAxis;
    QCPAxis* const black = mPlot->yAxis;
    red->setColor(Qt::red);
    black->setColor(Qt::black); // the colour it has already
    mPlot->setTheme(dark);
    for (const Colour& colour : axisColours)
    {
        const bool selected = QByteArrayView(colour.role) == "selection";
        QCOMPARE(colourOf(red, colour), selected ? dark->selection() : QColor(Qt::red));
        QCOMPARE(colourOf(black, colour), selected ? dark->selection() : QColor(Qt::black));
    }
}

namespace
{
class RedLine : public QCPItemLine
{
public:
    RedLine() { setPen(QPen(Qt::red)); }
};
} // namespace

void TestTheme::aColourSetInAConstructorIsTheUsers()
{
    const auto dark = QCPTheme::dark(mPlot);
    mPlot->setTheme(dark);
    const auto line = mPlot->add<RedLine>();
    QCOMPARE(line->pen().color(), QColor(Qt::red));
    QCOMPARE(line->selectedPen().color(), dark->selection());
}

void TestTheme::theBackgroundFollowsUntilTheUserSetsIt()
{
    const auto dark = QCPTheme::dark(mPlot);
    const auto inset = mPlot->axisRect()->addInset({ 0.5, 0.5 }, { 0.9, 0.9 });
    mPlot->setTheme(dark);
    QCOMPARE(mPlot->backgroundBrush().color(), dark->background());
    QCOMPARE(inset->backgroundBrush().color(), dark->background());

    mPlot->setBackground(QBrush(Qt::red));
    mPlot->setTheme(nullptr);
    QCOMPARE(mPlot->backgroundBrush().color(), QColor(Qt::red));
    QCOMPARE(inset->backgroundBrush().color(), QColor(Qt::red));

    QCustomPlot transparent;
    transparent.setBackground(QBrush(Qt::NoBrush));
    transparent.setTheme(dark);
    QCOMPARE(transparent.backgroundBrush(), QBrush(Qt::NoBrush));
    transparent.setTheme(nullptr);
}

void TestTheme::anInsetTakesTheBackgroundOfThePlotItJoins()
{
    const auto inset = mPlot->axisRect()->addInset({ 0.5, 0.5 }, { 0.9, 0.9 });
    QCustomPlot other;
    const auto dark = QCPTheme::dark(&other);
    other.setTheme(dark);
    moveToOtherPlot(*mPlot, other, inset.get());
    QCOMPARE(inset->backgroundBrush().color(), dark->background());
}

void TestTheme::aPartOfAShortcutFollowsTheTheme_data()
{
    using Shortcut = std::function<QCPLayerable*(QCPAxisRect&)>;
    const QCP::Data a { 1, 1 };
    const QCP::Data b { 3, 3 };
    QTest::addColumn<Shortcut>("shortcut");
    QTest::addColumn<QByteArray>("pen");
    const auto row = [](const char* name, const char* pen, const Shortcut& shortcut)
    { QTest::addRow("%s", name) << shortcut << QByteArray(pen); };
    row("rect", "pen", [=](QCPAxisRect& rect) { return rect.rect(a, b).get(); });
    row("ellipse", "pen", [=](QCPAxisRect& rect) { return rect.ellipse(a, b).get(); });
    row("filled ellipse", "pen",
        [=](QCPAxisRect& rect) { return rect.ellipse(a, b, { .brush = QBrush(Qt::red) }).get(); });
    row("arrow", "pen", [=](QCPAxisRect& rect) { return rect.arrow(a, b).get(); });
    row("axhline", "pen", [](QCPAxisRect& rect) { return rect.axhline(2).get(); });
    row("axvline", "pen", [](QCPAxisRect& rect) { return rect.axvline(2).get(); });
    row("axhspan", "borderPen", [](QCPAxisRect& rect) { return rect.axhspan(1, 2).get(); });
    row("axvspan", "borderPen", [](QCPAxisRect& rect) { return rect.axvspan(1, 2).get(); });
    row("annotation", "pen",
        [=](QCPAxisRect& rect) { return rect.annotation(a, b, QStringLiteral("text")).get(); });
    row("tracer", "pen",
        [](QCPAxisRect& rect)
        {
            const auto graph = rect.line(std::vector { 1.0, 2.0 }, std::vector { 1.0, 2.0 });
            return rect.tracer(graph, 1).get();
        });
}

// A shortcut that is given no pen must not set one: a pen that is set no longer follows the theme.
void TestTheme::aPartOfAShortcutFollowsTheTheme()
{
    QFETCH(std::function<QCPLayerable*(QCPAxisRect&)>, shortcut);
    QFETCH(QByteArray, pen);
    QCPLayerable* const part = shortcut(*mPlot->axisRect());
    QVERIFY(part);
    const auto dark = QCPTheme::dark(mPlot);
    mPlot->setTheme(dark);
    QCOMPARE(part->property(pen).value<QPen>().color(), dark->foreground());
}

void TestTheme::aTitleFollowsUntilItsElementIsGivenAColour()
{
    const auto dark = QCPTheme::dark(mPlot);
    mPlot->setTheme(dark);
    mPlot->legend->setVisible(true);
    mPlot->axisRect()->setTitle(QStringLiteral("rect"));
    mPlot->legend->setTitle(QStringLiteral("legend"));
    const QList<QCPTextElement*> titles { mPlot->axisRect()->titleElement().get(),
                                          mPlot->legend->titleElement().get() };
    for (QCPTextElement* title : titles)
    {
        QCOMPARE(title->textColor(), dark->foreground());
        mPlot->replot();
        QCOMPARE(title->textColor(), dark->foreground());
        title->setTextColor(Qt::red);
        mPlot->replot();
        QCOMPARE(title->textColor(), QColor(Qt::red));
    }
    mPlot->setTheme(nullptr);
    mPlot->replot();
    for (QCPTextElement* title : titles)
        QCOMPARE(title->textColor(), QColor(Qt::red));

    // A style replaces what the element was given, and an empty one gives the title back. It
    // shows at once, with the same text too.
    mPlot->axisRect()->setTitle(QStringLiteral("rect"), QCPTextStyle { .color = Qt::green });
    mPlot->legend->setTitle(QStringLiteral("legend"), QCPTextStyle { .color = Qt::green });
    for (QCPTextElement* title : titles)
        QCOMPARE(title->textColor(), QColor(Qt::green));
    mPlot->axisRect()->setTitle(QStringLiteral("rect"), QCPTextStyle { });
    mPlot->legend->setTitle(QStringLiteral("legend"), QCPTextStyle { });
    mPlot->setTheme(dark);
    mPlot->replot();
    for (QCPTextElement* title : titles)
        QCOMPARE(title->textColor(), dark->foreground());
}

void TestTheme::legendRowsFollowTheirLegend()
{
    const auto dark = QCPTheme::dark(mPlot);
    mPlot->legend->setTextColor(Qt::green);
    mPlot->addGraph();
    mPlot->addGraph();
    mPlot->legend->item(1)->setTextColor(Qt::red);
    mPlot->setTheme(dark);
    QCOMPARE(mPlot->legend->item(0)->textColor(), QColor(Qt::green));
    QCOMPARE(mPlot->legend->item(1)->textColor(), QColor(Qt::red));
    QCOMPARE(mPlot->legend->item(0)->selectedTextColor(), dark->selection());

    // Asking the legend reaches every row, as its documentation says.
    mPlot->legend->setTextColor(Qt::yellow);
    QCOMPARE(mPlot->legend->item(0)->textColor(), QColor(Qt::yellow));
    QCOMPARE(mPlot->legend->item(1)->textColor(), QColor(Qt::yellow));
}

void TestTheme::aThemeSignalsOnlyWhatItMoves()
{
    const auto line = mPlot->add<QCPItemLine>();
    const auto red = mPlot->add<RedLine>();
    QSignalSpy axisMoved(mPlot->xAxis.get(), &QCPAxis::basePenChanged);
    QSignalSpy lineMoved(line.get(), &QCPItemLine::penChanged);
    QSignalSpy redMoved(red.get(), &QCPItemLine::penChanged);
    mPlot->setTheme(QCPTheme::dark(mPlot));
    mPlot->applyTheme();
    QCOMPARE(axisMoved.count(), 1);
    QCOMPARE(lineMoved.count(), 1);
    QCOMPARE(redMoved.count(), 0);
}

void TestTheme::anAreaMadeWithoutAPlotKeepsFollowingTheTheme()
{
    mPlot->plotLayout()->clear();
    auto made = std::make_unique<QCPPolarArea>(nullptr);
    QCPPolarArea* const area = made.get();
    QVERIFY(mPlot->plotLayout()->addElement(0, 0, std::move(made)));

    const auto dark = QCPTheme::dark(mPlot);
    mPlot->setTheme(dark);
    QCOMPARE(area->angularAxis()->basePen().color(), dark->foreground());
    QCOMPARE(area->radialAxis(0)->basePen().color(), dark->foreground());
    QCOMPARE(area->grid()->angularPen().color(), dark->grid());
}

// The new text and the new colour both signal: the slot runs once the setter is done with its part.
void TestTheme::aSlotOnATitleMayDeleteThePlot()
{
    const auto survives = [](auto titled, bool newText)
    {
        QPointer<QCustomPlot> plot = new QCustomPlot;
        const auto part = titled(plot.data());
        part->setTitle(QStringLiteral("title"));
        const auto drop = [plot] { delete plot.data(); };
        if (newText)
            connect(part->titleElement().get(), &QCPTextElement::textChanged, qApp, drop);
        else
            connect(part->titleElement().get(), &QCPTextElement::textColorChanged, qApp, drop);
        part->setTitle(newText ? QStringLiteral("other") : QStringLiteral("title"),
                       QCPTextStyle { .color = Qt::green });
        return !plot;
    };
    const auto rect = [](QCustomPlot* plot) { return plot->axisRect().get(); };
    const auto legend = [](QCustomPlot* plot) { return plot->legend.get(); };
    for (const bool newText : { false, true })
    {
        QVERIFY(survives(rect, newText));
        QVERIFY(survives(legend, newText));
    }
}
