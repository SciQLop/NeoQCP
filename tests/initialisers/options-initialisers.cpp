// The documented option style is a partial designated initialiser, `ax->line(x, y, { .pen = ...
// })`. Every member of every options struct needs a default of its own: without one, a program
// using that style warns `-Wmissing-field-initializers` under -Wextra. This file is built with that
// warning as an error and writes the partial form once per struct, so a member added without a
// default breaks the build here instead of warning in a user's program.

#include <qcustomplot.h>

#include <QGuiApplication>

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);

    const QCPLineOptions line { .pen = QPen(Qt::red) };
    const QCPFillOptions fill { .brush = QBrush(Qt::blue) };
    const QCPShapeOptions shape { .pen = QPen(Qt::green) };
    const QCPStraightLineOptions straightLine { .pen = QPen(Qt::gray) };
    const QCPArrowOptions arrow { .pen = QPen(Qt::black) };
    const QCPTracerOptions tracer { .brush = QBrush(Qt::red) };
    const QCPAnnotationOptions annotation { .pen = QPen(Qt::black) };
    const QCPColorMapOptions colorMap { .name = "map" };
    const QCPContourPlotOptions contour { .levels = { 1, 2 } };
    const QCPAxisRectGridOptions grid { .shareX = true };
    const QCPTextStyle text { .font = QFont("sans") };
    const QCPExportOptions saved { .size = QSize(4, 3) };
    const QCPRescaleOptions everyPlottable { .onlyVisible = false };
    const QCPRescaleOptions tight { .margin = 0.0 };
    const QCPValueFitOptions inView { .inKeyRange = true };
    const QCP::NumberFormat number { .format = 'e' };
    const QCPGraph::ErrorBars bars { .value = 0 };
    const QCPGraph::Fill toZero { .owner = 0 };
    const QCPFinancialData candle { .key = 1 };
    const QCPStatisticalBoxData box { .key = 1 };

    // A member left out keeps the default it had before it gained an initialiser.
    const bool defaults = line.name.isEmpty() && line.scatterStyle.shape() == QCPScatterStyle::ssNone
        && fill.firstComponent == 0 && fill.secondComponent == 0 && !fill.belowBrush.has_value()
        && fill.name.isEmpty() && !shape.brush.has_value() && straightLine.pen.has_value()
        && arrow.head.style() == QCPLineEnding::esSpikeArrow && !tracer.pen.has_value()
        && !contour.pen.has_value() && contour.styles.isEmpty() && !contour.labels
        && contour.name.isEmpty() && annotation.shrink.px == 0.0
        && annotation.textStyle.alignment == (Qt::AlignLeft | Qt::AlignTop) && colorMap.colorBar
        && !colorMap.dataRange.has_value() && !grid.shareY && grid.rowStretch.isEmpty()
        && grid.columnStretch.isEmpty() && !text.color.isValid() && text.font.family() == "sans"
        && text.alignment == (Qt::AlignLeft | Qt::AlignTop) && text.rotation.degrees == 0.0
        && text.padding.isNull() && !text.mathText.has_value() && saved.scale == 1.0 && saved.pdfTitle.isEmpty()
        && number.beautiful && !number.multiplyCross && !bars.pen.has_value() && bars.capWidth.px == 6.0
        && toZero.target == 0.0 && candle.open == 0.0 && candle.close == 0.0 && box.median == 0.0
        && !everyPlottable.margin.has_value() && tight.onlyVisible && !inView.onlyEnlarge;

    return defaults ? 0 : 1;
}
