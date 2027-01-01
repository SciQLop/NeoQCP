#include "snippets.h"

#include <cmath>
#include <memory>
#include <numbers>
#include <random>
#include <vector>

DOC_SNIPPET(plottables_curve, 480, 420)
{
    // [plottables_curve]
    const int n = 600;
    QVector<double> t(n), x(n), y(n);
    for (int i = 0; i < n; ++i)
    {
        t[i] = 2 * std::numbers::pi * i / (n - 1);
        x[i] = std::sin(3 * t[i]);
        y[i] = std::sin(4 * t[i]);
    }
    auto ax = customPlot->axisRect();
    ax->curve(t, x, y, { .pen = QPen(QColor(148, 103, 189), 2) });
    ax->xAxis().setRange(-1.2, 1.2);
    ax->yAxis().setRange(-1.2, 1.2);
    // [/plottables_curve]
}

DOC_SNIPPET(plottables_bars_grouped, 600, 360)
{
    // [plottables_bars_grouped]
    const QVector<double> keys { 1, 2, 3, 4, 5 };
    const QList<QVector<double>> values { { 12, 15, 9, 14, 11 },
                                          { 8, 11, 13, 10, 7 },
                                          { 5, 6, 8, 12, 9 } };
    const QStringList names { "2023", "2024", "2025" };
    const QList<QColor> colors { QColor(31, 119, 180), QColor(255, 127, 14), QColor(44, 160, 44) };
    auto group = customPlot->add<QCPBarsGroup>();
    auto ax = customPlot->axisRect();
    for (int s = 0; s < values.size(); ++s)
    {
        ax->bar(keys, values[s], { .brush = colors[s],
                                   .pen = QPen(Qt::NoPen),
                                   .width = 0.25,
                                   .name = names[s] })
            .setBarsGroup(group);
    }
    auto ticker = QSharedPointer<QCPAxisTickerText>::create();
    ticker->setTicks(keys, { "Mon", "Tue", "Wed", "Thu", "Fri" });
    ax->xAxis().setTicker(ticker).setRange(0.4, 5.6);
    ax->yAxis().setRange(0, 17);
    customPlot->legend->setVisible(true);
    // [/plottables_bars_grouped]
}

DOC_SNIPPET(plottables_bars_stacked, 600, 360)
{
    // [plottables_bars_stacked]
    const QVector<double> years { 2019, 2020, 2021, 2022, 2023, 2024 };
    const QVector<double> fossilShare { 62, 58, 57, 54, 50, 46 };
    const QVector<double> nuclearShare { 18, 19, 18, 17, 18, 18 };
    const QVector<double> renewableShare { 20, 23, 25, 29, 32, 36 };
    auto ax = customPlot->axisRect();
    auto fossil = ax->bar(years, fossilShare, { .brush = QColor(127, 127, 127),
                                                .pen = QPen(Qt::NoPen),
                                                .name = "fossil" });
    auto nuclear = ax->bar(years, nuclearShare, { .brush = QColor(255, 127, 14),
                                                  .pen = QPen(Qt::NoPen),
                                                  .name = "nuclear" })
                       .moveAbove(fossil);
    auto renewable = ax->bar(years, renewableShare, { .brush = QColor(44, 160, 44),
                                                      .pen = QPen(Qt::NoPen),
                                                      .name = "renewable" })
                         .moveAbove(nuclear);
    ax->xAxis().setRange(2018.4, 2024.6);
    ax->yAxis().setLabel("share (%)").setRange(0, 135);   // headroom for the legend
    customPlot->legend->setVisible(true);
    // [/plottables_bars_stacked]
}

