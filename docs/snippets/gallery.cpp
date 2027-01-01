#include "snippets.h"

#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <complex>
#include <memory>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

DOC_SNIPPET(gallery_space_weather, 800, 560)
{
    // [gallery_space_weather]
    const double start = 1709251200;    // 2024-03-01 00:00 UTC
    const double shock = start + 2.5 * 3600;
    std::mt19937 rng(11);
    std::normal_distribution<double> noise(0.0, 1.0);

    // Magnetic field at 1 s: quiet solar wind, then a compressed, turbulent sheath.
    const int samples = 6 * 3600;
    std::vector<double> time(samples);
    std::vector<std::vector<float>> b(4, std::vector<float>(samples));
    double wave[3] = { 0, 0, 0 };
    for (int i = 0; i < samples; ++i)
    {
        time[i] = start + i;
        const bool after = time[i] > shock;
        const double gain = after ? 3.2 : 1.0;
        const double base[3] = { 3.0, -4.0, 1.0 };
        double magnitude = 0;
        for (int c = 0; c < 3; ++c)
        {
            wave[c] = 0.995 * wave[c] + (after ? 0.35 : 0.08) * noise(rng);   // red noise
            b[c][i] = static_cast<float>(gain * base[c] + wave[c]);
            magnitude += b[c][i] * b[c][i];
        }
        b[3][i] = static_cast<float>(std::sqrt(magnitude));
    }
    auto field = customPlot->add<QCPGraph>().setData(std::move(time), std::move(b));
    field->setComponentNames({ "Bx", "By", "Bz", "|B|" });
    field->setComponentPens({ QPen(QColor(77, 166, 255), 1), QPen(QColor(102, 204, 102), 1),
                              QPen(QColor(255, 107, 107), 1), QPen(QColor(230, 230, 230), 1.5) });
    auto fieldRect = customPlot->axisRect();

    // Ion energy spectrogram at 1 min: a cold 1 keV beam, then a hot, broad sheath.
    auto spectraRect = customPlot->add<QCPAxisRect>(1, 0);
    spectraRect->yAxis().setScale(QCPScale::log());
    const int channels = 40;
    std::vector<double> minutes, energy(channels), flux;
    for (int j = 0; j < channels; ++j)
        energy[j] = 10 * std::pow(10.0, 3.5 * j / (channels - 1));   // 10 eV to 30 keV
    for (int m = 0; m < 6 * 60; ++m)
    {
        const double t = start + 60 * m;
        const bool after = t > shock;
        minutes.push_back(t);
        for (double e : energy)
        {
            const double x = std::log10(e) - (after ? 3.3 : 3.0);
            const double width = after ? 0.3 : 0.07;
            flux.push_back((after ? 4e6 : 2e7) * std::exp(-x * x / (2 * width * width))
                           * std::exp(0.15 * noise(rng)) + 3e3 / e);
        }
    }
    auto scale = spectraRect->colorScale().setDataScale(QCPScale::log()).setLabel("flux");
    auto scaleAxis = scale->axis();
    scaleAxis->setNumberFormat({ 'e', true, false });
    scaleAxis->setNumberPrecision(0);
    auto spectra = spectraRect->add<QCPColorMap>(
            std::move(minutes), std::move(energy), std::move(flux));
    spectra->setGradient(QCPColorGradient::gpTurbo);
    spectra->rescaleDataRange();
    spectra->removeFromLegend();

    // One time axis for both panels: dates below, linked ranges, aligned margins.
    auto dates = QSharedPointer<QCPAxisTickerDateTime>::create();
    dates->setDateTimeFormat("HH:mm");
    dates->setTimeZone(QTimeZone(QTimeZone::UTC));
    auto fieldTime = fieldRect->xAxis();
    auto spectraTime = spectraRect->xAxis();
    fieldTime.setTicker(dates).setTickLabels(false);
    spectraTime.setTicker(dates).linkTo(fieldTime);   // one time range for both panels
    QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(fieldRect), QCPHandle<QCPLayoutElement>(spectraRect) },
        QCP::msLeft);

    // The shock, marked on both panels.
    for (QCPAxisRect* rect : QList<QCPAxisRect*> { fieldRect, spectraRect })
    {
        auto span = rect->add<QCPItemSpan>(Qt::Vertical);
        span->setRange(QCPRange(shock - 300, shock + 300));
        span->setBrush(QColor(255, 200, 80, 60));
        span->setBorderPen(QPen(QColor(255, 200, 80), 1));
        span->setMovable(false);
    }

    fieldRect->yAxis()->setLabel("B [nT]");
    spectraRect->yAxis()->setLabel("ions [eV]");
    spectraTime.setLabel("2024-03-01 [UTC]");
    customPlot->legend->setVisible(true);
    customPlot->legend->item(0).as<QCPGroupLegendItem>()->setExpanded(true);
    fieldRect->insetLayout()->setInsetAlignment(customPlot->legend, Qt::AlignTop | Qt::AlignLeft);
    customPlot->setTheme(QCPTheme::dark(customPlot));
    fieldRect->yAxis().setRange(-25, 40);
    // [/gallery_space_weather]
}

