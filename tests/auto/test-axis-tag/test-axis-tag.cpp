#include "test-axis-tag.h"
#include "internals.h"
#include "../../../src/painting/draw-commands.h"
#include "../../../src/qcp.h"

#include <QColor>
#include <QImage>
#include <QPen>

using qcp::detail::Internals;

namespace
{
QImage render(QCustomPlot& plot)
{
    plot.replot();
    return plot.toPixmap(QCPExportOptions { .size = QSize(420, 320) }).toImage().convertToFormat(QImage::Format_ARGB32);
}

int countColorNear(const QImage& image, const QColor& color, const QPointF& at, int half = 8)
{
    int count = 0;
    for (int dy = -half; dy <= half; ++dy)
        for (int dx = -half; dx <= half; ++dx)
        {
            const QPoint point(qRound(at.x()) + dx, qRound(at.y()) + dy);
            if (!image.rect().contains(point))
                continue;
            const QColor c = image.pixelColor(point);
            if (c.red() == color.red() && c.green() == color.green() && c.blue() == color.blue())
                ++count;
        }
    return count;
}

const qcp::TextCmd* recordedText(const QCPDrawList& list)
{
    for (const qcp::QCPDrawCommand& command : list.commands)
        if (const auto* text = std::get_if<qcp::TextCmd>(&command))
            return text;
    return nullptr;
}

bool hasPolygon(const QCPDrawList& list)
{
    for (const qcp::QCPDrawCommand& command : list.commands)
        if (std::holds_alternative<qcp::PolygonCmd>(command))
            return true;
    return false;
}
} // namespace

void TestAxisTag::aTagFollowsItsValueOnItsAxis()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.setBackground(Qt::white);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);

    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(5.0, QStringLiteral("3.2 nT"));
    QVERIFY(tag);
    QCOMPARE(tag->axis().get(), plot.yAxis);
    QVERIFY(std::holds_alternative<QCP::RatioXDataY>(tag->position->asPosition()));
    tag->setBrush(QColor(200, 0, 0));
    tag->setPen(Qt::NoPen);
    tag->setColor(Qt::white);
    QImage image = render(plot);

    const QPointF at = tag->position->pixelPosition();
    QVERIFY2(countColorNear(image, QColor(200, 0, 0), at, 12) > 20,
             "the tag body did not draw at its value on the axis");

    const double next = 7.0;
    tag->setValue(next);
    QCOMPARE(tag->value(), next);
    image = render(plot);
    const QPointF moved = tag->position->pixelPosition();
    QVERIFY2(countColorNear(image, QColor(200, 0, 0), moved, 12) > 20,
             "the tag did not follow setValue");
    QVERIFY2(countColorNear(image, QColor(200, 0, 0), at, 4) == 0,
             "the tag stayed at its old value");
}

void TestAxisTag::aTagWithoutTextUsesTheAxisTickerLabel()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.setBackground(Qt::white);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    auto ticker = QSharedPointer<QCPAxisTickerDateTime>::create();
    ticker->setDateTimeFormat(QStringLiteral("yyyy-MM-dd"));
    plot.yAxis->setTicker(ticker);
    const double value = 1609459200.0; // 2021-01-01 UTC in the default time spec
    plot.yAxis->setRange(value - 1000, value + 1000);

    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(value);
    QVERIFY(tag);
    QVERIFY(tag->text().isEmpty());
    render(plot);

    const qcp::TextCmd* const text = recordedText(Internals::recordedList(tag->mCore));
    QVERIFY2(text, "the tag recorded no label");
    QVERIFY2(text->text.contains(QStringLiteral("2021")),
             qPrintable(QStringLiteral("the date ticker was not used: %1").arg(text->text)));
}

void TestAxisTag::aTagHidesOutOfRangeAndOnLogNonPositive()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.setBackground(Qt::white);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(5.0, QStringLiteral("tag"));
    QVERIFY(tag);
    tag->setBrush(QColor(200, 0, 0));
    tag->setPen(Qt::NoPen);
    QImage image = render(plot);
    QVERIFY(countColorNear(image, QColor(200, 0, 0), tag->position->pixelPosition(), 12) > 20);

    plot.yAxis->setRange(100, 200);
    image = render(plot);
    QVERIFY2(!recordedText(Internals::recordedList(tag->mCore)),
             "an out-of-range tag recorded a label");
    QCOMPARE(countColorNear(image, QColor(200, 0, 0), QPointF(10, 160), 60), 0);

    plot.yAxis->setRange(1, 10);
    plot.yAxis->setScale(QCPScale::log());
    tag->setValue(0.0);
    render(plot);
    QVERIFY2(recordedText(Internals::recordedList(tag->mCore)) == nullptr,
             "a non-positive value on a log axis drew a tag");
    tag->setValue(3.0);
    image = render(plot);
    QVERIFY(countColorNear(image, QColor(200, 0, 0), tag->position->pixelPosition(), 12) > 20);
}

