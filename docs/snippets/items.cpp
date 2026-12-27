#include "snippets.h"

#include <QImage>

#include <cmath>

DOC_SNIPPET(items_annotations, 600, 360)
{
    // [items_annotations]
    QVector<double> x(400), y(400);
    for (int i = 0; i < 400; ++i)
    {
        x[i] = i / 40.0;
        y[i] = std::exp(-(x[i] - 3) * (x[i] - 3)) + 0.5 * std::exp(-2 * (x[i] - 7) * (x[i] - 7));
    }
    auto ax = customPlot->axisRect();
    ax->line(x, y);
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setRange(-0.1, 1.3);

    auto label = customPlot->add<QCPItemText>();
    label->position->set(QCP::Data { 5.2, 1.1 }); // plot coordinates
    label->setText("main peak");
    label->setPadding(QMargins(6, 3, 6, 3));
    label->setPen(QPen(Qt::gray));
    label->setBrush(Qt::white);
    auto arrow = customPlot->add<QCPItemLine>();
    arrow->start->setParentAnchor(label->left);
    arrow->end->set(QCP::Data { 3.1, 1.0 });
    arrow->setHead(QCPLineEnding::esSpikeArrow);

    auto note = customPlot->add<QCPItemText>();
    note->position->set(QCP::Data { 8.8, 0.95 });
    note->setText("second peak");
    auto curve = customPlot->add<QCPItemCurve>();
    curve->start->setParentAnchor(note->bottom);
    curve->startDir->set(note->bottom + QCP::PixelOffset { 0, 50 }); // pixels below the text
    curve->end->set(QCP::Data { 7.1, 0.53 });
    curve->endDir->set(QCP::Data { 7.9, 0.53 });
    curve->setHead(QCPLineEnding::esSpikeArrow);
    // [/items_annotations]
}

DOC_CODE(items_axis_tag)
{
    // [items_axis_tag]
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setRange(0, 10);
    ax->line(QVector<double> { 1, 2, 3, 4 }, QVector<double> { 2, 5, 3, 6 });
    auto tag = ax->yAxis()->addTag(5.0, QStringLiteral("3.2 nT"));
    tag->setValue(3.0);
    tag->setFormat(QCP::NumberFormat { .format = 'f', .beautiful = false, .multiplyCross = false });
    auto automatic = ax->xAxis()->addTag(3.5);
    Q_UNUSED(automatic)
    // [/items_axis_tag]
}