DOC_SNIPPET(gallery_ten_million_points, 800, 520)
{
    // [gallery_ten_million_points]
    using namespace QCP::Literals;
    const int n = 10'000'000;   // 10 000 s at 1 kHz
    std::vector<double> t(n);
    std::vector<float> v(n);
    std::minstd_rand rng(3);
    for (int i = 0; i < n; ++i)
    {
        t[i] = i * 1e-3;
        const double chirp = std::sin(2 * std::numbers::pi * t[i] * (0.5 + t[i] / 4000));
        const double envelope = 1 + 0.5 * std::sin(2 * std::numbers::pi * t[i] / 2500);
        const double jitter = rng() / double(rng.max()) - 0.5;
        const double burst = (i / 1000) % 1777 == 0 ? 2.5 : 0.0;   // rare one-second bursts
        v[i] = static_cast<float>(envelope * chirp + 0.3 * jitter + burst);
    }
    // One copy of the data, two views of it.
    std::vector<std::vector<float>> columns(1);
    columns[0] = std::move(v);
    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<float>>>(
        std::move(t), std::move(columns));

    auto overview = customPlot->add<QCPGraph>();
    overview->setDataSource(source);
    overview->setPenWidth(1_px);
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 10000);
    ax->yAxis().setRange(-2, 4.5);

    auto detailRect = customPlot->add<QCPAxisRect>(1, 0);
    auto detail = detailRect->add<QCPGraph>();
    detail->setDataSource(source);
    detail->setPen(QPen(QColor(214, 39, 40), 1.5));
    const QCPRange window(7108, 7112);   // four seconds around a burst
    detailRect->yAxis().setRange(-2, 4.5);
    detailRect->xAxis().setRange(window.lower, window.upper).setLabel("time [s]");

    // Where the detail view looks: the span follows it, and dragging the span moves the view.
    auto marker = ax->axvspan(window.lower, window.upper, { .pen = QPen(QColor(214, 39, 40), 1.5),
                                                            .brush = QColor(214, 39, 40, 60) });
    QObject::connect(detailRect->xAxis().get(), &QCPAxis::rangeChanged, marker.get(), &QCPItemSpan::setRange);
    QObject::connect(marker.get(), &QCPItemSpan::rangeChanged, detailRect->xAxis().get(),
                     qOverload<const QCPRange&>(&QCPAxis::setRange));

    auto note = customPlot->add<QCPItemText>();
    note->position->setType(QCPItemPosition::ptAxisRectRatio);
    note->position->set(QCP::AxisRatio { 0.01, 0.03 });
    note->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
    note->setText("10 000 000 samples, plotted from the caller's vectors without a copy");

    QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(ax), QCPHandle<QCPLayoutElement>(detailRect) },
        QCP::msLeft | QCP::msRight);
    // [/gallery_ten_million_points]
}

DOC_SNIPPET(gallery_orbit, 640, 560)
{
    // [gallery_orbit]
    using namespace QCP::Literals;
    // A Keplerian orbit, 1.5 x 12 Earth radii, sampled every minute: the dots bunch
    // up where the spacecraft is slow.
    const double earthRadius = 6371, mu = 398600;   // km, km^3/s^2
    const double perigee = 1.5, apogee = 12;          // Earth radii
    const double a = (perigee + apogee) / 2, e = (apogee - perigee) / (apogee + perigee);
    const double period = 2 * std::numbers::pi * std::sqrt(std::pow(a * earthRadius, 3) / mu);
    QVector<double> index, x, y, speed;
    for (double t = 0; t <= period; t += 60)
    {
        double anomaly = 2 * std::numbers::pi * t / period;   // solve Kepler's equation
        for (int k = 0; k < 20; ++k)
            anomaly -= (anomaly - e * std::sin(anomaly) - 2 * std::numbers::pi * t / period)
                       / (1 - e * std::cos(anomaly));
        index.append(index.size());
        x.append(a * (std::cos(anomaly) - e));
        y.append(a * std::sqrt(1 - e * e) * std::sin(anomaly));
        const double r = std::hypot(x.last(), y.last()) * earthRadius;
        speed.append(std::sqrt(mu * (2 / r - 1 / (a * earthRadius))));
    }

    QVector<QCPCurve*> segments;   // one short segment per minute, coloured by speed
    for (int i = 0; i + 1 < x.size(); ++i)
    {
        auto segment = customPlot->add<QCPCurve>().setData({ index[i], index[i + 1] }, { x[i], x[i + 1] }, { y[i], y[i + 1] });
        segments.append(segment);
    }
    QVector<double> hourIndex, hourX, hourY;   // a dot every hour
    for (int i = 0; i < x.size(); i += 60)
    {
        hourIndex.append(i);
        hourX.append(x[i]);
        hourY.append(y[i]);
    }
    auto hours = customPlot->add<QCPCurve>()
        .setData(hourIndex, hourX, hourY)
        .setLineStyle(QCPCurve::lsNone)
        .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, Qt::black, 6_px));

    auto earth = customPlot->add<QCPItemEllipse>();
    earth->topLeft->set(QCP::Data { -1, 1 });
    earth->bottomRight->set(QCP::Data { 1, -1 });
    earth->setPen(QPen(QColor(31, 119, 180)));
    earth->setBrush(QColor(31, 119, 180));

    auto scale = customPlot->add<QCPColorScale>(0, 1);   // a scale with no colormap: colour by hand
    scale->setLabel("speed [km/s]");
    auto recolour = [=] {   // follows the scale when it is dragged, zoomed or restyled
        for (int i = 0; i < segments.size(); ++i)
            segments[i]->setPen(QPen(QColor::fromRgba(
                scale->gradient().color(speed[i], scale->dataRange())), 4));
        customPlot->requestReplot();
    };
    QObject::connect(scale, &QCPColorScale::dataRangeChanged, customPlot, recolour);
    QObject::connect(scale, &QCPColorScale::gradientChanged, customPlot, recolour);
    scale->setGradient(QCPColorGradient::gpPlasma);
    scale->setDataRange(QCPRange(0, 10));

    auto ax = customPlot->axisRect();
    ax->xAxis().setLabel("x [Earth radii]").setRange(-13, 3);
    ax->yAxis().setLabel("y [Earth radii]").setRange(-6, 6);
    customPlot->replot();   // lays out the axis rect, so the ratio below uses its real size
    ax->yAxis()->setScaleRatio(ax->xAxis(), 1.0);
    // [/gallery_orbit]
}

