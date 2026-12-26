#include "snippets.h"

#include <QThread>

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <random>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

DOC_SNIPPET(graphs_line_styles, 600, 400)
{
    // [graphs_line_styles]
    using namespace QCP::Literals;
    QVector<double> x(15), y(15);
    for (int i = 0; i < 15; ++i)
    {
        x[i] = i;
        y[i] = std::sin(i / 2.0);
    }
    const QList<std::pair<QCPGraph::LineStyle, QString>> styles {
        { QCPGraph::lsImpulse, "lsImpulse" },     { QCPGraph::lsLine, "lsLine" },
        { QCPGraph::lsStepLeft, "lsStepLeft" },   { QCPGraph::lsStepRight, "lsStepRight" },
        { QCPGraph::lsStepCenter, "lsStepCenter" } };
    const QList<QColor> colors { QColor(31, 119, 180), QColor(255, 127, 14), QColor(44, 160, 44),
                                 QColor(214, 39, 40), QColor(148, 103, 189) };
    auto ax = customPlot->axisRect();
    for (int s = 0; s < styles.size(); ++s)
    {
        QVector<double> shifted = y;
        for (double& v : shifted)
            v += 3 * s;   // stack the graphs; impulses (s = 0) start from value 0
        ax->line(x, shifted,
                 { .pen = QPen(colors[s], 1.5),
                   .name = styles[s].second,
                   .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssCircle, 5_px) })
            .setLineStyle(styles[s].first);
    }
    ax->xAxis().setRange(-0.5, 20);
    ax->yAxis().setRange(-1.5, 14);
    customPlot->legend->setVisible(true);
    // [/graphs_line_styles]
}

DOC_SNIPPET(graphs_scatter, 600, 360)
{
    // [graphs_scatter]
    using namespace QCP::Literals;
    std::mt19937 rng(1);
    std::normal_distribution<double> noise(0.0, 0.15);
    QVector<double> x(60), measured(60), modelX(300), model(300);
    for (int i = 0; i < 60; ++i)
    {
        x[i] = i / 6.0;
        measured[i] = std::exp(-x[i] / 4) * std::cos(x[i]) + noise(rng);
    }
    for (int i = 0; i < 300; ++i)
    {
        modelX[i] = i / 30.0;
        model[i] = std::exp(-modelX[i] / 4) * std::cos(modelX[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(x, measured,
             { .name = "measurement",
               .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssCircle, QColor(31, 119, 180),
                                               QColor(31, 119, 180, 60), 7_px) })
        .setLineStyle(QCPGraph::lsNone);
    ax->line(modelX, model, { .pen = QPen(QColor(214, 39, 40), 2), .name = "model" });
    customPlot->legend->setVisible(true);
    // [/graphs_scatter]
}

DOC_SNIPPET(graphs_fill_under, 600, 360)
{
    // [graphs_fill_under]
    using namespace QCP::Literals;
    QVector<double> f(400), power(400);
    for (int i = 0; i < 400; ++i)
    {
        f[i] = i / 4.0;
        power[i] = std::exp(-std::pow((f[i] - 30) / 6, 2))
                   + 0.5 * std::exp(-std::pow((f[i] - 65) / 10, 2));
    }
    auto ax = customPlot->axisRect();
    ax->line(f, power, { .width = 1.5_px })
        .setBrush(QColor(31, 119, 180, 70));   // a brush fills down to value 0
    ax->xAxis().setLabel("frequency (Hz)").setRange(0, 100);
    ax->yAxis().setLabel("power").setRange(0, 1.2);
    // [/graphs_fill_under]
}

DOC_SNIPPET(graphs_channel_fill, 600, 360)
{
    // [graphs_channel_fill]
    using namespace QCP::Literals;
    QVector<double> t(200), mean(200), upper(200), lower(200);
    for (int i = 0; i < 200; ++i)
    {
        t[i] = i / 20.0;
        mean[i] = std::sin(t[i]);
        const double spread = 0.15 + 0.05 * t[i];
        upper[i] = mean[i] + spread;
        lower[i] = mean[i] - spread;
    }
    auto ax = customPlot->axisRect();
    auto low = ax->line(t, lower, { .pen = QPen(Qt::NoPen) });
    low->removeFromLegend();
    auto high = ax->line(t, upper, { .pen = QPen(Qt::NoPen) });
    high->removeFromLegend();   // the band is the legend row, not its upper edge
    ax->fillBetween(high, low,
                    { .brush = QColor(255, 127, 14, 70), // high over low
                      .name = QStringLiteral("±1σ") });
    ax->line(t, mean, { .pen = QPen(QColor(255, 127, 14), 2), .name = "mean" });
    customPlot->legend->setVisible(true);
    // [/graphs_channel_fill]
}

DOC_CODE(fill_between_lines)
{
    // [fill_between_lines]
    using namespace QCP::Literals;
    const std::vector<double> keys { 0.0, 1.0, 2.0, 3.0 };
    auto ax = customPlot->axisRect();
    auto first = ax->line(keys, std::vector<double> { 0.8, 0.8, 0.2, 0.2 },
                          { .pen = QPen(QColor(31, 119, 180), 1.5, Qt::DashLine),
                            .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssDisc, 6_px) });
    auto second = ax->line(keys, std::vector<double> { 0.0, 0.0, 1.0, 1.0 },
                           { .pen = QPen(QColor(255, 127, 14), 1.5, Qt::DashLine),
                             .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssDisc, 6_px) });
    ax->fillBetween(first, second,
                    { .brush = QColor(44, 160, 44, 76), // first line above second
                      .belowBrush = QColor(214, 39, 40, 76) });
    ax->yAxis().setRange(-0.1, 1.1);
    // [/fill_between_lines]
}

