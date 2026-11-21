#include "snippets.h"

#include <QTimeZone>

#include <cmath>
#include <numbers>
#include <tuple>

DOC_SNIPPET(axes_basics, 600, 360)
{
    // [axes_basics]
    QVector<double> temperature(60), depth(60);
    for (int i = 0; i < 60; ++i)
    {
        depth[i] = 10.0 * i;                                            // 0 to 590 m
        temperature[i] = 4 + 18 / (1 + std::exp((depth[i] - 150) / 40));
    }
    auto profile = customPlot->add<QCPGraph>()
        .setData(temperature, depth)
        .setPen(QPen(QColor(31, 119, 180), 2));

    customPlot->axisRect()->xAxis()->setLabel("temperature [°C]");
    customPlot->axisRect()->xAxis()->setRange(0, 25);
    customPlot->axisRect()->yAxis()->setLabel("depth [m]");
    customPlot->axisRect()->yAxis()->setRange(0, 600);
    customPlot->axisRect()->yAxis()->setRangeReversed(true);   // depth grows downward
    customPlot->axisRect()->yAxis()->setPadding(15);           // extra blank space left of the label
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
    auto spectrum = customPlot->add<QCPGraph>()
        .setData(frequency, power)
        .setPen(QPen(QColor(214, 39, 40), 2));

    for (QCPAxis* axis : { customPlot->axisRect()->xAxis(), customPlot->axisRect()->yAxis() })
    {
        axis->setScale(QCPScale::log());
        axis->setTicker(QSharedPointer<QCPAxisTickerLog>::create());
        axis->setNumberFormat("eb");      // 10^n instead of 1e+03
        axis->setNumberPrecision(0);
        axis->grid()->setSubGridVisible(true);
    }
    customPlot->axisRect()->xAxis()->setLabel("frequency [Hz]");
    customPlot->axisRect()->yAxis()->setLabel("power [nT²/Hz]");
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

    customPlot->axisRect()->axis(QCPAxis::atRight)->setVisible(true);                                   // right axis
    QCPAxis* humidityAxis = customPlot->axisRect()->addAxis(QCPAxis::atLeft);   // second left axis
    humidityAxis->grid()->setVisible(false);

    const QList<std::tuple<QCPAxis*, QVector<double>, QColor, QString>> series {
        { customPlot->axisRect()->yAxis(), temperature, QColor(214, 39, 40), "temperature [°C]" },
        { customPlot->axisRect()->axis(QCPAxis::atRight), pressure, QColor(31, 119, 180), "pressure [hPa]" },
        { humidityAxis, humidity, QColor(44, 160, 44), "humidity [%]" },
    };
    for (const auto& [axis, values, color, label] : series)
    {
        auto graph = customPlot->add<QCPGraph>().setAxes(customPlot->axisRect()->xAxis(), axis)
            .setData(hour, values)
            .setPen(QPen(color, 2));
        axis->setLabel(label);
        axis->setLabelColor(color);
        axis->setTickLabelColor(color);
    }
    customPlot->axisRect()->xAxis()->setLabel("hour");
    customPlot->rescaleAxes();
    // [/axes_extra_axis]
}

DOC_SNIPPET(axes_tickers, 600, 640)
{
    // [axes_tickers]
    customPlot->plotLayout()->clear();   // one axis rect per ticker, stacked
    auto addRow = [customPlot](QSharedPointer<QCPAxisTicker> ticker, const QString& name,
                               double lower, double upper) {
        auto* rect = new QCPAxisRect(customPlot, false);    // no default axes
        rect->setMinimumMargins(QMargins(40, 0, 40, 0));
        QCPAxis* axis = rect->addAxis(QCPAxis::atBottom);
        axis->setTicker(ticker);
        axis->setRange(lower, upper);
        axis->setLabel(name);
        customPlot->plotLayout()->addElement(customPlot->plotLayout()->rowCount(), 0, rect);
        return axis;
    };

    addRow(QSharedPointer<QCPAxisTicker>::create(), "QCPAxisTicker (the default)", -0.5, 12.5);

    auto dates = QSharedPointer<QCPAxisTickerDateTime>::create();
    dates->setDateTimeFormat("yyyy-MM-dd");
    dates->setTimeZone(QTimeZone(QTimeZone::UTC));
    addRow(dates, "QCPAxisTickerDateTime", 1709251200, 1709251200 + 10 * 86400);   // 1 to 11 March 2024

    addRow(QSharedPointer<QCPAxisTickerTime>::create(), "QCPAxisTickerTime", 0, 3 * 3600);

    QCPAxis* logAxis = addRow(QSharedPointer<QCPAxisTickerLog>::create(), "QCPAxisTickerLog", 1e-2, 1e4);
    logAxis->setScale(QCPScale::log());
    logAxis->setNumberFormat("eb");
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
    customPlot->axisRect()->line(f, response, { .pen = QPen(QColor(148, 103, 189), 2) });

    customPlot->axisRect()->xAxis()->setLabel("frequency $f$ [Hz]");
    customPlot->axisRect()->yAxis()->setLabel(R"($\frac{\partial B_x}{\partial t}$ [nT$\cdot$s$^{-1}$])");
    customPlot->rescaleAxes();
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
    customPlot->axisRect()->line(t, b);
    customPlot->axisRect()->yAxis()->setLabel(
        "magnetic field magnitude, fluxgate magnetometer, GSE frame, burst mode [nT]");
    customPlot->axisRect()->xAxis()->setLabel("time [s]");
    customPlot->rescaleAxes();
    // [/axes_long_label]
}