DOC_SNIPPET(gallery_joint_density, 640, 640)
{
    // [gallery_joint_density]
    // Two populations, 400 000 points: the 2D histogram and both marginals.
    std::mt19937 rng(8);
    std::normal_distribution<double> normal(0.0, 1.0);
    std::vector<double> x, y;
    for (int i = 0; i < 400'000; ++i)
    {
        const double u = normal(rng), w = normal(rng);
        if (i % 5 < 3)
        {
            x.push_back(u);
            y.push_back(0.7 * u + 0.7 * w);
        }
        else
        {
            x.push_back(2.8 + 0.5 * u);
            y.push_back(2.2 + 0.4 * w);
        }
    }
    // The 2D bins span the data; the marginals use the same span and bin count.
    const int bins = 90;
    auto marginal = [&](const std::vector<double>& values) {
        const auto [low, high] = std::minmax_element(values.begin(), values.end());
        const QCPRange range(*low, *high);
        const double width = range.size() / bins;
        QVector<double> centres(bins), counts(bins, 0);
        for (int k = 0; k < bins; ++k)
            centres[k] = range.lower + (k + 0.5) * width;
        for (double v : values)
            counts[std::min(bins - 1, int((v - range.lower) / width))] += 1;
        return std::tuple { range, centres, counts };
    };
    const auto [xRange, xCentres, xCounts] = marginal(x);
    const auto [yRange, yCentres, yCounts] = marginal(y);

    auto density = customPlot->add<QCPHistogram2D>();
    density->setColorScale(nullptr);   // no colour bar: the marginals sit flush with the map
    density->setBins({ bins, bins });
    density->setGradient(QCPColorGradient::gpInferno);
    density->setData(std::move(x), std::move(y));
    QObject::connect(&density->pipeline(), &QCPHistogramPipeline::finished, density,
                     [density] { density->rescaleDataRange(); });
    auto main = customPlot->axisRect();
    main->xAxis().setRange(xRange.lower, xRange.upper);
    main->yAxis().setRange(yRange.lower, yRange.upper);

    // Marginals above and to the right, sharing the main plot's ranges. Keep the main rect's
    // handle: a row above it takes index 0, which is what axisRect() answers.
    QCPLayoutGrid* layout = customPlot->plotLayout();
    layout->insertRow(0);
    auto top = customPlot->add<QCPAxisRect>(0, 0);
    auto right = customPlot->add<QCPAxisRect>(1, 1);
    layout->setRowStretchFactors({ 1, 4 });
    layout->setColumnStretchFactors({ 4, 1 });

    auto xBars = top->add<QCPBars>(xCentres, xCounts);
    // A histogram along the value axis: the left axis is the key here, the bottom one the value.
    auto yBars = right->add<QCPBars>(right->yAxis(), right->xAxis(), yCentres, yCounts);
    xBars->setWidth(xRange.size() / bins);
    yBars->setWidth(yRange.size() / bins);
    for (QCPBars* bars : { xBars, yBars })
    {
        bars->setPen(Qt::NoPen);
        bars->setBrush(QColor(187, 55, 84));
        bars->rescaleValueAxis();
    }
    top->xAxis()->linkTo(main->xAxis());   // a pan or a zoom of one moves the other
    right->yAxis()->linkTo(main->yAxis());
    for (QCPAxis* axis : top->axes() + right->axes())
        axis->setTickLabels(false);   // the main plot carries the numbers
    top->setAutoMargins(QCP::msLeft | QCP::msRight | QCP::msTop);
    top->setMargins(QMargins(0, 0, 0, 6));
    right->setAutoMargins(QCP::msTop | QCP::msBottom | QCP::msRight);
    right->setMargins(QMargins(6, 0, 0, 0));

    QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(main), QCPHandle<QCPLayoutElement>(top) },
        QCP::msLeft | QCP::msRight); // the column
    QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(main), QCPHandle<QCPLayoutElement>(right) },
        QCP::msTop | QCP::msBottom); // the row

    main->xAxis().setLabel("x");
    main->yAxis().setLabel("y");
    // [/gallery_joint_density]
}

