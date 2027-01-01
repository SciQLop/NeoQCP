#include "snippets.h"
#include <vector>

#include <cmath>
#include <numbers>

DOC_SNIPPET(layout_best_legend, 600, 420)
{
    // [layout_best_legend]
    std::vector<double> t(200), rise(200), fall(200);
    for (std::size_t i = 0; i < t.size(); ++i)
    {
        t[i] = double(i) / 20;
        rise[i] = 1 - std::exp(-t[i]);
        fall[i] = std::exp(-t[i] / 2) * std::cos(4 * t[i]);
    }
    customPlot->setAxisRectGrid(2, 1);
    auto top = customPlot->axisRect(0, 0), bottom = customPlot->axisRect(1, 0);
    top->line(t, rise, { .name = "charge" });
    customPlot->legend->setVisible(true);
    customPlot->legend->setPlacement(QCPLegend::Placement::Best);
    customPlot->legend->setDraggable(true);
    customPlot->legend->setTogglesPlottables(true);

    auto legend = bottom->addLegend();
    bottom->line(t, fall, { .name = "current" });
    legend->setPlacement(QCPLegend::Placement::Best);
    customPlot->rescaleAxes();
    // [/layout_best_legend]
}

DOC_SNIPPET(layout_title, 600, 380)
{
    // [layout_title]
    QVector<double> x(201), y(201);
    for (int i = 0; i < 201; ++i)
    {
        x[i] = i / 20.0;
        y[i] = std::exp(-0.3 * x[i]) * std::cos(2 * x[i]);
    }
    auto graph = customPlot->add<QCPGraph>()
        .setData(x, y)
        .setPen(QPen(QColor(31, 119, 180), 2));

    customPlot->axisRect()->setTitle("Damped oscillation",
                                     QCPTextStyle { .font = QFont("sans", 12, QFont::Bold) });
    // [/layout_title]
}

DOC_CODE(layout_grid)
{
    // [layout_grid]
    customPlot->setAxisRectGrid(2, 1, { .shareX = true, .rowStretch = { 1, 0.35 } });
    auto signal = customPlot->axisRect(0, 0);
    auto residuals = customPlot->axisRect(1, 0);
    signal->line(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 1, 3, 2, 4 });
    residuals->line(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 0.1, -0.2, 0.1, 0 });
    residuals->xAxis().setLabel("time (s)");
    // [/layout_grid]
}

DOC_CODE(layout_grid_spans)
{
    using namespace QCP::Literals;
    // [layout_grid_spans]
    auto layout = customPlot->plotLayout();
    layout->clear();
    layout->setColumnSpacing(6_px);
    layout->setRowSpacing(6_px);
    auto wide = customPlot->add<QCPAxisRect>(
        QCPGridCell { .row = 0, .column = 0, .columnSpan = 2 });
    auto tall = customPlot->add<QCPAxisRect>(
        QCPGridCell { .row = 0, .column = 2, .rowSpan = 2 });
    auto bottom = customPlot->add<QCPAxisRect>(
        QCPGridCell { .row = 1, .column = 0, .columnSpan = 2 });
    layout->setColumnWidth(0, 220_px);
    layout->setRowHeight(1, 90_px);
    wide->line(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 1, 3, 2, 4 });
    tall->line(std::vector<double> { 0, 1, 2 }, std::vector<double> { 4, 2, 3 });
    bottom->line(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 2, 1, 4, 3 });
    // [/layout_grid_spans]
}

DOC_CODE(layout_rect_title)
{
    // [layout_rect_title]
    customPlot->setAxisRectGrid(1, 2);
    customPlot->axisRect(0, 0)->setTitle("interpolation=False");
    customPlot->axisRect(0, 1)->setTitle("interpolation=True");
    // [/layout_rect_title]
}

DOC_CODE(layout_inset)
{
    // [layout_inset]
    auto main = customPlot->axisRect();
    // the corners of the inset, in main's data rect
    auto inset = main->addInset(QCP::AxisRatio { 0.5, 0.03 }, QCP::AxisRatio { 0.97, 0.5 });
    inset->line(std::vector<double> { 0, 1, 2 }, std::vector<double> { 1, 3, 2 });
    inset->xAxis()->setRange(0, 2);
    // [/layout_inset]
}