DOC_SNIPPET(graphs_owning, 600, 360)
{
    // [graphs_owning]
    const int n = 5000;
    std::vector<double> time(n);
    std::vector<std::int16_t> counts(n);   // raw ADC counts, kept as int16
    std::mt19937 rng(42);
    std::normal_distribution<double> noise(0.0, 40.0);
    for (int i = 0; i < n; ++i)
    {
        time[i] = i * 1e-3;
        const double signal = 1000 * std::sin(2 * std::numbers::pi * 5 * time[i])
                              * std::exp(-time[i]);
        counts[i] = static_cast<std::int16_t>(signal + noise(rng));
    }
    std::vector<std::vector<std::int16_t>> columns(1);
    columns[0] = std::move(counts);
    customPlot->add<QCPGraph>()
        .setData(std::move(time), std::move(columns))   // moved in, not copied
        .setPen(QPen(QColor(31, 119, 180), 1));
    auto ax = customPlot->axisRect();
    ax->xAxis().setLabel("time (s)");
    ax->yAxis().setLabel("counts");
    // [/graphs_owning]
}

DOC_SNIPPET(graphs_view, 600, 360)
{
    // [graphs_view]
    // The graph reads these buffers at every replot: they must outlive it.
    static std::vector<double> time(1000);
    static std::vector<double> levelA(1000);
    static std::vector<double> levelB(1000);
    for (int i = 0; i < 1000; ++i)
    {
        time[i] = i * 0.01;
        levelA[i] = levelB[i] = std::tanh(std::sin(time[i]) * 3);
    }
    auto graph = customPlot->add<QCPGraph>();
    graph->viewData(std::span<const double>(time),
                    std::vector<std::span<const double>> { std::span<const double>(levelA) },
                    qcp::unowned);
    graph->setPen(QPen(QColor(44, 160, 44), 2));

    // Later: fill the second buffer, then view it. The old buffer stays untouched while the graph
    // reads it.
    for (int i = 600; i < 700; ++i)
        levelB[i] = 0;
    graph->viewData(std::span<const double>(time),
                    std::vector<std::span<const double>> { std::span<const double>(levelB) },
                    qcp::unowned);

    // [/graphs_view]
}