DOC_SNIPPET(gallery_zoom_inset, 720, 500)
{
    // [gallery_zoom_inset]
    // How long each point of the plane takes to escape, over a part of it.
    const auto mandelbrot = [](QCPAxisRect* rect, QCPRange xs, QCPRange ys)
    {
        const int nx = 480, ny = 360;
        std::vector<double> x(nx), y(ny), z;
        for (int i = 0; i < nx; ++i)
            x[i] = xs.lower + xs.size() * i / (nx - 1);
        for (int j = 0; j < ny; ++j)
            y[j] = ys.lower + ys.size() * j / (ny - 1);
        for (double cx : x)   // z is column after column
            for (double cy : y)
            {
                double a = 0, b = 0;
                int steps = 0;
                for (; steps < 200 && a * a + b * b < 4; ++steps)
                    b = 2 * std::exchange(a, a * a - b * b + cx) * b + cy;
                z.push_back(steps < 200 ? std::log(1 + steps) : 0);   // the set itself is dark
            }
        rect->colorMap(x, y, z, { .gradient = QCPColorGradient::gpInferno, .colorBar = false });
        rect->xAxis().setRange(xs.lower, xs.upper);
        rect->yAxis().setRange(ys.lower, ys.upper);
    };

    auto ax = customPlot->axisRect();
    mandelbrot(&*ax, { -2.9, 0.9 }, { -1.3, 1.3 });
    auto inset = ax->addInset(QCP::AxisRatio { 0.03, 0.04 }, QCP::AxisRatio { 0.4, 0.44 });
    mandelbrot(&*inset, { -0.79, -0.70 }, { 0.05, 0.13 });
    for (const auto& axis : inset->axes())
    {
        axis->setVisible(false);
        axis->grid()->setVisible(false);
    }
    ax->zoomIndicator(inset, { .pen = QPen(Qt::white) });   // follows a pan or a zoom of either
    // [/gallery_zoom_inset]
}

DOC_SNIPPET(gallery_contours, 640, 500)
{
    // [gallery_contours]
    // The potential of two charges and a dipole, with 16 contour lines on top.
    const int size = 300;
    std::vector<double> x(size), y(size), potential;
    for (int i = 0; i < size; ++i)
        x[i] = y[i] = -3 + 6.0 * i / (size - 1);
    const struct { double x, y, q; } charges[] = {
        { -1.2, 0.8, 1.0 }, { 1.4, -0.6, -1.0 }, { 0.4, 1.6, 0.6 }, { 0.4, 1.3, -0.6 } };
    for (double cx : x)   // z is column after column
        for (double cy : y)
        {
            double v = 0;
            for (const auto& c : charges)
                v += c.q / std::hypot(cx - c.x, cy - c.y, 0.25);   // softened near the charge
            potential.push_back(v);
        }

    auto map = customPlot->add<QCPColorMap>().setData(std::move(x), std::move(y), std::move(potential));
    map->setAutoContourLevels(16);
    map->setContourPen(QPen(QColor(255, 255, 255, 170), 1));
    map->setContourLabelFormat({ .format = 'f', .precision = 1 });
    map->setContourLabelEnabled(true);

    auto ax = customPlot->axisRect();
    ax->colorScale().setLabel("potential");   // the bar in the rect's margin
    map->setGradient(QCPColorGradient::gpCoolwarm);   // the map's gradient is the bar's
    map->setDataRange(QCPRange(-3, 3));   // symmetric, so zero is the neutral colour

    ax->xAxis().setLabel("x");
    ax->yAxis().setLabel("y");
    // [/gallery_contours]
}

DOC_SNIPPET(gallery_stock_chart, 800, 520)
{
    // [gallery_stock_chart]
    // 120 days of hourly prices: daily candles, a 20-day average, and the volume.
    const double day = 86400, start = 1704067200;   // 2024-01-01 UTC
    std::mt19937 rng(21);
    std::normal_distribution<double> step(0.02, 0.9);
    QVector<double> time, price;
    double p = 100;
    for (int h = 0; h < 120 * 24; ++h)
    {
        p = std::max(5.0, p + step(rng));
        time.append(start + h * 3600);
        price.append(p);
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
        add(start + std::floor((time[i] - start) / day + 0.5) * day, price[i]);
    auto candles = customPlot->add<QCPFinancial>();
    candles->setData(ohlc);
    candles->setChartStyle(QCPFinancial::csCandlestick);
    candles->setWidth(0.7 * day);
    candles->setTwoColored(true);
    candles->setBrushPositive(QColor(38, 166, 154));
    candles->setBrushNegative(QColor(239, 83, 80));
    candles->setPenPositive(QPen(QColor(38, 166, 154)));
    candles->setPenNegative(QPen(QColor(239, 83, 80)));
    candles->setName("price");

    QVector<double> days, average, volumeUp, volumeDown, upDays, downDays;
    std::lognormal_distribution<double> volume(0.0, 0.4);
    double sum = 0;
    int i = 0;
    const auto rows = candles->rows();
    for (auto it = rows.begin(); it != rows.end(); ++it, ++i)
    {
        sum += it->close;
        if (i >= 20)
            sum -= (it - 20)->close;
        if (i >= 19)
        {
            days.append(it->key);
            average.append(sum / 20);
        }
        const double traded = volume(rng) * (1 + std::abs(it->close - it->open) / 3);
        (it->close >= it->open ? upDays : downDays).append(it->key);
        (it->close >= it->open ? volumeUp : volumeDown).append(traded);
    }
    auto trend = customPlot->add<QCPGraph>()
        .setData(days, average)
        .setPen(QPen(QColor(255, 152, 0), 2))
        .setName("20-day average");

    customPlot->setAxisRectGrid(2, 1, { .shareX = true, .rowStretch = { 3, 1 } });
    auto volumeRect = customPlot->axisRect(1, 0);
    for (auto [keys, values, color] : { std::tuple { upDays, volumeUp, QColor(38, 166, 154, 160) },
                                        std::tuple { downDays, volumeDown, QColor(239, 83, 80, 160) } })
    {
        auto bars = volumeRect->add<QCPBars>(keys, values)
                        .setWidth(0.7 * day)
                        .setPen(Qt::NoPen)
                        .setBrush(color);
        bars->removeFromLegend();
    }
    volumeRect->yAxis().setLabel("volume [M]");

    auto dates = QSharedPointer<QCPAxisTickerDateTime>::create();
    dates->setDateTimeFormat("MMM d");
    dates->setTimeZone(QTimeZone(QTimeZone::UTC));
    auto ax = customPlot->axisRect(0, 0);
    ax->xAxis().setTicker(dates);   // both panels tick on the dates, the grid hides the upper labels
    volumeRect->xAxis()->setTicker(dates);

    ax->yAxis().setLabel("price");
    customPlot->legend->setVisible(true);
    ax->insetLayout()->setInsetAlignment(customPlot->legend, Qt::AlignTop | Qt::AlignLeft);
    customPlot->rescaleAxes(); // the range read below predates the first replot
    ax->xAxis()->scaleRange(1.03);
    // [/gallery_stock_chart]
}

DOC_SNIPPET(gallery_polar_bars, 640, 480)
{
    // [gallery_polar_bars]
    auto area = customPlot->polarArea();
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1.1);

    std::vector<double> angles, radii;
    for (double angle = 0.0; angle < 360.0; angle += 15.0)
    {
        angles.push_back(angle);
        radii.push_back(0.25 + 0.75 * std::pow(std::sin((angle + 30.0) * std::numbers::pi / 360.0), 2));
    }
    area->bar(angles, radii, { .width = 15.0, .base = 0.1, .brush = QColor(44, 160, 44) });
    area->radialAxis()->setLabel("count");
    // [/gallery_polar_bars]
}