DOC_SNIPPET(items_annotation, 600, 360)
{
    // [items_annotation]
    using namespace QCP::Literals;
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = -3 + i * 6.0 / 199;
        y[i] = std::exp(-x[i] * x[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(x, y);
    ax->xAxis().setRange(-3, 3);
    ax->yAxis()->setRange(-0.1, 1.2);

    ax->annotation(
        QCP::Data { 0.0, 1.0 },  // the target: the peak's tip
        QCP::Data { 1.2, 0.5 },  // the text: where the label sits
        QStringLiteral("the only peak"),
        { .connector = QCPConnector::elbow(-90_deg, 180_deg, 5_px), .pen = QPen(Qt::gray),
          .head = QCPLineEnding::esSpikeArrow, .shrink = 3_px,
          .textStyle = { .brush = Qt::white, .padding = QMarginsF(6, 3, 6, 3) } });
    // [/items_annotation]
}

DOC_SNIPPET(items_tracer_bracket, 600, 360)
{
    // [items_tracer_bracket]
    using namespace QCP::Literals;
    QVector<double> x(800), y(800);
    for (int i = 0; i < 800; ++i)
    {
        x[i] = i / 40.0;
        y[i] = std::exp(-(x[i] - 10) * (x[i] - 10) / 8) * std::cos(3 * x[i]);
    }
    auto ax = customPlot->axisRect();
    auto graph = ax->line(x, y);
    ax->xAxis().setRange(0, 20);
    ax->yAxis().setRange(-1.3, 1.9);

    auto tracer = ax->tracer(graph, 12.5, { .style = QCPItemTracer::tsCircle,
                                            .size = 8_px,
                                            .pen = QPen(QColor(214, 39, 40), 2),
                                            .brush = Qt::white })
                      .setInterpolating(true);
    auto value = customPlot->add<QCPItemText>();
    value->position->set(tracer->position + QCP::PixelOffset { 10, -6 }); // 10 px right, 6 px up
    value->setPositionAlignment(Qt::AlignLeft | Qt::AlignBottom);
    value->setText("tracer at x = 12.5");

    auto bracket = customPlot->add<QCPItemBracket>();
    bracket->left->set(QCP::Data { 5, 1.2 });
    bracket->right->set(QCP::Data { 15, 1.2 });
    bracket->setLength(12_px);
    auto bracketLabel = customPlot->add<QCPItemText>();
    bracketLabel->position->set(bracket->center + QCP::PixelOffset { 0, -6 });
    bracketLabel->setPositionAlignment(Qt::AlignBottom | Qt::AlignHCenter);
    bracketLabel->setText("wave packet");
    // [/items_tracer_bracket]
}

DOC_CODE(items_tracer_curve)
{
    // [items_tracer_curve]
    using namespace QCP::Literals;
    auto ax = customPlot->axisRect();
    const QCPHandle<QCPCurve> curve = ax->curve(std::vector<double> { 0, 1, 2 },
                                                std::vector<double> { 0, 1, 0 },
                                                std::vector<double> { 0, 1, 0 });
    auto tracer = ax->tracer(curve, 1.5, { .style = QCPItemTracer::tsCircle, .size = 8_px });
    tracer->setInterpolating(true);
    tracer->updatePosition();
    // [/items_tracer_curve]
}

DOC_SNIPPET(items_shapes, 600, 360)
{
    // [items_shapes]
    using namespace QCP::Literals;
    QVector<double> x(60), y(60);
    for (int i = 0; i < 60; ++i)
    {
        x[i] = i / 6.0;
        y[i] = 0.5 * x[i] + 1 + 0.8 * std::sin(i * 2.7) * std::cos(i * 1.3);
    }
    y[45] += 4; // an outlier at x = 7.5
    auto ax = customPlot->axisRect();
    ax->line(x, y, { .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssDisc, 6_px) })
        .setLineStyle(QCPGraph::lsNone);
    ax->xAxis().setRange(-0.5, 10.5);
    ax->yAxis().setRange(-1, 11);

    auto trend = customPlot->add<QCPItemStraightLine>();
    trend->point1->set(QCP::Data { 0, 1 });
    trend->point2->set(QCP::Data { 10, 6 });
    trend->setPen(QPen(QColor(214, 39, 40), 1.5));

    auto outlier = customPlot->add<QCPItemEllipse>();
    outlier->topLeft->set(QCP::Data { x[45] - 0.4, y[45] + 0.7 });
    outlier->bottomRight->set(QCP::Data { x[45] + 0.4, y[45] - 0.7 });
    outlier->setPen(QPen(QColor(255, 127, 14), 2));

    ax->rect(QCP::Data { 1, 4 }, QCP::Data { 3, 0 },
             { .pen = QPen(QColor(44, 160, 44)), .brush = QColor(44, 160, 44, 40) });
    // [/items_shapes]
}

DOC_SNIPPET(items_rich_text_pixmap, 600, 360)
{
    // [items_rich_text_pixmap]
    using namespace QCP::Literals;
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i / 20.0;
        y[i] = 0.5 * x[i] + 1 + 0.3 * std::sin(3 * x[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(x, y);
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setRange(0, 7.5);

    auto summary = customPlot->add<QCPItemRichText>();
    summary->position->set(QCP::AxisRatio { 0.97, 0.94 });
    summary->setPositionAlignment(Qt::AlignRight | Qt::AlignBottom);
    summary->setHtml("<b>Linear fit</b><br>slope = <span style='color:#d62728'>0.50</span>"
                     "<br>R<sup>2</sup> = 0.97");
    summary->setPadding(QMargins(8, 6, 8, 6));
    summary->setPen(QPen(Qt::gray));
    summary->setBrush(QColor(255, 255, 255, 230));
    summary->setCornerRadius(4_px);

    QImage image(48, 48, QImage::Format_ARGB32);
    for (int px = 0; px < 48; ++px)
        for (int py = 0; py < 48; ++py)
            image.setPixelColor(px, py, QColor::fromHsv((px * 5 + py * 2) % 360, 150, 230));
    auto logo = customPlot->add<QCPItemPixmap>().setPixmap(QPixmap::fromImage(image));
    logo->topLeft->set(QCP::AxisRatio { 0, 0 } + QCP::PixelOffset { 10, 10 });
    // [/items_rich_text_pixmap]
}

DOC_SNIPPET(items_positions, 600, 380)
{
    // [items_positions]
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i / 20.0;
        y[i] = std::sin(x[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(x, y);
    ax->xAxis().setLabel("time (s)").setRange(0, 10);
    ax->yAxis().setRange(-1.5, 1.5);

    ax->axvline(6, { .pen = QPen(QColor(214, 39, 40), 1.5) });
    auto eventLabel = customPlot->add<QCPItemText>();
    eventLabel->position->set(QCP::DataXRatioY { 6.1, 0.03 }); // x = 6 in data, y = 3 % below the top
    eventLabel->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
    eventLabel->setText("event at t = 6 s");

    auto corner = customPlot->add<QCPItemText>();
    corner->position->set(QCP::AxisRatio { 0.02, 0.97 });
    corner->setPositionAlignment(Qt::AlignLeft | Qt::AlignBottom);
    corner->setText("axis rect ratio (0.02, 0.97)");

    auto stamp = customPlot->add<QCPItemText>();
    stamp->position->set(QCP::ViewportRatio { 0.99, 0.99 });
    stamp->setPositionAlignment(Qt::AlignRight | Qt::AlignBottom);
    stamp->setClipToAxisRect(false); // it sits in the margin, outside the axis rect
    stamp->setColor(Qt::gray);
    stamp->setText("viewport ratio (0.99, 0.99)");
    // [/items_positions]
}

DOC_SNIPPET(items_spans, 600, 360)
{
    // [items_spans]
    QVector<double> t(1000), v(1000);
    for (int i = 0; i < 1000; ++i)
    {
        t[i] = i / 10.0;
        v[i] = std::sin(t[i] / 8) + 0.3 * std::sin(0.9 * t[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(t, v);
    ax->xAxis().setRange(0, 100);
    ax->yAxis().setRange(-2, 2);

    auto event = ax->axvspan(20, 35, { .pen = QPen(QColor(255, 127, 14), 2),
                                       .brush = QColor(255, 127, 14, 50) });

    auto band = ax->axhspan(-0.5, 0.5, { .pen = QPen(QColor(44, 160, 44), 1),
                                         .brush = QColor(44, 160, 44, 40) });
    band->setMovable(false);

    auto box = customPlot->add<QCPItemRSpan>();
    box->setKeyRange(QCPRange(60, 80));
    box->setValueRange(QCPRange(0.8, 1.6));
    box->setBrush(QColor(148, 103, 189, 50));
    box->setBorderPen(QPen(QColor(148, 103, 189), 2));

    QObject::connect(event, &QCPItemSpan::rangeChanged, customPlot,
                     [](const QCPRange& range) { qDebug() << "event:" << range.lower << range.upper; });
    // [/items_spans]
}

DOC_CODE(items_mouse)
{
    // [items_mouse]
    using namespace QCP::Literals;

    // A marker the user drags: it draws its own parts, names them with setPart, and moves from the
    // QCPMouseEvent its handlers receive. A press it accepts grabs the drag; one it ignores pans.
    class Marker : public QCPItem
    {
    public:
        Marker() : mAt(createPosition(QStringLiteral("at"))) { mAt.set(QCP::Data { 4, 4 }); }

        //! Sits wherever the function says: another item's position can hang from it.
        const QCPItemAnchorOps centre
            = createAnchor(QStringLiteral("centre"),
                           [this] { return QCP::Data { mAt->coords().x(), mAt->coords().y() }; });

    protected:
        enum Part
        {
            Stem,
            Head
        };

        void draw(QCPDrawContext& context) const override
        {
            const QPointF at = mAt.coords();
            const QPen pen(QColor(31, 119, 180), 2);
            context.setPart(Stem);
            context.line(QCP::Data { at.x(), 0 }, QCP::Data { at.x(), at.y() }, pen);
            context.setPart(Head);
            context.circle(QCP::Data { at.x(), at.y() }, 6_px, pen, QColor(31, 119, 180));
        }

        void mousePressEvent(QCPMouseEvent* event) override
        {
            if (event->part() != Head)
                event->ignore(); // a press on the stem goes on to the plot, which pans
        }

        void mouseMoveEvent(QCPMouseEvent* event) override
        {
            const QCP::Data to = event->data();
            const QCP::Data from = event->lastData();
            const QPointF at = mAt.coords() + QPointF(to.x - from.x, to.y - from.y);
            mAt.set(QCP::Data { at.x(), at.y() });
            update();
        }

    private:
        const QCPItemPositionOps mAt;
    };

    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setRange(0, 10);
    auto marker = customPlot->add<Marker>();
    QObject::connect(marker, &QCPItem::changed, customPlot,
                     [m = marker] { qDebug() << "marker now at" << m->dataRect(); });
    // [/items_mouse]
}

// [items_draw_filter]
class ShiftDragDrawsSpan : public QObject
{
public:
    using QObject::QObject;

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        auto* const plot = static_cast<QCustomPlot*>(watched);
        if (event->type() == QEvent::MouseButtonPress)
        {
            const auto* const press = static_cast<QMouseEvent*>(event);
            const auto ax = plot->axisRectAt(press->position());
            if (press->button() != Qt::LeftButton || !(press->modifiers() & Qt::ShiftModifier)
                || !ax || !ax->rect().contains(press->pos()))
                return false; // not ours: the plot pans or selects as usual
            mKeyAxis = ax->xAxis();
            mFrom = mKeyAxis->pixelToCoord(press->position().x());
            mSpan = ax->axvspan(mFrom, mFrom, { .brush = QColor(255, 127, 14, 50) });
            return true;
        }
        if (event->type() == QEvent::MouseMove && mSpan)
        {
            const double pixel = static_cast<QMouseEvent*>(event)->position().x();
            mSpan->setRange(QCPRange(mFrom, mKeyAxis->pixelToCoord(pixel)));
            return true;
        }
        if (event->type() == QEvent::MouseButtonRelease && mSpan)
        {
            qDebug() << "new span:" << mSpan->range();
            mSpan = {};
            return true;
        }
        return false;
    }

private:
    QCPHandle<QCPItemSpan> mSpan; // the one being drawn
    QCPHandle<QCPAxis> mKeyAxis;
    double mFrom = 0;
};

// [/items_draw_filter]

DOC_CODE(items_draw)
{
    // [items_draw]
    customPlot->installEventFilter(new ShiftDragDrawsSpan(customPlot));
    // [/items_draw]
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 100);
    customPlot->replot();
    const auto send = [&](QEvent::Type type, double key, Qt::KeyboardModifiers modifiers)
    {
        const QPointF at(ax->xAxis()->coordToPixel(key), ax->rect().center().y());
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, at, at, button, Qt::LeftButton, modifiers);
        QApplication::sendEvent(customPlot, &event);
    };
    const auto drag = [&](double from, double to, Qt::KeyboardModifiers modifiers)
    {
        send(QEvent::MouseButtonPress, from, modifiers);
        send(QEvent::MouseMove, to, modifiers);
        send(QEvent::MouseButtonRelease, to, modifiers);
    };
    const int items = customPlot->itemCount();
    drag(20, 40, Qt::ShiftModifier);
    if (customPlot->itemCount() != items + 1 || ax->xAxis()->range() != QCPRange(0, 100))
        throw std::runtime_error("a Shift-drag did not draw one span with the plot at rest");
    drag(50, 60, Qt::NoModifier);
    if (customPlot->itemCount() != items + 1 || ax->xAxis()->range() == QCPRange(0, 100))
        throw std::runtime_error("a plain drag did not pan");
}

DOC_CODE(items_overlay)
{
    // [items_overlay]
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 100);
    ax->yAxis().setRange(-2, 2);

    QCPOverlay* overlay = customPlot->overlay(); // created on first use
    overlay->setCollapsible(true);
    overlay->setOpacity(0.85);
    overlay->showMessage("Loading data from the archive...", QCPOverlay::Level::Info);
    // [/items_overlay]
}