DOC_SNIPPET(plottables_financial, 600, 360)
{
    // [plottables_financial]
    std::mt19937 rng(7);
    std::normal_distribution<double> step(0.0, 0.6);
    QVector<double> time(30 * 24), price(30 * 24);
    double p = 100;
    for (int i = 0; i < time.size(); ++i)
    {
        time[i] = i / 24.0;
        p += step(rng);
        price[i] = p;
    }
    QVector<QCPFinancialData> ohlc;
    const auto add = [&ohlc](double key, double value)
    {
        if (ohlc.isEmpty() || ohlc.last().key != key)
            ohlc.append(QCPFinancialData { key, value, value, value, value });
        QCPFinancialData& row = ohlc.last();
        row.high = std::max(row.high, value);
        row.low = std::min(row.low, value);
        row.close = value;
    };
    for (qsizetype i = 0; i < time.size(); ++i)
        add(std::floor(time[i] + 0.5), price[i]);   // one bin per day
    auto candles = customPlot->add<QCPFinancial>();
    candles->setData(ohlc);
    candles->setChartStyle(QCPFinancial::csCandlestick);
    candles->setWidth(0.6);
    auto ax = customPlot->axisRect();
    ax->xAxis().setLabel("day");
    customPlot->rescaleAxes(); // the range read below predates the first replot
    ax->xAxis()->scaleRange(1.05);
    // [/plottables_financial]
}

DOC_SNIPPET(plottables_error_bars, 600, 360)
{
    // [plottables_error_bars]
    using namespace QCP::Literals;
    std::mt19937 rng(3);
    std::normal_distribution<double> noise(0.0, 1.0);
    QVector<double> x(12), y(12), error(12);
    for (int i = 0; i < 12; ++i)
    {
        x[i] = i + 1;
        error[i] = 0.3 + 0.08 * i;
        y[i] = 0.5 * x[i] + noise(rng) * error[i];
    }
    auto points = customPlot->add<QCPGraph>()
        .setData(x, y)
        .setLineStyle(QCPGraph::lsNone)
        .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(31, 119, 180), 7_px));
    auto errors = customPlot->add<QCPErrorBars>();
    errors->removeFromLegend();
    errors->setDataPlottable(points);
    errors->setData(error);   // error[i] belongs to point i, the same above and below
    errors->setPen(QPen(QColor(31, 119, 180)));
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 13);
    // [/plottables_error_bars]
}

DOC_SNIPPET(plottables_statistical_box, 600, 360)
{
    // [plottables_statistical_box]
    auto boxes = customPlot->add<QCPStatisticalBox>().setBrush(QColor(31, 119, 180, 70));
    //             key  min  Q1   median  Q3   max  outliers
    boxes->addData(QCPStatisticalBoxData { .key = 1, .minimum = 1.1, .lowerQuartile = 1.9,
                                           .median = 2.25, .upperQuartile = 2.7, .maximum = 3.4 });
    boxes->addData(QCPStatisticalBoxData { .key = 2, .minimum = 0.8, .lowerQuartile = 1.5,
                                           .median = 1.9, .upperQuartile = 2.3, .maximum = 3.0 }, { 4.1, 4.4 });
    boxes->addData(QCPStatisticalBoxData { .key = 3, .minimum = 1.6, .lowerQuartile = 2.5,
                                           .median = 3.1, .upperQuartile = 3.6, .maximum = 4.6 }, { 0.6 });
    auto ticker = QSharedPointer<QCPAxisTickerText>::create();
    ticker->setTicks({ 1, 2, 3 }, { "sensor A", "sensor B", "sensor C" });
    auto ax = customPlot->axisRect();
    ax->xAxis().setTicker(ticker);
    ax->xAxis().setRange(0.4, 3.6);
    ax->yAxis().setLabel("response time (ms)").setRange(0, 5);
    // [/plottables_statistical_box]
}