DOC_SNIPPET(gallery_polar_heatmap, 640, 480)
{
    // [gallery_polar_heatmap]
    auto area = customPlot->polarArea();
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1);

    std::vector<double> angles, radii, values;
    for (int a = 0; a < 360; a += 6)
        angles.push_back(a);
    for (int r = 0; r <= 24; ++r)
        radii.push_back(r / 24.0);
    for (double angle : angles)
    {
        const double theta = angle * std::numbers::pi / 180.0;
        for (double radius : radii)
            values.push_back(std::exp(-((radius - 0.65) / 0.18) * ((radius - 0.65) / 0.18))
                             * (0.5 + 0.5 * std::cos(3.0 * theta)));
    }
    area->colorMap(angles, radii, values, { .gradient = QCPColorGradient::gpViridis });
    area->colorScale().setLabel("intensity");
    area->radialAxis()->setLabel("radius");
    // [/gallery_polar_heatmap]
}

DOC_SNIPPET(gallery_hexbin, 640, 460)
{
    // [gallery_hexbin]
    std::mt19937 rng(29);
    std::normal_distribution<double> noise(0.0, 1.0);
    std::vector<double> x, y, value;
    for (int cluster = 0; cluster < 4; ++cluster)
    {
        const double cx = 2.0 + 2.0 * cluster, cy = 3.0 + 1.5 * (cluster % 2);
        const int count = 1500 + 400 * cluster;
        for (int i = 0; i < count; ++i)
        {
            x.push_back(cx + 0.6 * noise(rng));
            y.push_back(cy + 0.6 * noise(rng));
            value.push_back(10.0 + 5.0 * cluster + 2.0 * noise(rng));
        }
    }
    auto ax = customPlot->axisRect();
    ax->hexbin(x, y, { .columns = 35, .minimumCount = 3, .values = value,
                       .gradient = QCPColorGradient::gpPlasma, .name = "mean signal" });
    ax->xAxis().setLabel("x").setRange(0, 10);
    ax->yAxis().setLabel("y").setRange(0, 9);
    customPlot->legend->setVisible(true);
    // [/gallery_hexbin]
}

DOC_SNIPPET(gallery_antenna_pattern, 600, 600)
{
    // [gallery_antenna_pattern]
    // 16 antennas half a wavelength apart, steered 20 degrees off broadside.
    // A Hann taper trades a wider main lobe for much lower side lobes.
    auto area = customPlot->polarArea();
    area->angularAxis()->setRange(0, 360);
    auto gainAxis = area->radialAxis();
    gainAxis->setRange(-50, 0);
    gainAxis->setLabel("gain [dB]");

    const int elements = 16;
    const double steer = 20 * std::numbers::pi / 180;
    auto pattern = [&](auto weight) {
        QVector<double> angle, gain;
        for (double d = 0; d <= 360; d += 0.25)
        {
            const double theta = d * std::numbers::pi / 180;
            std::complex<double> sum = 0, peak = 0;
            for (int n = 0; n < elements; ++n)
            {
                const double phase = std::numbers::pi * n * (std::sin(theta) - std::sin(steer));
                sum += weight(n) * std::polar(1.0, phase);
                peak += weight(n);
            }
            angle.append(d);
            gain.append(std::max(-50.0, 20 * std::log10(std::abs(sum) / std::abs(peak))));
        }
        return std::pair { angle, gain };
    };
    const auto [angle, uniform] = pattern([](int) { return 1.0; });
    const auto [_, hann] = pattern([&](int n) {
        return std::pow(std::sin(std::numbers::pi * (n + 0.5) / elements), 2);
    });

    auto plain = area->add<QCPPolarGraph>(angle, uniform);
    plain->setPen(QPen(QColor(31, 119, 180), 1.5));
    auto tapered = area->add<QCPPolarGraph>(angle, hann);
    tapered->setPen(QPen(QColor(214, 39, 40), 2));

    customPlot->plotLayout()->insertRow(0);
    customPlot->add<QCPTextElement>(0, 0, "16-element array: uniform (blue), Hann taper (red)",
                                    QFont("sans", 11));
    // [/gallery_antenna_pattern]
}