DOC_SNIPPET(graphs_shared, 600, 420)
{
    // [graphs_shared]
    std::vector<double> t(20000), b(20000);
    for (int i = 0; i < 20000; ++i)
    {
        t[i] = i * 0.005;
        b[i] = std::sin(t[i] / 5) + 0.2 * std::sin(t[i] * 7);
    }
    std::vector<std::vector<double>> columns(1);
    columns[0] = std::move(b);
    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(t), std::move(columns));

    auto overview = customPlot->add<QCPGraph>();
    overview->setDataSource(source);

    auto detailRect = customPlot->add<QCPAxisRect>(1, 0);
    auto detail = detailRect->add<QCPGraph>();
    detail->setDataSource(source);   // same points, no second copy

    overview->setPen(QPen(QColor(31, 119, 180), 1));
    detail->setPen(QPen(QColor(214, 39, 40), 1.5));
    detailRect->xAxis().setRange(40, 45);
    detail->rescaleValueAxis(false, true);
    // [/graphs_shared]
}

DOC_SNIPPET(graphs_scatter_color, 600, 360)
{
    // [graphs_scatter_color]
    using namespace QCP::Literals;
    const int n = 1500;
    std::vector<double> t(n), v(n);
    std::vector<double> color(n);
    std::mt19937 rng(5);
    std::normal_distribution<double> noise(0.0, 1.0);
    for (int i = 0; i < n; ++i)
    {
        t[i] = i * 0.01;
        const double residual = noise(rng);
        v[i] = std::sin(t[i]) * 3 + residual;
        color[i] = std::min(1.0, std::abs(residual) / 2.5);   // 0..1
    }
    customPlot->add<QCPGraph>()
        .setData(t, v)
        .setLineStyle(QCPGraph::lsNone)
        .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, 5_px))
        .setColorValues(std::move(color))
        .setGradient(QCPColorGradient::gpViridis);
    // [/graphs_scatter_color]
}

DOC_SNIPPET(graphs_columns, 600, 360)
{
    // [graphs_columns]
    const int n = 3000;
    std::vector<double> time(n);
    std::vector<std::vector<float>> field(3, std::vector<float>(n));
    for (int i = 0; i < n; ++i)
    {
        time[i] = i * 0.01;
        field[0][i] = static_cast<float>(5 * std::sin(time[i] / 3));
        field[1][i] = static_cast<float>(4 * std::cos(time[i] / 3));
        field[2][i] = static_cast<float>(1.5 * std::sin(time[i] * 2));
    }
    customPlot->add<QCPGraph>()
        .setData(std::move(time), std::move(field))   // one column per component
        .setName("B (nT)")
        .setComponentNames({ "Bx", "By", "Bz" })
        .setComponentPens({ QPen(QColor(31, 119, 180), 1.5), QPen(QColor(44, 160, 44), 1.5),
                            QPen(QColor(214, 39, 40), 1.5) });
    auto ax = customPlot->axisRect();
    ax->xAxis().setLabel("time (s)");
    customPlot->legend->setVisible(true);
    // [/graphs_columns]
}

DOC_SNIPPET(graphs_component_fill, 600, 300)
{
    // [graphs_component_fill]
    const int n = 400;
    std::vector<double> time(n);
    std::vector<std::vector<double>> rates(2, std::vector<double>(n));
    for (int i = 0; i < n; ++i)
    {
        time[i] = i * 0.05;
        rates[0][i] = 3 + 2 * std::sin(time[i] / 2) + std::sin(time[i] * 3);
        rates[1][i] = 2 + 1.5 * std::cos(time[i] / 3);
    }
    auto graph = customPlot->add<QCPGraph>()
        .setData(std::move(time), std::move(rates))
        .setName("count rate")
        .setComponentNames({ "protons", "electrons" })
        .setComponentPens({ QPen(QColor(31, 119, 180), 1.5), QPen(QColor(255, 127, 14), 1.5) });
    graph->setComponentFill({ .owner = 0, .target = 0.0 });   // down to 0, in the pen colour, see-through
    graph->setComponentFill({ .owner = 1, .target = 0.0, .brush = QBrush(QColor(255, 127, 14, 40)) });
    auto ax = customPlot->axisRect();
    customPlot->rescaleAxes(); // the clamp below is a range read, before the first replot
    ax->yAxis()->setRangeLower(0);
    customPlot->legend->setVisible(true);
    // [/graphs_component_fill]
}