DOC_SNIPPET(plottables_waterfall, 600, 420)
{
    // [plottables_waterfall]
    const int n = 400, traces = 10;
    std::vector<double> frequency(n);
    std::vector<std::vector<double>> spectra(traces, std::vector<double>(n));
    for (int i = 0; i < n; ++i)
    {
        frequency[i] = i * 0.25;
        for (int k = 0; k < traces; ++k)
        {
            const double peak = 25 + 4 * k;   // the main line drifts from trace to trace
            spectra[k][i] = std::exp(-std::pow((frequency[i] - peak) / 3, 2))
                            + 0.3 * std::exp(-std::pow((frequency[i] - 75) / 6, 2));
        }
    }
    auto waterfall = customPlot->add<QCPWaterfallGraph>().setData(std::move(frequency), std::move(spectra));
    waterfall->setUniformSpacing(1.0);   // trace k sits at value k
    waterfall->setGain(0.8);             // each normalised trace spans 0.8 of a step
    QList<QColor> colors;
    for (int k = 0; k < traces; ++k)
        colors << QColor::fromHsvF(0.6 - 0.6 * k / (traces - 1), 0.8, 0.75);
    waterfall->setComponentColors(colors);
    auto ax = customPlot->axisRect();
    ax->xAxis().setLabel("frequency (Hz)");
    ax->yAxis().setLabel("trace");
    // [/plottables_waterfall]
}

DOC_SNIPPET(plottables_intervals, 600, 240)
{
    // [plottables_intervals]
    auto lanes = customPlot->add<QCPLaneLayout>();
    lanes->setLaneHeight(24);
    const QVector<int> lane = lanes->laneIndices({ "Probe A", "Probe B", "Ground" });

    qcp::intervals::Columns c;
    c.start = { 1, 5.5, 12, 2, 8, 9, 15, 3, 11 };
    c.stop = { 4.5, 9, 16, 6, 10.5, 13, 18, 7, 17 };
    c.lane = { lane[0], lane[0], lane[0], lane[1], lane[1], lane[1], lane[1], lane[2], lane[2] };
    c.category = { 0, 1, 0, 1, 0, 2, 0, 2, 1 };
    c.ids = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    c.labels = { "", "orbit 12", "", "", "", "cal", "", "pass 1", "pass 2" };

    auto timeline = customPlot->add<QCPIntervals>(lanes);
    timeline->setCategoryNames({ "burst", "survey", "calibration" });
    timeline->setStackMode(QCPIntervals::StackMode::Time);   // overlaps go to a second row
    timeline->setData(std::move(c));

    auto ax = customPlot->axisRect();
    ax->yAxis()->setVisible(false);
    ax->xAxis().setLabel("time (h)").setRange(-4, 20);
    customPlot->legend->setVisible(true);
    ax->insetLayout()->setInsetAlignment(customPlot->legend, Qt::AlignBottom | Qt::AlignRight);
    // [/plottables_intervals]
}

DOC_CODE(plottables_intervals_data)
{
    // [plottables_intervals_data]
    auto lanes = customPlot->add<QCPLaneLayout>();
    const int lane = lanes->laneIndex("extra");
    auto timeline = customPlot->axisRect()->add<QCPIntervals>(lanes);
    qcp::intervals::Columns rows;
    rows.start = { 10.0, 40.0 };
    rows.stop = { 20.0, 50.0 };
    rows.lane = { lane, lane };
    rows.category = { 0, 0 };
    rows.ids = { 1, 2 };
    timeline->setData(std::move(rows));
    qcp::intervals::Columns extra;
    extra.start = { 25.0 };
    extra.stop = { 35.0 };
    extra.lane = { lane };
    extra.category = { 0 };
    extra.ids = { 3 };
    timeline->addData(std::move(extra));
    timeline->removeDataBefore(20.0);
    timeline->removeDataAfter(45.0);
    timeline->removeData(25.0, 35.0);
    // [/plottables_intervals_data]
}

DOC_CODE(plottables_intervals_vertical)
{
    // [plottables_intervals_vertical]
    auto lanes = customPlot->add<QCPLaneLayout>();
    const int lane = lanes->laneIndex("A");
    auto ax = customPlot->axisRect();
    auto timeline = ax->add<QCPIntervals>(ax->yAxis(), ax->xAxis(), lanes);
    qcp::intervals::Columns rows;
    rows.start = { 10.0, 40.0 };
    rows.stop = { 20.0, 50.0 };
    rows.lane = { lane, lane };
    rows.category = { 0, 0 };
    rows.ids = { 1, 2 };
    timeline->setData(std::move(rows));
    // [/plottables_intervals_vertical]
}