DOC_CODE(layout_zoom_indicator)
{
    // [layout_zoom_indicator]
    auto main = customPlot->axisRect();
    main->line(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 0.2, 1.4, 1.1, 2.0 });
    // the corners of the inset, in main's data rect
    auto inset = main->addInset(QCP::AxisRatio { 0.55, 0.05 }, QCP::AxisRatio { 0.97, 0.47 });
    inset->line(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 0.2, 1.4, 1.1, 2.0 });
    inset->xAxis()->setRange(0.5, 2.5); // the part of the data the inset zooms on
    inset->yAxis()->setRange(0.8, 1.6);
    main->zoomIndicator(inset); // that box in the main rect, and the connectors to the inset
    // [/layout_zoom_indicator]
}

DOC_SNIPPET(layout_legend_inside, 600, 360)
{
    // [layout_legend_inside]
    using namespace QCP::Literals;
    QVector<double> x(200), s(200), c(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i * 2 * std::numbers::pi / 199;
        s[i] = std::sin(x[i]);
        c[i] = std::cos(x[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(x, s, { .width = 2_px, .name = "sin(x)" });
    ax->line(x, c, { .width = 2_px, .name = "cos(x)" }); // the rect's second colour
    ax->xAxis().setRange(0, 2 * std::numbers::pi);
    ax->yAxis().setRange(-1.2, 1.2);

    customPlot->legend->setVisible(true);
    ax->insetLayout()->setInsetAlignment(customPlot->legend, Qt::AlignBottom | Qt::AlignLeft);

    customPlot->legend->setTitle("Signals", { .font = QFont("sans", 9, QFont::Bold) });
    // [/layout_legend_inside]
}

DOC_SNIPPET(layout_legend_outside, 600, 400)
{
    // [layout_legend_outside]
    using namespace QCP::Literals;
    for (int g = 0; g < 3; ++g)
    {
        QVector<double> x(200), y(200);
        for (int i = 0; i < 200; ++i)
        {
            x[i] = i / 20.0;
            y[i] = std::sin(x[i] + g) * std::exp(-x[i] / (4 + 3 * g));
        }
        customPlot->axisRect()->line(x, y, { .width = 2_px, .name = QString("channel %1").arg(g + 1) });
    }
    customPlot->legend->setVisible(true);

    const auto legendRow = customPlot->plotLayout()
                               ->addElement(1, 0, std::make_unique<QCPLayoutGrid>())
                               .as<QCPLayoutGrid>();
    legendRow->setMargins(QMargins(5, 0, 5, 5));
    // takes the legend out of the axis rect
    legendRow->addElement(0, 0, customPlot->legend);
    customPlot->legend->setFillOrder(QCPLegend::foColumnsFirst);
    customPlot->plotLayout()->setRowStretchFactor(1, 0.001);
    // [/layout_legend_outside]
}

DOC_SNIPPET(layout_axis_rects, 720, 520)
{
    // [layout_axis_rects]
    using namespace QCP::Literals;
    QCPAxisRect* top = customPlot->axisRect();
    const auto bottomRow = customPlot->plotLayout()
                               ->addElement(1, 0, std::make_unique<QCPLayoutGrid>())
                               .as<QCPLayoutGrid>();
    const auto bottomLeft
        = bottomRow->addElement(0, 0, std::make_unique<QCPAxisRect>(customPlot))
              .as<QCPAxisRect>();
    const auto bottomRight
        = bottomRow->addElement(0, 1, std::make_unique<QCPAxisRect>(customPlot))
              .as<QCPAxisRect>();
    customPlot->plotLayout()->setRowStretchFactor(0, 2); // top row twice as tall
    bottomRow->setColumnSpacing(10_px);

    auto plotIn = [](QCPAxisRect* rect, double frequency, const QColor& color)
    {
        QVector<double> x(300), y(300);
        for (int i = 0; i < 300; ++i)
        {
            x[i] = i / 30.0;
            y[i] = std::sin(frequency * x[i]) * std::exp(-x[i] / 5);
        }
        auto graph = rect->add<QCPGraph>(x, y);
        graph->setPen(QPen(color, 2));
    };
    plotIn(top, 1, QColor(31, 119, 180));
    plotIn(bottomLeft, 3, QColor(255, 127, 14));
    plotIn(bottomRight, 6, QColor(44, 160, 44));
    // [/layout_axis_rects]
}

DOC_CODE(layout_alignment_group)
{
    // [layout_alignment_group]
    QCPAxisRect* main = customPlot->axisRect();
    customPlot->plotLayout()->insertRow(0);
    auto top = customPlot->add<QCPAxisRect>(0, 0);
    auto right = customPlot->add<QCPAxisRect>(1, 1);

    QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(main), QCPHandle<QCPLayoutElement>(top) },
        QCP::msLeft | QCP::msRight);
    QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(main), QCPHandle<QCPLayoutElement>(right) },
        QCP::msTop | QCP::msBottom);
    // [/layout_alignment_group]
}