DOC_SNIPPET(graphs_component_band, 600, 300)
{
    // [graphs_component_band]
    const int n = 300;
    std::vector<double> time(n);
    std::vector<std::vector<double>> columns(3, std::vector<double>(n));   // mean, low, high
    for (int i = 0; i < n; ++i)
    {
        time[i] = i * 0.1;
        const double spread = 0.4 + 0.3 * std::sin(time[i] / 4);
        columns[0][i] = std::sin(time[i] / 3);
        columns[1][i] = columns[0][i] - spread;
        columns[2][i] = columns[0][i] + spread;
    }
    const QColor blue(31, 119, 180);
    auto model = customPlot->add<QCPGraph>()
        .setData(std::move(time), std::move(columns))
        .setComponentNames({ "model", "low", "high" })
        .setComponentPens({ QPen(blue, 2), QPen(blue.lighter(150), 0.5), QPen(blue.lighter(150), 0.5) });
    auto ax = customPlot->axisRect();
    ax->fillBetween(model, model,
                    { .brush = QColor(31, 119, 180, 60),
                      .firstComponent = 1, .secondComponent = 2,
                      .name = QStringLiteral("±spread") }); // low up to high
    model->setComponentInLegend(1, false);  // the edges still draw, but have no legend row
    model->setComponentInLegend(2, false);
    customPlot->legend->setVisible(true);
    // [/graphs_component_band]
}

DOC_SNIPPET(graphs_error_bars, 600, 300)
{
    // [graphs_error_bars]
    using namespace QCP::Literals;
    const int n = 25;
    std::vector<double> x(n);
    std::vector<std::vector<double>> columns(3, std::vector<double>(n));   // value, lower, upper
    std::mt19937 rng(3);
    std::normal_distribution<double> noise(0.0, 0.15);
    for (int i = 0; i < n; ++i)
    {
        x[i] = i;
        const double error = 0.1 + 0.02 * i;
        columns[0][i] = std::exp(-i / 10.0) + noise(rng);
        columns[1][i] = columns[0][i] - error;   // the bounds, not the error sizes
        columns[2][i] = columns[0][i] + error;
    }
    auto measured = customPlot->add<QCPGraph>()
        .setData(std::move(x), std::move(columns))
        .setComponentNames({ "measured", "lower", "upper" })
        .setComponentLineStyle(0, QCPGraph::lsNone);
    measured->setComponentScatterStyle(0, QCPScatterStyle(QCPScatterStyle::ssDisc, 6_px));
    // also takes "lower" and "upper" out of the legend
    measured->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    measured->setComponentVisible(1, false);     // draw the bounds as bars only, not as lines
    measured->setComponentVisible(2, false);
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(-1, n);
    ax->yAxis().setRange(-0.6, 1.6);
    customPlot->legend->setVisible(true);
    // [/graphs_error_bars]
}

DOC_CODE(graphs_add_data)
{
    // [graphs_add_data]
    const double row[] = { 14.0, 8.0 };
    customPlot->add<QCPGraph>()
        .setData(std::vector<double>{ 0.0, 1.0 },
                 std::vector<std::vector<double>>{ { 10.0, 11.0 }, { 4.0, 5.0 } })
        // Appends rows to the source setData() built (double values only). Keys out of order are merged.
        .addData(QVector<double>{ 3.0, 2.0 },
                 std::vector<QVector<double>>{ { 13.0, 12.0 }, { 6.0, 7.0 } })
        // One row, one value per component.
        .addData(4.0, std::span<const double>(row, 2));
    // [/graphs_add_data]
}