DOC_SNIPPET(plottables_histogram, 600, 320)
{
    // [plottables_histogram]
    std::mt19937 rng(7);
    std::normal_distribution<double> quiet(0.0, 1.0), active(1.5, 0.6);
    const int n = 20000;
    std::vector<std::vector<double>> samples(2, std::vector<double>(n));
    for (int i = 0; i < n; ++i)
    {
        samples[0][i] = quiet(rng);
        samples[1][i] = active(rng);
    }

    auto histogram = customPlot->add<QCPHistogram>().setName("quiet / active");
    histogram->setBins(60);
    histogram->setStyle(QCPHistogram::Style::Step);
    histogram->setNormalization(QCP::HistogramNormalization::Density);
    histogram->setData(std::move(samples));   // one histogram per column, on shared bins
    auto ax = customPlot->axisRect();
    ax->xAxis().setLabel("value");
    ax->yAxis().setLabel("density");
    customPlot->legend->setVisible(true);
    // [/plottables_histogram]
}

DOC_SNIPPET(plottables_histogram_log, 600, 320)
{
    // [plottables_histogram_log]
    std::mt19937 rng(11);
    std::lognormal_distribution<double> energy(3.0, 1.2);
    const int n = 50000;
    std::vector<double> samples(n);
    for (double& sample : samples)
        sample = energy(rng);

    auto ax = customPlot->axisRect();
    ax->xAxis().setScale(QCPScale::log());   // the bins follow the key axis
    auto histogram = customPlot->add<QCPHistogram>();
    histogram->setBins(40);
    histogram->setFixedRange(QCPRange(1, 1e4));   // values outside are not counted
    histogram->setColumnColors({ QColor(44, 160, 44) });
    histogram->setData(samples);
    ax->xAxis().setLabel("energy (eV)");
    ax->yAxis().setLabel("count");
    // [/plottables_histogram_log]
}

DOC_CODE(plottables_histogram_binned)
{
    // [plottables_histogram_binned]
    auto histogram = customPlot->add<QCPHistogram>();
    // 4 bins need 5 edges. One list of heights per column.
    histogram->setBinned({ 0, 1, 2, 4, 8 }, { { 3, 7, 5, 1 }, { 1, 4, 6, 2 } });
    // [/plottables_histogram_binned]
}

DOC_SNIPPET(plottables_stacked_areas, 600, 360)
{
    // [plottables_stacked_areas]
    const std::vector<double> months { 1, 2, 3, 4, 5, 6 };
    const std::vector<std::vector<double>> shares { { 40, 38, 35, 30, 26, 22 },
                                                    { 30, 32, 35, 38, 41, 44 },
                                                    { 30, 30, 30, 32, 33, 34 } };
    auto ax = customPlot->axisRect();
    ax->stack(months, shares, { .names = { "coal", "gas", "clean" } });
    ax->xAxis().setLabel("month");
    ax->yAxis().setLabel("share (%)");
    customPlot->legend->setVisible(true);
    ax->insetLayout()->setInsetAlignment(customPlot->legend, Qt::AlignBottom | Qt::AlignLeft);
    // [/plottables_stacked_areas]
}

DOC_SNIPPET(plottables_events, 600, 360)
{
    // [plottables_events]
    std::mt19937 rng(11);
    std::uniform_real_distribution<double> moment(0.0, 10.0);
    std::vector<std::vector<double>> bursts(3);
    for (int line = 0; line < 3; ++line)
        for (int i = 0; i < 40 + 20 * line; ++i)
            bursts[std::size_t(line)].push_back(moment(rng));
    auto ax = customPlot->axisRect();
    ax->events(bursts, { .offsets = { 0.0, 1.0, 2.0 }, .length = 0.7 });
    ax->xAxis().setLabel("time [s]");
    ax->yAxis().setLabel("detector");
    // [/plottables_events]
}

