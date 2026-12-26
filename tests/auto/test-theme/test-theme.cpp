#include "test-theme.h"
#include <chrono>
#include "misuse-recorder.h"

#include <QMetaProperty>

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
    // theme timer (which calls applyTheme → replot(rpQueuedReplot)),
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