void TestAxisTag::aNegativeLogAxisShowsNegativeTags()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.setBackground(Qt::white);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setScale(QCPScale::log());
    plot.yAxis->setRange(-100, -1);
    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(-10.0, QStringLiteral("neg"));
    QVERIFY(tag);
    tag->setBrush(QColor(200, 0, 0));
    tag->setPen(Qt::NoPen);
    render(plot);
    QVERIFY2(recordedText(Internals::recordedList(tag->mCore)),
             "a negative value on a negative log axis drew no tag");
}

void TestAxisTag::aPanDoesNotRecordTheTagAgain()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.setBackground(Qt::white);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(5.0, QStringLiteral("tag"));
    QVERIFY(tag);
    tag->setBrush(QColor(200, 0, 0));
    tag->setPen(Qt::NoPen);
    plot.replot();
    plot.replot(); // the first one settles the margins
    const int recordings = tag->mCore.recordingCount();
    const QPointF before = tag->position->pixelPosition();

    plot.yAxis->setRange(2, 12); // a pan: same span, the tag stays visible
    plot.replot();
    const QPointF after = tag->position->pixelPosition();
    QVERIFY2(after != before, "the pan did not move the anchor position");
    QCOMPARE(tag->mCore.recordingCount(), recordings);
    const QPointF insideTheBody(-10, 0);
    QVERIFY2(tag->selectTest(after + insideTheBody, false) >= 0, "the kept recording did not move with the panned axis");
    QVERIFY(tag->selectTest(before + insideTheBody, false) < 0);
    QVERIFY(countColorNear(render(plot), QColor(200, 0, 0), after, 12) > 20);
}

void TestAxisTag::aTinySpanChangeRecordsTheTagAgain()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.setBackground(Qt::white);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setTickLabels(false);
    plot.yAxis->setRange(0, 1e-13);
    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(5e-14, QStringLiteral("tag"));
    QVERIFY(tag);
    plot.replot();
    plot.replot(); // the first one settles the margins
    const int recordings = tag->mCore.recordingCount();
    plot.yAxis->setRange(0, 2e-13);
    plot.replot();
    QVERIFY2(tag->mCore.recordingCount() > recordings,
             "a change between two spans below 1e-12 kept the recording");
}

void TestAxisTag::aPanThatWidensTheTickLabelsRecordsTheTagAgain()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.setBackground(Qt::white);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 9);
    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(5.0, QStringLiteral("t"));
    QVERIFY(tag);
    plot.replot();
    plot.replot(); // the first one settles the margins
    const int recordings = tag->mCore.recordingCount();
    plot.yAxis->setRange(1, 10);
    plot.replot();
    QVERIFY2(tag->mCore.recordingCount() > recordings,
             "the wider tick labels did not record the tag again");
}

void TestAxisTag::aTagGoesWithItsAxis()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    QCOMPARE(plot.itemCount(), 0);
    QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(2.0, QStringLiteral("tag"));
    QVERIFY(tag);
    QCOMPARE(plot.itemCount(), 1);
    const QCPAxis* const axis = plot.yAxis.get();
    plot.axisRect()->removeAxis(plot.yAxis);
    Q_UNUSED(axis)
    QCOMPARE(plot.itemCount(), 0);
}

void TestAxisTag::aTagWorksOnAColorScaleAxis()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    auto scale = plot.axisRect()->colorScale();
    QVERIFY(scale);
    auto map = plot.add<QCPColorMap>();
    QVERIFY(map);
    map->setColorScale(scale);
    const QCPHandle<QCPAxis> axis = scale->axis();
    QVERIFY(axis);
    scale->setDataRange(QCPRange(0, 6));
    const QCPHandle<QCPItemAxisTag> tag = axis->addTag(3.0, QStringLiteral("3"));
    QVERIFY2(tag, "a colour scale axis could not take a tag");
    render(plot);
    QVERIFY(hasPolygon(Internals::recordedList(tag->mCore)));
}

void TestAxisTag::aTagIsHitOnItsBodyAndMissesFarAway()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(5.0, QStringLiteral("tag"));
    QVERIFY(tag);
    tag->setBrush(QColor(200, 0, 0));
    render(plot);
    const QRect rect = plot.axisRect()->rect();
    const QPointF onBody(rect.left() - 18.0, tag->position->pixelPosition().y());
    QVERIFY2(tag->selectTest(onBody, false) >= 0.0, "the tag body was not hit");
    QVERIFY2(tag->selectTest(QPointF(rect.right() + 20.0, rect.bottom() + 20.0), false) < 0.0,
             "a click far from the tag hit it");
}