DOC_SNIPPET(plottables_bubbles, 600, 360)
{
    // [plottables_bubbles]
    using namespace QCP::Literals;
    std::mt19937 rng(23);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::vector<double> x(80), y(80), sizes(80), values(80);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        x[i] = unit(rng) * 10.0;
        y[i] = unit(rng) * 10.0;
        sizes[i] = 1.0 + 99.0 * unit(rng) * unit(rng);
        values[i] = unit(rng);
    }
    auto ax = customPlot->axisRect();
    auto bubbles = ax->bubbles(x, y, sizes,
                               { .values = values, .diameters = { 4_px, 40_px },
                                 .gradient = QCPColorGradient::gpViridis, .name = "samples" });
    customPlot->legend->addSizes(bubbles, { 10, 50, 100 });
    ax->xAxis().setLabel("x");
    ax->yAxis().setLabel("y");
    customPlot->legend->setVisible(true);
    // [/plottables_bubbles]
}

DOC_SNIPPET(plottables_polar_bars, 600, 420)
{
    // [plottables_polar_bars]
    auto area = customPlot->polarArea();
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1.2);

    std::vector<double> angles, radii;
    for (double angle = 10.0; angle <= 350.0; angle += 20.0)
    {
        angles.push_back(angle);
        radii.push_back(0.35 + 0.55 * std::abs(std::cos(angle * std::numbers::pi / 180.0)));
    }
    area->bar(angles, radii, { .width = 16.0, .base = 0.15,
                               .brush = QColor(31, 119, 180) });
    area->radialAxis()->setLabel("response");
    // [/plottables_polar_bars]
}

DOC_SNIPPET(plottables_polar_colormap, 600, 420)
{
    // [plottables_polar_colormap]
    auto area = customPlot->polarArea();
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1);

    std::vector<double> angles, radii, values;
    for (int a = 0; a < 360; a += 10)
        angles.push_back(a);
    for (int r = 0; r <= 10; ++r)
        radii.push_back(0.1 * r);
    for (double angle : angles)
    {
        const double theta = angle * std::numbers::pi / 180.0;
        for (double radius : radii)
            values.push_back(radius * std::sin(2.0 * theta - radius * 3.0));
    }
    area->colorMap(angles, radii, values, { .gradient = QCPColorGradient::gpViridis });
    area->colorScale().setLabel("amplitude");
    area->radialAxis()->setLabel("radius");
    // [/plottables_polar_colormap]
}

DOC_SNIPPET(plottables_hexbin, 600, 360)
{
    // [plottables_hexbin]
    std::mt19937 rng(17);
    std::normal_distribution<double> a(3.0, 0.8), b(6.0, 0.5), noise(0.0, 0.15);
    std::vector<double> x(4000), y(4000);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        if (i % 2 == 0)
        {
            x[i] = a(rng);
            y[i] = a(rng);
        }
        else
        {
            x[i] = b(rng);
            y[i] = b(rng);
        }
        x[i] += noise(rng);
        y[i] += noise(rng);
    }
    auto ax = customPlot->axisRect();
    ax->hexbin(x, y, { .columns = 40, .minimumCount = 1,
                       .gradient = QCPColorGradient::gpViridis });
    ax->xAxis().setLabel("x").setRange(0, 10);
    ax->yAxis().setLabel("y").setRange(0, 10);
    // [/plottables_hexbin]
}

DOC_SNIPPET(plottables_kde, 600, 360)
{
    using namespace QCP::Literals;
    // [plottables_kde]
    std::mt19937 rng(3);
    std::normal_distribution<double> spread(0, 1);
    std::vector<double> x, y;
    for (int i = 0; i < 400; ++i)
    {
        const double along = spread(rng), across = 0.4 * spread(rng);
        x.push_back(i % 3 ? along : 4 + across);
        y.push_back(i % 3 ? along + across : 3 * across);
    }

    auto ax = customPlot->axisRect();
    ax->kde(x, y, { .levels = 9, .bandwidth = 0.25 });
    ax->scatter(x, y, { .scatterStyle = { QCPScatterStyle::ssDisc, 2_px }, .pen = QPen(Qt::white) });
    // [/plottables_kde]
}

