#include "snippets.h"

#include <cmath>

DOC_SNIPPET(styling_dark_theme, 600, 360)
{
    // [styling_dark_theme]
    QVector<double> t(300), a(300), b(300);
    for (int i = 0; i < 300; ++i)
    {
        t[i] = i / 30.0;
        a[i] = std::sin(t[i]) * std::exp(-t[i] / 8);
        b[i] = std::cos(t[i]) * std::exp(-t[i] / 8);
    }
    auto ax = customPlot->axisRect();
    ax->line(t, a, { .pen = QPen(QColor(77, 166, 255), 2), .name = "sine" });
    ax->line(t, b, { .pen = QPen(QColor(255, 159, 67), 2), .name = "cosine" });
    ax->xAxis().setLabel("time (s)");
    ax->yAxis().setLabel("amplitude");
    customPlot->legend->setVisible(true);

    customPlot->setTheme(QCPTheme::dark(customPlot)); // the plot owns the theme
    // [/styling_dark_theme]
}

DOC_SNIPPET(styling_custom_theme, 600, 360)
{
    // [styling_custom_theme]
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i / 20.0;
        y[i] = std::sin(x[i]) + 0.5 * std::sin(3 * x[i]);
    }
    customPlot->axisRect()->line(x, y, { .pen = QPen(QColor("#268bd2"), 2), .name = "signal" });
    customPlot->legend->setVisible(true);

    const QCPHandle<QCPTheme> theme(new QCPTheme(customPlot));
    theme->setBackground(QColor("#fdf6e3"));
    theme->setForeground(QColor("#586e75"));
    theme->setGrid(QColor("#e4dcc4"));
    theme->setSubGrid(QColor("#eee8d5"));
    theme->setSelection(QColor("#d33682"));
    theme->setLegendBackground(QColor("#eee8d5"));
    theme->setLegendBorder(QColor("#93a1a1"));
    customPlot->setTheme(theme);
    // [/styling_custom_theme]
}

DOC_SNIPPET(styling_pens_brushes, 600, 360)
{
    // [styling_pens_brushes]
    QVector<double> x(200), mid(200), upper(200), lower(200), limit(200, 1.2);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i / 20.0;
        mid[i] = std::sin(x[i]) + 0.1 * x[i];
        upper[i] = mid[i] + 0.4;
        lower[i] = mid[i] - 0.4;
    }
    auto ax = customPlot->axisRect();
    auto low = ax->line(x, lower);
    low.setPen(Qt::NoPen);
    auto high = ax->line(x, upper);
    high.setPen(Qt::NoPen);
    QCP_CHECK(ax->fillBetween(high, low, // fill between high and low
                    { .brush = QColor(31, 119, 180, 60) }),
    "the guide snippet's call was refused");
    ax->line(x, mid, { .pen = QPen(QColor(31, 119, 180), 2) });
    ax->line(x, limit, { .pen = QPen(QColor(214, 39, 40), 1.5, Qt::DashLine) });
    // [/styling_pens_brushes]
}

DOC_SNIPPET(styling_scatter_gallery, 600, 360)
{
    // [styling_scatter_gallery]
    using SS = QCPScatterStyle;
    const QList<SS::ScatterShape> shapes { SS::ssDot,          SS::ssCross,        SS::ssPlus,
                                           SS::ssCircle,       SS::ssDisc,         SS::ssSquare,
                                           SS::ssDiamond,      SS::ssStar,         SS::ssTriangle,
                                           SS::ssTriangleInverted, SS::ssCrossSquare, SS::ssPlusSquare,
                                           SS::ssCrossCircle,  SS::ssPlusCircle,   SS::ssPeace };
    const QStringList names { "ssDot",      "ssCross",       "ssPlus",       "ssCircle",
                              "ssDisc",     "ssSquare",      "ssDiamond",    "ssStar",
                              "ssTriangle", "ssTriangleInverted", "ssCrossSquare", "ssPlusSquare",
                              "ssCrossCircle", "ssPlusCircle", "ssPeace" };
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 5);
    ax->yAxis().setRange(0, 3);
    for (const auto &axis : { ax->xAxis(), ax->yAxis() })
    {
        axis->setVisible(false);
        axis->grid()->setVisible(false);
    }
    for (int i = 0; i < shapes.size(); ++i)
    {
        const double x = i % 5 + 0.5;
        const double y = 2.6 - i / 5;
        ax->line(QVector<double> { x }, QVector<double> { y },
                 { .scatterStyle = QCPScatterStyle(shapes[i], QPen(QColor(31, 119, 180), 1.5),
                                                   QBrush(QColor(31, 119, 180, 70)), 18) })
            .setLineStyle(QCPGraph::lsNone);
        auto label = customPlot->add<QCPItemText>();
        label->position->setCoords(x, y - 0.3);
        label->setText(names[i]);
    }
    // [/styling_scatter_gallery]
}