DOC_SNIPPET(gallery_fit_residuals, 680, 560)
{
    // [gallery_fit_residuals]
    using namespace QCP::Literals;
    // Measurements of a damped oscillator, the model, and the residuals in units of sigma.
    auto model = [](double t) { return 4 * std::exp(-t / 6) * std::cos(1.7 * t + 0.3); };
    std::mt19937 rng(13);
    std::normal_distribution<double> noise(0.0, 1.0);
    QVector<double> t, x, sigma, pull;
    for (int i = 0; i < 40; ++i)
    {
        t.append(0.25 + 0.4 * i);
        sigma.append(0.12 + 0.006 * i);   // the sensor gets noisier
        x.append(model(t.last()) + sigma.last() * noise(rng));
        pull.append((x.last() - model(t.last())) / sigma.last());
    }
    QVector<double> fineT, fineX;
    for (int i = 0; i <= 800; ++i)
    {
        fineT.append(i * 0.02);
        fineX.append(model(fineT.last()));
    }

    auto curve = customPlot->add<QCPGraph>()
        .setData(fineT, fineX)
        .setPen(QPen(QColor(214, 39, 40), 2))
        .setName("model");
    auto points = customPlot->add<QCPGraph>()
        .setData(t, x)
        .setLineStyle(QCPGraph::lsNone)
        .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(31, 119, 180), 6_px))
        .setName("measurements");
    auto errors = customPlot->add<QCPErrorBars>();
    errors->setDataPlottable(points);
    errors->setData(sigma);
    errors->setPen(QPen(QColor(31, 119, 180)));
    errors->removeFromLegend();

    customPlot->setAxisRectGrid(2, 1, { .shareX = true, .rowStretch = { 3, 1.2 } });
    auto residualRect = customPlot->axisRect(1, 0);
    auto band = residualRect->add<QCPItemSpan>(Qt::Horizontal);   // the 1 sigma band
    band->setRange(QCPRange(-1, 1));
    band->setBrush(QColor(127, 127, 127, 45));
    band->setBorderPen(Qt::NoPen);
    band->setMovable(false);
    auto residuals = residualRect->add<QCPGraph>()
        .setData(t, pull)
        .setLineStyle(QCPGraph::lsImpulse)
        .setPen(QPen(QColor(31, 119, 180)))
        .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(31, 119, 180), 5_px));
    residuals->removeFromLegend();

    auto ax = customPlot->axisRect(0, 0);
    ax->yAxis().setLabel(R"($x(t)$ [mm])").setRange(-4, 4.5);
    residualRect->yAxis().setLabel(R"($\Delta x / \sigma$)").setRange(-3.2, 3.2);
    residualRect->xAxis().setLabel(R"($t$ [s])").setRange(0, 16);
    customPlot->legend->setVisible(true);
    // [/gallery_fit_residuals]
}

DOC_SNIPPET(gallery_categories, 640, 400)
{
    // [gallery_categories]
    auto ax = customPlot->axisRect();
    ax->bar(QStringList { "Mercury", "Venus", "Earth", "Mars" },
            std::vector<double> { 0.39, 0.72, 1.0, 1.52 },
            { .width = 0.7, .name = "semi-major axis" });
    ax->xAxis().setCategories({ "Mercury", "Venus", "Earth", "Mars" });
    ax->yAxis().setLabel("AU");
    customPlot->legend->setVisible(true);
    ax->insetLayout()->setInsetAlignment(customPlot->legend, Qt::AlignTop | Qt::AlignLeft);
    // [/gallery_categories]
}

DOC_SNIPPET(gallery_stacked_areas, 640, 420)
{
    // [gallery_stacked_areas]
    const std::vector<double> decades { 1980, 1990, 2000, 2010, 2020 };
    const std::vector<std::vector<double>> sources { { 45, 38, 30, 22, 15 },
                                                     { 25, 28, 30, 31, 32 },
                                                     { 30, 34, 40, 47, 53 } };
    auto ax = customPlot->axisRect();
    ax->stack(decades, sources, { .names = { "coal", "gas", "clean" } });
    ax->xAxis().setLabel("decade");
    ax->yAxis().setLabel("share (%)").setRange(0, 110);
    customPlot->legend->setVisible(true);
    ax->insetLayout()->setInsetAlignment(customPlot->legend, Qt::AlignBottom | Qt::AlignLeft);
    // [/gallery_stacked_areas]
}

DOC_SNIPPET(gallery_events, 640, 400)
{
    // [gallery_events]
    std::mt19937 rng(5);
    std::normal_distribution<double> quiet(2.0, 0.3);
    std::normal_distribution<double> storm(6.0, 0.8);
    std::vector<std::vector<double>> triggers(4);
    for (int line = 0; line < 4; ++line)
        for (int i = 0; i < 60; ++i)
            triggers[std::size_t(line)].push_back(line < 2 ? quiet(rng) : storm(rng));
    auto ax = customPlot->axisRect();
    ax->events(triggers, { .offsets = { 0.0, 1.0, 2.0, 3.0 }, .length = 0.7 });
    ax->xAxis().setLabel("time [s]").setRange(0, 9);
    ax->yAxis().setLabel("trigger");
    // [/gallery_events]
}

