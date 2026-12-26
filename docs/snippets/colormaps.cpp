#include "snippets.h"

#include <QMetaEnum>

#include <cmath>
#include <random>
#include <vector>

DOC_SNIPPET(colormaps_cells, 600, 360)
{
    // [colormaps_cells]
    auto map = customPlot->add<QCPColorMap>();
    map->data()->setSize(QCP::GridSize { 200, 150 });                             // 200 x 150 cells
    map->data()->setRange(QCP::Extent { QCPRange(-4, 4), QCPRange(-3, 3) });    // centres of the corner cells
    for (int xIndex = 0; xIndex < 200; ++xIndex)
        for (int yIndex = 0; yIndex < 150; ++yIndex)
        {
            double x, y;
            {
    const QCP::Data qcpCoord = map->data()->cellToCoord(QCP::CellIndex { xIndex, yIndex });
    x = qcpCoord.x;
    y = qcpCoord.y;
}
            map->data()->setCell(QCP::CellIndex { xIndex, yIndex }, std::sin(2 * x) * std::cos(2 * y) * std::exp(-(x * x + y * y) / 8));
        }

    customPlot->axisRect()->colorScale()->setLabel("amplitude");   // the bar sits in the rect's margin
    map->setGradient(QCPColorGradient::gpViridis);
    map->rescaleDataRange();

    customPlot->rescaleAxes();
    // [/colormaps_cells]
}

DOC_SNIPPET(colormaps_arrays, 600, 360)
{
    // [colormaps_arrays]
    const int channels = 80;
    std::vector<double> time, frequency(channels), power;
    for (int j = 0; j < channels; ++j)
        frequency[j] = 0.5 * j;                                  // 0 to 39.5 Hz
    auto addColumns = [&](int first, int last) {                 // one column every 0.5 s
        for (int i = first; i < last; ++i)
        {
            const double t = 0.5 * i;
            time.push_back(t);
            for (double f : frequency)                           // z is column after column
                power.push_back(std::exp(-std::pow(f - 20 - 10 * std::sin(t / 8), 2) / 8)
                                + 0.2 * std::exp(-f / 10));
        }
    };
    addColumns(0, 80);      // 0 to 39.5 s
    addColumns(120, 200);   // 60 to 99.5 s: nothing was recorded in between

    auto map = customPlot->add<QCPColorMap>().setData(std::move(time), std::move(frequency), std::move(power));
    map->setGradient(QCPColorGradient::gpTurbo);
    map->rescaleDataRange(true);

    auto ax = customPlot->axisRect();
    ax->xAxis()->setLabel("time [s]");
    ax->yAxis()->setLabel("frequency [Hz]");
    // [/colormaps_arrays]
}

DOC_SNIPPET(colormaps_log, 600, 360)
{
    // [colormaps_log]
    const int columns = 300, channels = 40;
    std::vector<double> time(columns), energy(channels), flux;
    for (int j = 0; j < channels; ++j)
        energy[j] = 10 * std::pow(10.0, 3.0 * j / (channels - 1));   // 10 eV to 10 keV
    for (int i = 0; i < columns; ++i)
    {
        time[i] = i;
        const double peak = 2.5 + 0.7 * std::sin(i / 30.0);         // log10 of the peak energy
        for (double e : energy)
            flux.push_back(1e6 * std::exp(-std::pow(std::log10(e) - peak, 2) / 0.1) + 1e2);
    }

    auto ax = customPlot->axisRect();
    ax->yAxis().setScale(QCPScale::log()).setTicker(QSharedPointer<QCPAxisTickerLog>::create());

    // The bar in the rect's margin, on a log z too: the map that colours through it takes that.
    auto scale = ax->colorScale().setDataScale(QCPScale::log()).setLabel("flux");
    auto scaleAxis = scale->axis();
    scaleAxis->setTicker(QSharedPointer<QCPAxisTickerLog>::create());
    scaleAxis->setNumberFormat(QCP::NumberFormat { 'e', true, false });   // 10^n labels
    scaleAxis->setNumberPrecision(0);

    auto map = customPlot->add<QCPColorMap>();
    map->setGradient(QCPColorGradient::gpInferno);
    map->setData(std::move(time), std::move(energy), std::move(flux));
    map->rescaleDataRange(true);

    ax->xAxis()->setLabel("time [s]");
    ax->yAxis()->setLabel("energy [eV]");
    customPlot->rescaleAxes();
    // [/colormaps_log]
}