DOC_SNIPPET(styling_line_endings, 600, 360)
{
    // [styling_line_endings]
    using LE = QCPLineEnding;
    const QList<LE::EndingStyle> styles { LE::esNone,    LE::esFlatArrow, LE::esSpikeArrow,
                                          LE::esLineArrow, LE::esDisc,    LE::esSquare,
                                          LE::esDiamond, LE::esBar,       LE::esHalfBar,
                                          LE::esSkewedBar };
    const QStringList names { "esNone",    "esFlatArrow", "esSpikeArrow", "esLineArrow",
                              "esDisc",    "esSquare",    "esDiamond",    "esBar",
                              "esHalfBar", "esSkewedBar" };
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setRange(-0.7, styles.size() - 0.3);
    for (const auto &axis : { ax->xAxis(), ax->yAxis() })
    {
        axis->setVisible(false);
        axis->grid()->setVisible(false);
    }
    for (int i = 0; i < styles.size(); ++i)
    {
        const double y = styles.size() - 1 - i;
        auto line = customPlot->add<QCPItemLine>();
        line->start->setCoords(1.5, y);
        line->end->setCoords(6, y);
        line->setPen(QPen(QColor(60, 60, 60), 1.5));
        line->setHead(QCPLineEnding(styles[i], 12, 14));
        auto label = customPlot->add<QCPItemText>();
        label->position->setCoords(6.5, y);
        label->setPositionAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        label->setText(names[i]);
    }
    // [/styling_line_endings]
}

DOC_SNIPPET(styling_legend, 600, 360)
{
    // [styling_legend]
    auto ax = customPlot->axisRect();
    const QList<QColor> colors { QColor(31, 119, 180), QColor(255, 127, 14), QColor(44, 160, 44) };
    for (int k = 0; k < 3; ++k)
    {
        QVector<double> x(200), y(200);
        for (int i = 0; i < 200; ++i)
        {
            x[i] = i / 20.0;
            y[i] = std::sin(x[i] + k * 2.1);
        }
        ax->line(x, y, { .pen = QPen(colors[k], 2), .name = QString("phase %1").arg(k) });
    }
    ax->yAxis().setRange(-1.6, 1.2);

    QCPLegend* legend = customPlot->legend;
    legend->setVisible(true);
    legend->setFillOrder(QCPLayoutGrid::foColumnsFirst); // entries side by side
    legend->setBrush(QColor(255, 255, 255, 220));
    legend->setBorderPen(QPen(QColor(160, 160, 160)));
    legend->setFont(QFont(customPlot->font().family(), 9));
    legend->setIconSize(24, 10);
    ax->insetLayout()->setInsetAlignment(customPlot->legend, Qt::AlignBottom | Qt::AlignHCenter);
    // [/styling_legend]
}