DOC_SNIPPET(gallery_bubbles, 640, 440)
{
    // [gallery_bubbles]
    using namespace QCP::Literals;
    std::mt19937 rng(31);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::vector<double> x(60), y(60), sizes(60), values(60);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        x[i] = unit(rng) * 12.0;
        y[i] = unit(rng) * 8.0;
        sizes[i] = 5.0 + 200.0 * unit(rng) * unit(rng) * unit(rng);
        values[i] = sizes[i];
    }
    auto ax = customPlot->axisRect();
    auto bubbles = ax->bubbles(x, y, sizes,
                               { .values = values, .diameters = { 5_px, 54_px },
                                 .gradient = QCPColorGradient::gpPlasma, .name = "magnitude" });
    customPlot->legend->addSizes(bubbles, { 10, 50, 200 });
    ax->xAxis().setLabel("longitude").setRange(0, 12);
    ax->yAxis().setLabel("latitude").setRange(0, 8);
    customPlot->legend->setVisible(true);
    // [/gallery_bubbles]
}

DOC_SNIPPET(gallery_violins, 640, 420)
{
    // [gallery_violins]
    std::mt19937 rng(41);
    std::normal_distribution<double> noise(0.0, 1.0);
    std::vector<double> keys { 0, 1, 2, 3 };
    std::vector<std::vector<double>> samples(4);
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 250; ++i)
            samples[std::size_t(k)].push_back((k + 1) * 1.5 + noise(rng) * (0.3 + 0.2 * k));
    auto ax = customPlot->axisRect();
    ax->violin(keys, samples, { .width = 0.8, .median = true, .quartiles = true });
    ax->xAxis().setLabel("group");
    ax->yAxis().setLabel("response");
    // [/gallery_violins]
}

DOC_SNIPPET(gallery_quiver, 640, 440)
{
    // [gallery_quiver]
    std::vector<double> x, y, u, v;
    for (int row = 0; row <= 14; ++row)
        for (int column = 0; column <= 14; ++column)
        {
            const double px = double(row) - 7.0, py = double(column) - 7.0;
            const double radius = px * px + py * py + 1.0;
            x.push_back(px);
            y.push_back(py);
            u.push_back(-py / radius * 4.0);
            v.push_back(px / radius * 4.0);
        }
    auto ax = customPlot->axisRect();
    auto field = ax->quiver(x, y, u, v, { .unitsPerPixel = 0.05,
                                          .pivot = QCPVectorField::Pivot::Middle,
                                          .colorByLength = true,
                                          .gradient = QCPColorGradient::gpViridis });
    field->setKeyArrow(1.0, "1 unit"); // 20 pixels long
    ax->xAxis().setLabel("x").setRange(-8, 8);
    ax->yAxis().setLabel("y").setRange(-8, 8);
    customPlot->legend->setVisible(true);
    // [/gallery_quiver]
}

DOC_SNIPPET(gallery_streamlines, 640, 440)
{
    // [gallery_streamlines]
    const int n = 50;
    std::vector<double> x(n), y(n), u, v;
    for (int i = 0; i < n; ++i)
    {
        x[i] = -3.0 + 6.0 * i / (n - 1);
        y[i] = -3.0 + 6.0 * i / (n - 1);
    }
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
        {
            const double px = x[i], py = y[j];
            u.push_back(-py + 0.5 * px);
            v.push_back(px + 0.5 * py);
        }
    auto ax = customPlot->axisRect();
    ax->streamlines(x, y, u, v, { .density = 1.5, .name = "flow" });
    ax->xAxis().setLabel("x").setRange(-3, 3);
    ax->yAxis().setLabel("y").setRange(-3, 3);
    customPlot->legend->setVisible(true);
    // [/gallery_streamlines]
}

DOC_SNIPPET(gallery_weather_map, 720, 520)
{
    using namespace QCP::Literals;
    // [gallery_weather_map]
    // 160 stations scattered over the sea, around a low of 975 hPa.
    std::mt19937 rng(21);
    std::uniform_real_distribution<double> longitude(-20, 4), latitude(44, 62);
    std::vector<double> lon, lat, pressure, east, north;
    for (int i = 0; i < 160; ++i)
    {
        const double x = longitude(rng), y = latitude(rng);
        const double dx = (x + 9) * 0.6, dy = y - 54;   // a degree of longitude is shorter here
        const double distance = std::hypot(dx, dy);
        const double speed = 22 * distance * std::exp(-distance / 4);   // knots
        lon.push_back(x);
        lat.push_back(y);
        pressure.push_back(1016 - 41 * std::exp(-distance * distance / 40) + 0.25 * (54 - y));
        // Counter-clockwise around a low, and a little into it.
        east.push_back(distance > 0 ? speed * (-dy - 0.3 * dx) / distance : 0);
        north.push_back(distance > 0 ? speed * (dx - 0.3 * dy) / distance : 0);
    }

    auto ax = customPlot->axisRect();
    ax->setTitle("Sea-level pressure and wind");
    ax->tricontourf(lon, lat, pressure, { .levels = 14, .gradient = QCPColorGradient::gpViridis,
                                          .pen = QPen(QColor(255, 255, 255, 110)) });
    ax->colorScale().setLabel("pressure (hPa)");
    ax->barbs(lon, lat, east, north, { .length = 24_px, .pen = QPen(QColor(255, 255, 255), 1.2) });
    ax->xAxis().setLabel("longitude (°)");
    ax->yAxis().setLabel("latitude (°)");
    // [/gallery_weather_map]
}