DOC_SNIPPET(layout_broken_axis, 600, 400)
{
    // [layout_broken_axis]
    const std::vector<double> day { 1, 2, 3, 4, 5, 6, 7 }, counts { 12, 15, 9, 168, 14, 11, 13 };
    for (const auto& part : customPlot->setBrokenY({ QCPRange(0, 19), QCPRange(161, 172) }))
        part->bar(day, counts);
    // [/layout_broken_axis]
}

DOC_SNIPPET(layout_table, 600, 400)
{
    // [layout_table]
    customPlot->axisRect()->line(std::vector { 0.0, 1.0, 2.0, 3.0 }, std::vector { 0.0, 2.0, 1.0, 3.0 }, { .name = "north" });
    customPlot->axisRect()->line(std::vector { 0.0, 1.0, 2.0, 3.0 }, std::vector { 1.0, 1.5, 2.5, 2.0 }, { .name = "south" });

    const auto table = customPlot->plotLayout() // below the axis rect
                           ->addElement(1, 0, std::make_unique<QCPLayoutGrid>())
                           .as<QCPLayoutGrid>();
    table->setRowSpacing(QCP::PixelLength { 2 });
    const QList<QStringList> rows { { "", "mean", "largest" }, { "north", "1.50", "3.0" }, { "south", "1.75", "2.5" } };
    for (int row = 0; row < rows.size(); ++row)
        for (int column = 0; column < rows[row].size(); ++column)
            table->addElement(row, column, std::make_unique<QCPTextElement>(customPlot, rows[row][column]));
    // [/layout_table]
}

DOC_SNIPPET(layout_stacked_rects, 600, 460)
{
    // [layout_stacked_rects]
    customPlot->setAxisRectGrid(2, 1, { .shareX = true });
    auto main = customPlot->axisRect(0, 0);
    auto lower = customPlot->axisRect(1, 0);

    QVector<double> t(300), ratio(300), counts(300);
    for (int i = 0; i < 300; ++i)
    {
        t[i] = i / 30.0;
        ratio[i] = std::sin(t[i]);
        counts[i] = 40000 * (1 + std::cos(0.7 * t[i]));
    }
    main->line(t, ratio);
    lower->add<QCPGraph>(t, counts).setPen(QPen(QColor(255, 127, 14)));
    // [/layout_stacked_rects]
}

DOC_SNIPPET(layout_color_scale, 640, 440)
{
    // [layout_color_scale]
    auto colorMap = customPlot->add<QCPColorMap>();
    colorMap->data()->setSize({ 200, 200 });
    colorMap->data()->setRange({ QCPRange(-4, 4), QCPRange(-4, 4) });
    for (int ix = 0; ix < 200; ++ix)
        for (int iy = 0; iy < 200; ++iy)
        {
            const auto [x, y] = colorMap->data()->cellToCoord({ ix, iy });
            colorMap->data()->setCell({ ix, iy }, std::sin(x) * std::cos(y)
                                                      * std::exp(-(x * x + y * y) / 16));
        }

    // right of the axis rect
    const auto colorScale
        = customPlot->plotLayout()->addElement(0, 1, std::make_unique<QCPColorScale>(customPlot))
              .as<QCPColorScale>();
    colorScale->axis()->setLabel("amplitude");
    colorMap->setColorScale(colorScale);
    colorMap->setGradient(QCPColorGradient::gpViridis);
    colorMap->rescaleDataRange();

    QCPAlignmentGroup::create(
        { customPlot->axisRect(), QCPHandle<QCPLayoutElement>(colorScale) },
        QCP::msTop | QCP::msBottom);
    // [/layout_color_scale]
}

DOC_CODE(layout_fixed_margins)
{
    // [layout_fixed_margins]
    auto ax = customPlot->axisRect();
    ax->setAutoMargins(QCP::msNone);
    ax->setMargins(QMargins(60, 10, 10, 40));
    // [/layout_fixed_margins]
}