DOC_CODE(colormaps_one_call)
{
    // [colormaps_one_call]
    const std::vector<double> time { 0, 1, 2 };
    const std::vector<double> frequency { 10, 20, 30, 40 };
    std::vector<double> power;                              // x-major: power[i * 4 + j]
    for (double t : time)
        for (double f : frequency)
            power.push_back(std::exp(-f / 20) * (1 + t));

    // The whole map: the data in, a viridis gradient, a log z, the rect's colour bar, and a range
    // fitted on the data because none is given.
    customPlot->axisRect()->colorMap(time, frequency, power,
                                     { .gradient = QCPColorGradient::gpViridis,
                                       .dataScale = QCPScale::log() });

    customPlot->axisRect()->xAxis()->setLabel("time [s]");
    customPlot->axisRect()->yAxis()->setLabel("frequency [Hz]");
    customPlot->rescaleAxes();
    // [/colormaps_one_call]
}

DOC_SNIPPET(colormaps_contours, 600, 360)
{
    // [colormaps_contours]
    const int size = 200;
    std::vector<double> x(size), y(size), z;
    for (int i = 0; i < size; ++i)
        x[i] = y[i] = -2 + 4.0 * i / (size - 1);
    for (double cx : x)   // z is column after column
        for (double cy : y)
            z.push_back(std::exp(-(cx * cx + cy * cy)) - 0.6 * std::exp(-((cx - 1) * (cx - 1) + (cy + 1) * (cy + 1)) * 2));

    auto map = customPlot->add<QCPColorMap>();
    map->setGradient(QCPColorGradient::gpCoolwarm);
    map->setData(std::move(x), std::move(y), std::move(z));
    map->setDataRange(QCPRange(-1, 1));
    map->setContourLevels({ -0.4, -0.2, 0.2, 0.4, 0.6, 0.8 });
    map->setContourPen(QPen(Qt::black, 1));
    map->setContourStyles({ { .level = 0.2, .pen = QPen(Qt::red, 2), .label = "zero" } });
    map->setContourLabelFormat({ .format = 'f', .precision = 1 });
    map->setContourLabelEnabled(true);   // writes each level on its line
    // [/colormaps_contours]
}

DOC_SNIPPET(colormaps_histogram2d, 600, 360)
{
    // [colormaps_histogram2d]
    std::mt19937 rng(42);
    std::normal_distribution<double> normal(0.0, 1.0);
    std::vector<double> x(200000), y(200000);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        x[i] = normal(rng);
        y[i] = 0.6 * x[i] + 0.8 * normal(rng);   // correlated with x
    }

    auto histogram = customPlot->add<QCPHistogram2D>();
    histogram->setBins(QCP::GridSize { 120, 80 });
    histogram->setGradient(QCPColorGradient::gpInferno);
    histogram->setData(std::move(x), std::move(y));
    // Counts exist only once the background binning is done.
    QObject::connect(&histogram->pipeline(), &QCPHistogramPipeline::finished, histogram,
                     [histogram] { histogram->rescaleDataRange(); });

    auto ax = customPlot->axisRect();
    ax->xAxis()->setLabel("x");
    ax->yAxis()->setLabel("y");
    // [/colormaps_histogram2d]
}

DOC_SNIPPET(colormaps_histogram2d_contours, 600, 360)
{
    // [colormaps_histogram2d_contours]
    std::mt19937 rng(8);
    std::normal_distribution<double> normal(0.0, 1.0);
    std::uniform_real_distribution<double> uniform(0.0, 10.0);
    std::vector<double> x(200000), y(200000);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        x[i] = uniform(rng);
        y[i] = std::sin(x[i]) + (0.2 + 0.05 * x[i]) * normal(rng);   // spread grows with x
    }

    auto histogram = customPlot->add<QCPHistogram2D>();
    histogram->setBins(QCP::GridSize { 60, 60 });
    histogram->setColumnNormalized(true);   // each column sums to one
    histogram->setGradient(QCPColorGradient::gpViridis);
    histogram->setContourLevels({ 0.02, 0.05 });   // in column fractions, like the colours
    histogram->setContourPen(QPen(Qt::white, 1));
    histogram->setContourLabelEnabled(true);
    histogram->setData(std::move(x), std::move(y));
    QObject::connect(&histogram->pipeline(), &QCPHistogramPipeline::finished, histogram,
                     [histogram] { histogram->rescaleDataRange(); });

    auto ax = customPlot->axisRect();
    ax->xAxis()->setLabel("x");
    ax->yAxis()->setLabel("y");
    // [/colormaps_histogram2d_contours]
}