DOC_SNIPPET(gallery_density, 640, 480)
{
    using namespace QCP::Literals;
    // [gallery_density]
    std::mt19937 rng(5);
    std::normal_distribution<double> spread(0, 1);
    const struct { double x, y, width, height, tilt; int count; } groups[] = {
        { 2.0, 55, 0.28, 6, 0.0, 700 }, { 4.3, 80, 0.42, 6, 8.0, 1100 } };
    std::vector<double> x, y;
    for (const auto& group : groups)
        for (int i = 0; i < group.count; ++i)
        {
            const double along = spread(rng);
            x.push_back(group.x + group.width * along);
            y.push_back(group.y + group.tilt * along * 0.4 + group.height * spread(rng));
        }

    auto ax = customPlot->axisRect();
    ax->kde(x, y, { .levels = 10, .gradient = QCPColorGradient::gpPlasma });
    auto points = ax->scatter(x, y, { .scatterStyle = { QCPScatterStyle::ssDisc, 2_px },
                                      .pen = QPen(QColor(255, 255, 255, 120)) });
    ax->crosshair({ .plottable = points });   // move the mouse: it snaps to a point
    ax->colorScale().setLabel("density");
    ax->xAxis().setLabel("eruption (min)");
    ax->yAxis().setLabel("wait until the next (min)");
    // [/gallery_density]
}

DOC_SNIPPET(gallery_energy_mix, 640, 480)
{
    // [gallery_energy_mix]
    auto area = customPlot->polarArea();
    area->pie(std::vector { 38.0, 24.0, 17.0, 13.0, 8.0 },
              { .names = { "wind", "nuclear", "gas", "hydro", "solar" },
                .explode = { 0.06, 0, 0, 0, 0 },
                .hole = 0.55,
                .shares = true });
    area->angularAxis()->setAngle(QCP::Degrees { -90 });   // begin at the top
    // [/gallery_energy_mix]
}

DOC_SNIPPET(gallery_broken_axis, 680, 460)
{
    // [gallery_broken_axis]
    const std::vector<double> day { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    const std::vector<double> flares { 3, 5, 4, 7, 6, 9, 84, 12, 8, 5, 4, 3 };
    // Two parts of one axis, at the same scale: a bar is as tall as it should be.
    const auto parts = customPlot->setBrokenY({ QCPRange(0, 15), QCPRange(78, 88) });
    for (const auto& part : parts)
        part->bar(day, flares, { .brush = QColor(230, 126, 34), .pen = QPen(Qt::NoPen), .width = 0.7 });
    parts.last()->setTitle("One storm day above all the others");
    parts.first()->xAxis().setLabel("day of the month");
    parts.first()->yAxis().setLabel("solar flares");
    // [/gallery_broken_axis]
}

DOC_SNIPPET(gallery_test_bench, 760, 620)
{
    using namespace QCP::Literals;
    // [gallery_test_bench]
    std::vector<double> time(1200), target(1200), speed(1200), current(1200), heat(1200);
    for (std::size_t i = 0; i < time.size(); ++i)
    {
        const double t = time[i] = double(i) / 100;
        target[i] = t < 1 ? 0 : t < 7 ? 3000 : 1500;
        const double since = t < 1 ? 0 : t < 7 ? t - 1 : t - 7, step = t < 1 ? 0 : t < 7 ? -3000 : 1500;
        const double ringing = step * std::exp(-1.4 * since);
        speed[i] = target[i] + ringing * std::cos(5 * since);
        current[i] = 4 + std::abs(ringing) / 150;
        heat[i] = i == 0 ? 20 : heat[i - 1] + 0.0009 * (current[i] * current[i] - 0.6 * (heat[i - 1] - 20));
    }

    customPlot->setAxisRectGrid(2, 1, { .shareX = true });
    auto top = customPlot->axisRect(0, 0), bottom = customPlot->axisRect(1, 0);
    top->line(time, target, { .pen = QPen(Qt::gray, 1, Qt::DashLine), .name = "target" });
    auto measured = top->line(time, speed, { .width = 2_px, .name = "measured" });
    bottom->line(time, current, { .name = "current (A)" });
    bottom->line(time, heat, { .name = "motor (°C)" });
    top->yAxis().setLabel("speed (rpm)");
    bottom->xAxis().setLabel("time (s)");

    // One legend per axis rect, where it covers the least data. Drag it, or click a row to hide its line.
    customPlot->legend->setVisible(true);
    for (const QCPHandle<QCPLegend>& legend : { QCPHandle<QCPLegend>(customPlot->legend),
                                               QCPHandle<QCPLegend>(bottom->addLegend()) })
    {
        legend->setPlacement(QCPLegend::Placement::Best);
        legend->setDraggable(true);
        legend->setTogglesPlottables(true);
    }
    top->crosshair({ .plottable = measured });

    const auto largest = [](const std::vector<double>& values) { return *std::max_element(values.begin(), values.end()); };
    const QList<QStringList> rows { { "", "largest", "at the end" },
                                    { "speed (rpm)", QString::number(largest(speed), 'f', 0), QString::number(speed.back(), 'f', 0) },
                                    { "current (A)", QString::number(largest(current), 'f', 1), QString::number(current.back(), 'f', 1) },
                                    { "motor (°C)", QString::number(largest(heat), 'f', 1), QString::number(heat.back(), 'f', 1) } };
    const auto table = customPlot->plotLayout()
                           ->addElement(2, 0, std::make_unique<QCPLayoutGrid>())
                           .as<QCPLayoutGrid>();
    for (int row = 0; row < rows.size(); ++row)
        for (int column = 0; column < rows[row].size(); ++column)
            table->addElement(row, column, std::make_unique<QCPTextElement>(customPlot, rows[row][column]));
    // [/gallery_test_bench]
}
