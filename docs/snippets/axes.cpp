#include "snippets.h"

#include <QTimeZone>

#include <cmath>
#include <numbers>
#include <tuple>

DOC_SNIPPET(axes_basics, 600, 360)
{
    // [axes_basics]
    using namespace QCP::Literals;
    QVector<double> temperature(60), depth(60);
    for (int i = 0; i < 60; ++i)
    {
        depth[i] = 10.0 * i;                                            // 0 to 590 m
        temperature[i] = 4 + 18 / (1 + std::exp((depth[i] - 150) / 40));
    }
    auto ax = customPlot->axisRect();
    ax->line(temperature, depth, { .width = 2_px });
    ax->xAxis().setLabel("temperature [°C]").setRange(0, 25);
    ax->yAxis().setLabel("depth [m]").setRange(0, 600).setRangeReversed(true); // depth grows downward
    ax->yAxis()->setPadding(QCP::PixelLength { 15 }); // extra blank space left of the label
    // [/axes_basics]
}

DOC_SNIPPET(axes_log, 600, 360)
{
    // [axes_log]
    QVector<double> frequency(200), power(200);
    for (int i = 0; i < 200; ++i)
    {
        frequency[i] = std::pow(10.0, -1 + 4.0 * i / 199);              // 0.1 Hz to 1 kHz
        power[i] = 1e3 / (1 + std::pow(frequency[i] / 2, 5.0 / 3.0));
    }
    auto ax = customPlot->axisRect();
    ax->line(frequency, power, { .pen = QPen(QColor(214, 39, 40), 2) });

    for (auto axis : { ax->xAxis(), ax->yAxis() })
    {
        axis.setScale(QCPScale::log()).setTicker(QSharedPointer<QCPAxisTickerLog>::create());
        axis->setNumberFormat(QCP::NumberFormat { 'e', true, false }); // 10^n instead of 1e+03
        axis->setNumberPrecision(0);
        axis->grid()->setSubGridVisible(true);
    }
    ax->xAxis().setLabel("frequency [Hz]");
    ax->yAxis().setLabel("power [nT²/Hz]");
    customPlot->rescaleAxes();
    // [/axes_log]
}

DOC_SNIPPET(axes_extra_axis, 600, 360)
{
    // [axes_extra_axis]
    QVector<double> hour(97), temperature(97), pressure(97), humidity(97);
    for (int i = 0; i < 97; ++i)
    {
        hour[i] = i / 4.0;                                              // one day, every 15 min
        const double phase = (hour[i] - 9) / 24 * 2 * std::numbers::pi;
        temperature[i] = 15 + 7 * std::sin(phase);
        pressure[i] = 1013 + 4 * std::cos(hour[i] / 24 * 2 * std::numbers::pi);
        humidity[i] = 60 - 20 * std::sin(phase);
    }

    auto ax = customPlot->axisRect();
    auto right = ax->axis(QCPAxis::atRight);
    right->setVisible(true);                                  // right axis
    auto humidityAxis = ax->addAxis(QCPAxis::atLeft);    // second left axis
    humidityAxis->grid()->setVisible(false);

    const QList<std::tuple<QCPHandle<QCPAxis>, QVector<double>, QColor, QString>> series {
        { ax->yAxis(), temperature, QColor(214, 39, 40), "temperature [°C]" },
        { right, pressure, QColor(31, 119, 180), "pressure [hPa]" },
        { humidityAxis, humidity, QColor(44, 160, 44), "humidity [%]" },
    };
    for (const auto& [axis, values, color, label] : series)
    {
        ax->line(hour, values, { .pen = QPen(color, 2), .valueAxis = axis });
        axis->setLabel(label);
        axis->setLabelColor(color);
        axis->setTickLabelColor(color);
    }
    ax->xAxis().setLabel("hour");
    customPlot->rescaleAxes();
    // [/axes_extra_axis]
}