DOC_SNIPPET(colormaps_gradients, 600, 560)
{
    // [colormaps_gradients]
    const QMetaEnum presets = QCPColorGradient::staticMetaObject.enumerator(
        QCPColorGradient::staticMetaObject.indexOfEnumerator("GradientPreset"));
    auto names = QSharedPointer<QCPAxisTickerText>::create();
    for (int i = 0; i < presets.keyCount(); ++i)
    {
        auto stripe = customPlot->add<QCPColorMap>();
        stripe->data()->setSize(QCP::GridSize { 256, 2 });
        stripe->data()->setRange(QCP::Extent { QCPRange(0, 1), QCPRange(i - 0.2, i + 0.2) });
        for (int k = 0; k < 256; ++k)
        {
            stripe->data()->setCell(QCP::CellIndex { k, 0 }, k);
            stripe->data()->setCell(QCP::CellIndex { k, 1 }, k);
        }
        stripe->setColorScale(nullptr);   // leave the rect's shared scale: one gradient per stripe
        stripe->setGradient(QCPColorGradient::GradientPreset(presets.value(i)));
        stripe->setDataRange(QCPRange(0, 255));
        names->addTick(i, presets.key(i));
    }
    auto ax = customPlot->axisRect();
    auto yAxis = ax->yAxis();
    yAxis.setTicker(names)
        .setRange(-0.6, presets.keyCount() - 0.4)
        .setRangeReversed(true);   // first preset on top
    yAxis->setTickLengthIn(QCP::PixelLength { 0 }); yAxis->setTickLengthOut(QCP::PixelLength { 0 });
    yAxis.setSubTicks(false);
    yAxis->grid()->setVisible(false);
    auto xAxis = ax->xAxis();
    xAxis->setVisible(false);
    xAxis->grid()->setVisible(false);
    xAxis.setRange(-0.01, 1.01);
    // [/colormaps_gradients]
}

DOC_SNIPPET(colormaps_interpolation, 600, 300)
{
    // [colormaps_interpolation]
    auto rightRect = customPlot->add<QCPAxisRect>(0, 1);
    const QList<QCPAxisRect*> rects { customPlot->axisRect(), rightRect };
    for (int r = 0; r < rects.size(); ++r)
    {
        auto map = rects[r]->add<QCPColorMap>();
        map->data()->setSize(QCP::GridSize { 8, 8 });
        map->data()->setRange(QCP::Extent { QCPRange(0, 7), QCPRange(0, 7) });
        for (int x = 0; x < 8; ++x)
            for (int y = 0; y < 8; ++y)
                map->data()->setCell(QCP::CellIndex { x, y }, std::sin(0.8 * x) + std::cos(0.6 * y));
        map->setGradient(QCPColorGradient::gpViridis);
        map->setInterpolate(r == 1);
        map->rescaleDataRange();
        map->rescaleAxes();
        rects[r]->xAxis().setLabel(r == 1 ? "setInterpolate(true)" : "setInterpolate(false)");
    }
    // [/colormaps_interpolation]
}

DOC_SNIPPET(colormaps_nan, 600, 360)
{
    // [colormaps_nan]
    auto map = customPlot->add<QCPColorMap>();
    map->data()->setSize(QCP::GridSize { 120, 90 });
    map->data()->setRange(QCP::Extent { QCPRange(0, 12), QCPRange(0, 9) });
    for (int xIndex = 0; xIndex < 120; ++xIndex)
        for (int yIndex = 0; yIndex < 90; ++yIndex)
        {
            double x, y;
            {
    const QCP::Data qcpCoord = map->data()->cellToCoord(QCP::CellIndex { xIndex, yIndex });
    x = qcpCoord.x;
    y = qcpCoord.y;
}
            const bool missing = std::hypot(x - 7, y - 4.5) < 2;   // a hole in the data
            map->data()->setCell(QCP::CellIndex { xIndex, yIndex }, missing ? std::nan("") : std::sin(x / 2) * std::cos(y / 3));
        }

    QCPColorGradient gradient(QCPColorGradient::gpCoolwarm);
    gradient.setNanHandling(QCPColorGradient::nhNanColor);
    gradient.setNanColor(QColor(160, 160, 160));
    map->setGradient(gradient);
    map->rescaleDataRange(true);
    customPlot->rescaleAxes();
    // [/colormaps_nan]
}

DOC_CODE(colormaps_preset)
{
    auto map = customPlot->add<QCPColorMap>();
    // [colormaps_preset]
    map->setGradient(QCPColorGradient::gpViridis);
    // [/colormaps_preset]
}

DOC_CODE(colormaps_custom_gradient)
{
    auto map = customPlot->add<QCPColorMap>();
    // [colormaps_custom_gradient]
    QCPColorGradient gradient;
    gradient.setColorStopAt(0.0, QColor(10, 10, 60));
    gradient.setColorStopAt(0.5, QColor(40, 160, 160));
    gradient.setColorStopAt(1.0, QColor(250, 250, 200));
    map->setGradient(gradient);
    // [/colormaps_custom_gradient]
}