DOC_SNIPPET(plottables_violins, 600, 360)
{
    // [plottables_violins]
    std::mt19937 rng(19);
    std::normal_distribution<double> a(2.0, 0.5), b(3.2, 0.9), c(4.0, 0.3);
    std::vector<double> keys { 0, 1, 2 };
    std::vector<std::vector<double>> samples(3);
    for (int i = 0; i < 300; ++i)
    {
        samples[0].push_back(a(rng));
        samples[1].push_back(b(rng));
        samples[2].push_back(c(rng));
    }
    auto ax = customPlot->axisRect();
    ax->violin(keys, samples, { .width = 0.8, .median = true, .quartiles = true, .extrema = true });
    ax->xAxis().setLabel("week");
    ax->yAxis().setLabel("value");
    // [/plottables_violins]
}

DOC_SNIPPET(plottables_barbs, 600, 400)
{
    using namespace QCP::Literals;
    // [plottables_barbs]
    std::vector<double> x, y, u, v;
    for (int i = -4; i <= 4; ++i)
        for (int j = -3; j <= 3; ++j)
        {
            const double distance = std::hypot(i, j), speed = 75 * distance * std::exp(-distance / 1.5);
            x.push_back(i);
            y.push_back(j);
            u.push_back(distance > 0 ? -speed * j / distance : 0);
            v.push_back(distance > 0 ? speed * i / distance : 0);
        }
    auto ax = customPlot->axisRect();
    ax->barbs(x, y, u, v, { .length = 34_px });
    ax->xAxis()->setRange(-5, 5);
    ax->yAxis()->setRange(-4, 4);
    // [/plottables_barbs]
}

DOC_SNIPPET(plottables_pie, 600, 400)
{
    // [plottables_pie]
    auto area = customPlot->polarArea();
    area->pie(std::vector { 45.0, 30.0, 15.0, 10.0 },
              { .names = { "wind", "nuclear", "hydro", "solar" }, .explode = { 0, 0, 0, 0.1 }, .shares = true });
    area->angularAxis()->setAngle(QCP::Degrees { -90 }); // begin at the top
    // [/plottables_pie]
}

DOC_SNIPPET(plottables_quiver, 600, 360)
{
    // [plottables_quiver]
    std::vector<double> x, y, u, v;
    for (int row = 0; row <= 10; ++row)
        for (int column = 0; column <= 10; ++column)
        {
            const double px = double(row) - 5.0, py = double(column) - 5.0;
            x.push_back(px);
            y.push_back(py);
            u.push_back(-py);
            v.push_back(px);
        }
    auto ax = customPlot->axisRect();
    ax->quiver(x, y, u, v, { .unitsPerPixel = 0.25,
                             .pivot = QCPVectorField::Pivot::Middle,
                             .colorByLength = true,
                             .gradient = QCPColorGradient::gpViridis });
    ax->xAxis().setLabel("x");
    ax->yAxis().setLabel("y");
    // [/plottables_quiver]
}

DOC_SNIPPET(plottables_streamlines, 600, 360)
{
    // [plottables_streamlines]
    const int n = 40;
    std::vector<double> x(n), y(n), u, v;
    for (int i = 0; i < n; ++i)
    {
        x[i] = -2.0 + 4.0 * i / (n - 1);
        y[i] = -2.0 + 4.0 * i / (n - 1);
    }
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
        {
            u.push_back(-y[j]);
            v.push_back(x[i]);
        }
    auto ax = customPlot->axisRect();
    ax->streamlines(x, y, u, v, { .density = 1.5 });
    ax->xAxis().setLabel("x");
    ax->yAxis().setLabel("y");
    // [/plottables_streamlines]
}
