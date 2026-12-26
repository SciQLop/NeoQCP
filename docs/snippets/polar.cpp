#include "snippets.h"
#include "items/item-text.h"

#include <cmath>
#include <numbers>

DOC_SNIPPET(polar_basic, 600, 420)
{
    // [polar_basic]
    customPlot->plotLayout()->clear();   // drop the default axis rect
    auto area = customPlot->add<QCPPolarArea>(0, 0);
    area->angularAxis()->setRange(0, 360);   // degrees, 0 on top, clockwise
    area->radialAxis()->setRange(0, 1.05);

    const QList<std::pair<double, QColor>> patterns {   // r = a + (1 - a) cos(angle)
        { 1.0, QColor(127, 127, 127) },                  // omnidirectional
        { 0.5, QColor(31, 119, 180) },                   // cardioid
        { 0.0, QColor(214, 39, 40) },                    // figure eight
    };
    for (const auto& [a, color] : patterns)
    {
        QVector<double> angle(361), gain(361);
        for (int i = 0; i <= 360; ++i)
        {
            angle[i] = i;
            gain[i] = std::abs(a + (1 - a) * std::cos(i * std::numbers::pi / 180));
        }
        auto graph = area->add<QCPPolarGraph>(angle, gain);
        graph->setPen(QPen(color, 2));
    }
    // [/polar_basic]
}

DOC_CODE(polar_items)
{
    // [polar_items]
    auto area = customPlot->add<QCPPolarArea>(1, 0);
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1.05);
    auto label = area->text(QCP::Data { 45.0, 0.7 }, "marker");
    auto marker = area->add<QCPItemEllipse>();
    marker->topLeft->set(QCP::Data { 40.0, 0.65 });
    marker->bottomRight->set(QCP::Data { 50.0, 0.75 });
    // [/polar_items]
}

DOC_SNIPPET(polar_radians, 600, 420)
{
    // [polar_radians]
    using namespace QCP::Literals;
    customPlot->plotLayout()->clear();
    auto area = customPlot->add<QCPPolarArea>(0, 0);
    area->radialAxis()->setRange(0, 1);
    auto ticker = QSharedPointer<QCPAxisTickerPi>::create();
    ticker->setTickCount(8);
    auto angleAxis = area->angularAxis();
    angleAxis->setAngle(0_deg);                  // 0 on the right ...
    angleAxis->setRangeReversed(true);       // ... and counter-clockwise, as in mathematics
    angleAxis->setTicker(ticker);
    angleAxis->setRange(0, 2 * std::numbers::pi);
    area->grid()->setSubGridType(QCPPolarGrid::gtAll);

    QVector<double> theta(721), r(721);
    for (int i = 0; i <= 720; ++i)
    {
        theta[i] = i * std::numbers::pi / 360;   // 0 to 2 pi
        r[i] = std::abs(std::cos(3 * theta[i]));  // a six-petal rose
    }
    auto rose = area->add<QCPPolarGraph>(theta, r);
    rose->setPen(QPen(QColor(148, 103, 189), 2));
    rose->setBrush(QColor(148, 103, 189, 60));
    // [/polar_radians]
}