DOC_SNIPPET(axes_tickers, 600, 640)
{
    // [axes_tickers]
    customPlot->plotLayout()->clear();   // one axis rect per ticker, stacked
    auto addRow = [customPlot](QSharedPointer<QCPAxisTicker> ticker, const QString& name,
                               double lower, double upper) {
        auto rect = customPlot->add<QCPAxisRect>(customPlot->plotLayout()->rowCount(), 0, false); // no default axes
        rect->setMinimumMargins(QMargins(40, 0, 40, 0));
        auto axis = rect->addAxis(QCPAxis::atBottom);
        return axis.setTicker(ticker).setRange(lower, upper).setLabel(name);
    };

    addRow(QSharedPointer<QCPAxisTicker>::create(), "QCPAxisTicker (the default)", -0.5, 12.5);

    auto dates = QSharedPointer<QCPAxisTickerDateTime>::create();
    dates->setDateTimeFormat("yyyy-MM-dd");
    dates->setTimeZone(QTimeZone(QTimeZone::UTC));
    addRow(dates, "QCPAxisTickerDateTime", 1709251200, 1709251200 + 10 * 86400);   // 1 to 11 March 2024

    addRow(QSharedPointer<QCPAxisTickerTime>::create(), "QCPAxisTickerTime", 0, 3 * 3600);

    auto logAxis = addRow(QSharedPointer<QCPAxisTickerLog>::create(), "QCPAxisTickerLog", 1e-2, 1e4);
    logAxis.setScale(QCPScale::log());
    logAxis->setNumberFormat(QCP::NumberFormat { 'e', true, false });
    logAxis->setNumberPrecision(0);

    auto days = QSharedPointer<QCPAxisTickerText>::create();
    days->setTicks({ 1, 2, 3, 4, 5, 6, 7 }, { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" });
    addRow(days, "QCPAxisTickerText", 0.5, 7.5);

    auto fixed = QSharedPointer<QCPAxisTickerFixed>::create();
    fixed->setTickStep(15);
    addRow(fixed, "QCPAxisTickerFixed (step 15)", 0, 90);

    addRow(QSharedPointer<QCPAxisTickerPi>::create(), "QCPAxisTickerPi", 0, 2 * std::numbers::pi);
    // [/axes_tickers]
}

DOC_SNIPPET(axes_latex, 600, 360)
{
    // [axes_latex]
    QVector<double> f(300), response(300);
    for (int i = 0; i < 300; ++i)
    {
        f[i] = 0.05 * i;                                                // 0 to 15 Hz
        response[i] = 1 / std::sqrt(std::pow(1 - f[i] * f[i] / 25, 2) + std::pow(0.2 * f[i] / 5, 2));
    }
    auto ax = customPlot->axisRect();
    ax->line(f, response, { .pen = QPen(QColor(148, 103, 189), 2) });

    ax->xAxis().setLabel("frequency $f$ [Hz]");
    ax->yAxis().setLabel(R"($\frac{\partial B_x}{\partial t}$ [nT$\cdot$s$^{-1}$])");
    // [/axes_latex]
}

DOC_SNIPPET(axes_long_label, 600, 300)
{
    // [axes_long_label]
    QVector<double> t(400), b(400);
    for (int i = 0; i < 400; ++i)
    {
        t[i] = 0.05 * i;
        b[i] = 12 + 3 * std::sin(t[i]) + std::sin(7.3 * t[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(t, b);
    ax->yAxis().setLabel("magnetic field magnitude, fluxgate magnetometer, GSE frame, burst mode [nT]");
    ax->xAxis().setLabel("time [s]");
    // [/axes_long_label]
}

DOC_SNIPPET(axes_linked, 600, 400)
{
    // [axes_linked]
    auto ax = customPlot->axisRect();
    auto lower = customPlot->add<QCPAxisRect>(1, 0);

    // One x axis for both rects: whichever one moves, the other follows.
    lower->xAxis().linkTo(ax->xAxis());

    QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(ax), QCPHandle<QCPLayoutElement>(lower) },
        QCP::msLeft | QCP::msRight);

    QVector<double> t(500), position(500), speed(500);
    for (int i = 0; i < 500; ++i)
    {
        t[i] = 0.02 * i;
        position[i] = std::sin(t[i]) * std::exp(-t[i] / 6);
        speed[i] = (std::cos(t[i]) - std::sin(t[i]) / 6) * std::exp(-t[i] / 6);
    }
    ax->add<QCPGraph>(t, position);
    lower->add<QCPGraph>(t, speed);
    ax->yAxis().setLabel("position").setRange(-1.1, 1.1);
    lower->yAxis().setLabel("speed").setRange(-1.1, 1.1);
    lower->xAxis().setLabel("time [s]");

    ax->xAxis().setRange(0, 10);   // the lower x axis follows
    // [/axes_linked]
}

DOC_SNIPPET(axes_secondary_units, 600, 360)
{
    // [axes_secondary_units]
    QVector<double> hour(25), celsius(25);
    for (int i = 0; i < 25; ++i)
    {
        hour[i] = i;
        celsius[i] = 12 - 6 * std::cos(2 * std::numbers::pi * i / 24);
    }
    auto ax = customPlot->axisRect();
    ax->line(hour, celsius);
    ax->xAxis().setLabel("hour");
    ax->yAxis().setLabel("temperature [°C]");

    // The right axis shows the left one's range in Fahrenheit.
    auto right = ax->axis(QCPAxis::atRight);
    right->setVisible(true);
    right.setLabel("temperature [°F]").linkTo(ax->yAxis(),
                  [](double c) { return c * 9 / 5 + 32; },     // forward
                  [](double f) { return (f - 32) * 5 / 9; });  // inverse
    customPlot->rescaleAxes();
    // [/axes_secondary_units]
}

DOC_CODE(axes_autoscale)
{
    // [axes_autoscale]
    auto ax = customPlot->axisRect();
    ax->line(std::vector<double> { 0, 1, 2 }, std::vector<double> { 0, 3, 1 });
    customPlot->replot();                     // the range fits the data on its own
    ax->xAxis().setRange(0, 1);               // an answer: x stops following
    ax->xAxis().setAutoscale(true);           // follow again, from the next replot
    // [/axes_autoscale]
}

DOC_SNIPPET(axes_rescale_margin, 600, 360)
{
    // [axes_rescale_margin]
    auto ax = customPlot->axisRect();
    ax->xAxis().setLabel("bin");
    ax->yAxis().setLabel("counts");
    ax->line(QVector<double> { 0, 1, 2, 3, 4, 5, 6 },
             QVector<double> { 2, 5, 3, 7, 4, 9, 10 },
             { .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 8 }) })
        .setLineStyle(QCPGraph::lsImpulse);

    customPlot->rescaleAxes();                 // 5 % of the span blank on each side

    ax->yAxis()->setRescaleMargin(0.1); // ten percent, on this axis only
    ax->yAxis()->rescale();
    // [/axes_rescale_margin]
}

DOC_SNIPPET(axes_categories, 600, 360)
{
    // [axes_categories]
    auto ax = customPlot->axisRect();
    ax->bar(QStringList { "apple", "pear" }, std::vector<double> { 4.0, 7.0 });
    ax->xAxis().setCategories({ "apple", "pear", "fig" });
    ax->yAxis().setLabel("count");
    customPlot->legend->setVisible(true);
    // [/axes_categories]
}