void TestAxisTag::aTagStylesAndSignals()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    QSignalSpy brushSpy(&plot, &QCustomPlot::themeChanged);
    Q_UNUSED(brushSpy)
    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(4.0);
    QVERIFY(tag);
    QCOMPARE(tag->brush().color(), plot.yAxis->basePen().color());
    QCOMPARE(tag->color(), plot.themeBackground());
    QCOMPARE(tag->selectedBrush().color(), plot.yAxis->selectedBasePen().color());
    tag->setBrush(Qt::NoBrush);
    QCOMPARE(tag->brush().style(), Qt::NoBrush);
    tag->setPen(QPen(Qt::red));
    QCOMPARE(tag->pen().color(), QColor(Qt::red));
    tag->setSelectedPen(QPen(Qt::blue));
    QCOMPARE(tag->selectedPen().color(), QColor(Qt::blue));
    tag->setColor(QColor(1, 2, 3));
    QCOMPARE(tag->color(), QColor(1, 2, 3));
    tag->setSelectedColor(QColor(4, 5, 6));
    QCOMPARE(tag->selectedColor(), QColor(4, 5, 6));
    QFont font;
    font.setBold(true);
    tag->setFont(font);
    QCOMPARE(tag->font(), font);
    tag->setSelectedFont(QFont());
    tag->setText(QStringLiteral("x"));
    QCOMPARE(tag->text(), QStringLiteral("x"));
}

void TestAxisTag::aTagFormatsTheValue()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.yAxis->setNumberPrecision(2);
    const QCPHandle<QCPItemAxisTag> tag = plot.yAxis->addTag(3.14159);
    QVERIFY(tag);
    tag->setFormat(QCP::NumberFormat { .format = 'f', .beautiful = false, .multiplyCross = false });
    render(plot);
    const qcp::TextCmd* text = recordedText(Internals::recordedList(tag->mCore));
    QVERIFY(text);
    QCOMPARE(text->text, QStringLiteral("3.14"));

    plot.yAxis->setRange(0, 20000);
    tag->setValue(12000.0);
    tag->setFormat(QCP::NumberFormat { .format = 'e', .beautiful = true, .multiplyCross = false });
    render(plot);
    text = recordedText(Internals::recordedList(tag->mCore));
    QVERIFY(text);
    const QString dotLabel
        = QStringLiteral("1.20") + QChar(0x00B7) + QStringLiteral("10") + QChar(0x2074);
    QCOMPARE(text->text, dotLabel);

    tag->setFormat(QCP::NumberFormat { .format = 'e', .beautiful = true, .multiplyCross = true });
    render(plot);
    text = recordedText(Internals::recordedList(tag->mCore));
    QVERIFY(text);
    const QString crossLabel
        = QStringLiteral("1.20") + QChar(0x00D7) + QStringLiteral("10") + QChar(0x2074);
    QCOMPARE(text->text, crossLabel);

    tag->setFormat(QCP::NumberFormat { .format = 'e', .beautiful = false, .multiplyCross = false });
    render(plot);
    text = recordedText(Internals::recordedList(tag->mCore));
    QVERIFY(text);
    QVERIFY2(text->text.contains(QLatin1Char('e')),
             qPrintable(QStringLiteral("the tag number format was ignored: %1").arg(text->text)));
}

void TestAxisTag::aTagOnAnInsetFollowsTheInset()
{
    QCustomPlot plot;
    plot.resize(420, 320);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio { 0.55, 0.55 }, QCP::AxisRatio { 0.9, 0.9 });
    QVERIFY(inset);
    inset->xAxis().setRange(0, 10);
    inset->yAxis().setRange(0, 10);
    const QCPHandle<QCPItemAxisTag> tag = inset->yAxis()->addTag(5.0, QStringLiteral("in"));
    QVERIFY(tag);
    tag->setBrush(QColor(200, 0, 0));
    tag->setPen(Qt::NoPen);
    render(plot);
    const QRect before = inset->rect();
    plot.axisRect()->setMinimumMargins(QMargins(20, 20, 20, 20));
    const QImage image = render(plot);
    const QRect after = inset->rect();
    QVERIFY(after != before);
    QVERIFY2(countColorNear(image, QColor(200, 0, 0), tag->position->pixelPosition(), 12) > 20,
             "the inset's tag did not follow the moved inset");
}