DOC_SNIPPET(axes_linked, 600, 400)
{
    // [axes_linked]
    auto* lowerRect = new QCPAxisRect(customPlot);
    customPlot->plotLayout()->addElement(1, 0, lowerRect);
    QCPAxis* upperX = customPlot->axisRect()->xAxis();
    QCPAxis* lowerX = lowerRect->axis(QCPAxis::atBottom);

    // Whichever x axis moves, the other one follows.
    QObject::connect(upperX, &QCPAxis::rangeChanged,
                     lowerX, QOverload<const QCPRange&>::of(&QCPAxis::setRange));
    QObject::connect(lowerX, &QCPAxis::rangeChanged,
                     upperX, QOverload<const QCPRange&>::of(&QCPAxis::setRange));

    // Line the two axis rects up on the left and right.
    QCPAlignmentGroup::create({ customPlot->axisRect(0), lowerRect }, QCP::msLeft | QCP::msRight);

    QVector<double> t(500), position(500), speed(500);
    for (int i = 0; i < 500; ++i)
    {
        t[i] = 0.02 * i;
        position[i] = std::sin(t[i]) * std::exp(-t[i] / 6);
        speed[i] = (std::cos(t[i]) - std::sin(t[i]) / 6) * std::exp(-t[i] / 6);
    }
    customPlot->add<QCPGraph>()
        .setAxes(upperX, customPlot->axisRect()->yAxis().get())
        .setData(t, position);
    customPlot->add<QCPGraph>()
        .setAxes(lowerX, lowerRect->axis(QCPAxis::atLeft).get())
        .setData(t, speed);
    customPlot->axisRect()->yAxis()->setLabel("position");
    lowerRect->axis(QCPAxis::atLeft)->setLabel("speed");
    lowerRect->axis(QCPAxis::atLeft)->setRange(-1.1, 1.1);
    customPlot->axisRect()->yAxis()->setRange(-1.1, 1.1);
    lowerX->setLabel("time [s]");

    upperX->setRange(0, 10);   // the lower x axis follows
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
    customPlot->axisRect()->line(hour, celsius);
    customPlot->axisRect()->xAxis()->setLabel("hour");
    customPlot->axisRect()->yAxis()->setLabel("temperature [°C]");

    // The right axis shows the left one's range in Fahrenheit.
    customPlot->axisRect()->axis(QCPAxis::atRight)->setVisible(true);
    customPlot->axisRect()->axis(QCPAxis::atRight)->setLabel("temperature [°F]");
    customPlot->axisRect()->axis(QCPAxis::atRight)->linkTo(customPlot->axisRect()->yAxis(),
                               [](double c) { return c * 9 / 5 + 32; },     // forward
                               [](double f) { return (f - 32) * 5 / 9; });  // inverse
    customPlot->rescaleAxes();
    // [/axes_secondary_units]
}

DOC_SNIPPET(axes_rescale_margin, 600, 360)
{
    // [axes_rescale_margin]
    customPlot->axisRect()->xAxis()->setLabel("bin");
    customPlot->axisRect()->yAxis()->setLabel("counts");
    customPlot->add<QCPGraph>()
        .setData(QVector<double> { 0, 1, 2, 3, 4, 5, 6 },
                 QVector<double> { 2, 5, 3, 7, 4, 9, 10 })
        .setLineStyle(QCPGraph::lsImpulse)
        .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, 8));

    customPlot->rescaleAxes();                 // 5 % of the span blank on each side

    customPlot->axisRect()->yAxis()->setRescaleMargin(0.1);  // ten percent, on this axis only
    customPlot->axisRect()->yAxis()->rescale();
    // [/axes_rescale_margin]
}