DOC_CODE(graphs_feed)
{
    // [graphs_feed]
    auto graph = customPlot->add<QCPGraph>();
    const QCPGraphFeed feed = graph->feed();   // on the GUI thread

    std::unique_ptr<QThread> worker(QThread::create(
        [feed]   // the worker has its own copy
        {
            QVector<double> keys(100), values(100);
            for (int i = 0; i < 100; ++i)
            {
                keys[i] = i * 0.01;
                values[i] = std::sin(keys[i]);
            }
            feed.addData(keys, values);   // queued: it runs later, on the GUI thread
        }));
    worker->start();
    worker->wait();
    // The rows reach the graph at the next turns of the event loop.
    // [/graphs_feed]
}

DOC_CODE(graphs_range_set_data)
{
    // [graphs_range_set_data]
    const std::vector<double> keys { 0.0, 1.0, 2.0 };
    const std::array<double, 3> values { 4.0, 5.0, 6.0 };
    const auto doubled = std::views::iota(0, 3) | std::views::transform([](int i) { return 2.0 * i; });
    const std::vector<std::vector<double>> columns { { 1, 2, 3 }, { 4, 5, 6 } };

    auto ax = customPlot->axisRect();
    ax->line(keys, columns);
    customPlot->add<QCPBars>()->setData(keys, values);
    customPlot->add<QCPCurve>()->setData(keys, std::span<const double>(values), doubled);
    customPlot->add<QCPFinancial>()->setData(keys, values, doubled, values, doubled);
    customPlot->add<QCPStatisticalBox>()->setData(keys, values, values, values, values, doubled);
    auto errors = customPlot->add<QCPErrorBars>();
    errors->setData(doubled, values);
    // [/graphs_range_set_data]
}

DOC_SNIPPET(graphs_fill_to_graph, 600, 320)
{
    // [graphs_fill_to_graph]
    const int n = 241;
    std::vector<double> time(n);
    std::vector<std::vector<double>> model(1, std::vector<double>(n));
    for (int i = 0; i < n; ++i)
    {
        time[i] = i / 24.0;
        model[0][i] = 2.0 + std::sin(time[i]);
    }
    auto curve = customPlot->add<QCPGraph>()
        .setData(std::move(time), std::move(model))
        .setName("model")
        .setComponentPens({ QPen(QColor(31, 119, 180), 2) });

    // The reference has its own, coarser grid and stops at key 9.
    std::vector<double> referenceKeys { 0.0, 1.5, 3.0, 4.5, 6.0, 7.5, 9.0 };
    std::vector<double> referenceValues { 3.4, 2.7, 3.6, 3.0, 3.5, 4.0, 3.2 };
    auto reference = customPlot->add<QCPGraph>()
        .setData(referenceKeys, std::vector<std::vector<double>>{ referenceValues })
        .setName("reference")
        .setComponentPens({ QPen(QColor(214, 39, 40), 1.5) });

    // The band is cropped to 0..9 and the reference is interpolated onto the model's keys.
    auto ax = customPlot->axisRect();
    ax->fillBetween(curve, reference,
                    { .brush = QColor(214, 39, 40, 60), .name = QStringLiteral("band") });
    ax->xAxis().setLabel("time (s)");
    customPlot->legend->setVisible(true);
    // [/graphs_fill_to_graph]
}

DOC_SNIPPET(graphs_gaps, 600, 360)
{
    // [graphs_gaps]
    QVector<double> t, withNan;
    std::vector<double> keys, values;
    for (int i = 0; i <= 200; ++i)
    {
        const double x = i * 0.05;
        t.append(x);
        withNan.append(x > 3 && x < 4 ? qQNaN() : std::sin(x));   // NaN breaks the line
        if (x < 6 || x > 7.5)   // no samples at all between 6 and 7.5: a key gap
        {
            keys.push_back(x);
            values.push_back(std::sin(x) + 2.5);
        }
    }
    auto classic = customPlot->add<QCPGraph>()
        .setData(t, withNan)
        .setPen(QPen(QColor(31, 119, 180), 2))
        .setName("QCPGraph, NaN values");
    auto zeroCopy = customPlot->add<QCPGraph>()
        .setData(keys, values)
        .setPen(QPen(QColor(214, 39, 40), 2))
        .setName("QCPGraph, missing keys");
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setRange(-1.5, 5);
    customPlot->legend->setVisible(true);
    // [/graphs_gaps]
}