DOC_SNIPPET(styling_legend_group, 600, 360)
{
    // [styling_legend_group]
    auto ax = customPlot->axisRect();
    auto curve = [&](double offset, Qt::PenStyle style, const QString& name)
    {
        QVector<double> x(200), y(200);
        for (int i = 0; i < 200; ++i)
        {
            x[i] = i / 20.0;
            y[i] = std::sin(x[i]) + offset;
        }
        auto graph = customPlot->add<QCPGraph>()
            .setData(x, y)
            .setPen(QPen(QColor(31, 119, 180), offset == 0 ? 2.5 : 1.5, style))
            .setName(name);
        return graph;
    };
    QCPPlottableGroup* model = customPlot->addPlottableGroup("model (median, min, max)");
    QCP_CHECK(model->addMember(curve(0.0, Qt::SolidLine, "median")),
              "the guide snippet's call was refused");
    QCP_CHECK(model->addMember(curve(-0.3, Qt::DashLine, "min")),
              "the guide snippet's call was refused");
    QCP_CHECK(model->addMember(curve(0.3, Qt::DashLine, "max")),
              "the guide snippet's call was refused");

    auto zero = ax->line(
        QVector<double> { 0, 10 }, QVector<double> { 0, 0 },
        { .pen = QPen(QColor(150, 150, 150), 1, Qt::DotLine) });
    zero->setWantsLegend(false); // context, not data: no row

    // A double-click on the row reports it; here it hides or shows the whole model.
    QObject::connect(model, &QCPPlottableGroup::doubleClicked, model,
                     [model] { model->setVisible(!model->visible()); });

    customPlot->legend->setVisible(true);
    ax->yAxis().setRange(-1.6, 2.1);
    // [/styling_legend_group]
}

DOC_SNIPPET(styling_background, 600, 360)
{
    // [styling_background]
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i / 20.0;
        y[i] = std::exp(-x[i] / 4) * std::cos(2 * x[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(x, y, { .pen = QPen(QColor(20, 60, 110), 2) });

    QLinearGradient gradient(0, 0, 0, 360);
    gradient.setColorAt(0, QColor(250, 252, 255));
    gradient.setColorAt(1, QColor(205, 222, 240));
    customPlot->setBackground(QBrush(QColor(245, 245, 245)));
    ax->setBackground(QBrush(gradient));
    // [/styling_background]
}

DOC_SNIPPET(styling_axes_grid, 600, 360)
{
    // [styling_axes_grid]
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = -5 + i / 20.0;
        y[i] = x[i] * std::exp(-x[i] * x[i] / 4);
    }
    auto ax = customPlot->axisRect();
    ax->line(x, y);
    ax->xAxis().setLabel("x").setRange(-5, 5);
    ax->yAxis().setLabel("x·exp(-x²/4)").setRange(-1, 1);

    const QColor ink(70, 70, 70);
    for (const auto &axis : { ax->xAxis(), ax->yAxis() })
    {
        axis->setBasePen(QPen(ink, 1.5));
        axis->setTickPen(QPen(ink, 1.5));
        axis->setSubTickPen(QPen(ink, 1));
        axis->setTickLabelColor(ink);
        axis->setLabelColor(ink);
        axis->setLabelFont(QFont(customPlot->font().family(), 10, QFont::Bold));
        axis->setUpperEnding(QCPLineEnding::esSpikeArrow);
        axis->grid()->setPen(QPen(QColor(200, 200, 200), 1, Qt::DashLine));
        axis->grid()->setSubGridVisible(true);
        axis->grid()->setSubGridPen(QPen(QColor(232, 232, 232), 1, Qt::DotLine));
        axis->grid()->setZeroLinePen(QPen(QColor(120, 120, 120), 1));
    }
    // [/styling_axes_grid]
}

DOC_CODE(styling_color_cycle)
{
    // [styling_color_cycle]
    QVector<double> x(200), a(200), b(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i / 20.0;
        a[i] = std::sin(x[i]);
        b[i] = std::cos(x[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(x, a, { .name = "sine" });    // the rect's first colour
    ax->line(x, b, { .name = "cosine" });  // the rect's second
    ax->line(x, a, { .pen = QPen(Qt::red), .name = "highlight" });  // its own, whatever the theme

    const QCPHandle<QCPTheme> theme(new QCPTheme(customPlot));
    theme->setColorCycle({ QColor("#268bd2"), QColor("#d33682"), QColor("#2aa198") });
    customPlot->setTheme(theme);  // the two first lines take the new colours, the red one stays red
    // [/styling_color_cycle]
}
