#include "snippets.h"

#include <QTemporaryDir>

#include <cmath>

DOC_SNIPPET(export_png, 600, 360)
{
    // [export_png]
    using namespace QCP::Literals;
    QVector<double> x(401), y(401);
    for (int i = 0; i < 401; ++i)
    {
        x[i] = (i - 200) / 10.0;
        y[i] = x[i] == 0 ? 1 : std::sin(x[i]) / x[i];
    }
    auto ax = customPlot->axisRect();
    ax->line(x, y, { .width = 2_px });
    ax->xAxis().setLabel("x");
    ax->yAxis().setLabel("sin(x) / x");

    QTemporaryDir dir;
    const QString file = dir.filePath("sinc.png");
    if (!customPlot->savePng(file, QCPExportOptions { .size = QSize(600, 360), .scale = 2.0 })) // 1200 x 720 pixels
        qWarning() << "could not write" << file;
    // [/export_png]
}

DOC_SNIPPET(export_pdf, 600, 360)
{
    // [export_pdf]
    QVector<double> f(300), power(300);
    for (int i = 0; i < 300; ++i)
    {
        f[i] = 0.1 * std::pow(10.0, i / 100.0);
        power[i] = 1 / (1 + std::pow(f[i] / 3, 5.0 / 3.0 * 2));
    }
    auto ax = customPlot->axisRect();
    ax->line(f, power);
    ax->xAxis()
        .setScale(QCPScale::log())
        .setTicker(QSharedPointer<QCPAxisTickerLog>::create())
        .setLabel("frequency (Hz)");
    ax->yAxis()
        .setScale(QCPScale::log())
        .setTicker(QSharedPointer<QCPAxisTickerLog>::create())
        .setLabel("power");
    customPlot->rescaleAxes();

    QTemporaryDir dir;
    const QString file = dir.filePath("spectrum.pdf");
    if (!customPlot->savePdf(file, QCPExportOptions { .size = QSize(600, 360), .exportPen = QCP::epNoCosmetic, .pdfCreator = "my-app", .pdfTitle = "Power spectrum" }))
        qWarning() << "could not write" << file;
    // [/export_pdf]
}

DOC_CODE(export_formats)
{
    // [export_formats]
    QVector<double> x(100), y(100);
    for (int i = 0; i < 100; ++i)
    {
        x[i] = i;
        y[i] = std::sqrt(i) * std::sin(i / 8.0);
    }
    customPlot->add<QCPGraph>()
        .setData(x, y)
        .setLineStyle(QCPGraph::lsStepCenter)
        .setBrush(QColor(31, 119, 180, 50));
    customPlot->rescaleAxes();

    QTemporaryDir dir;
    const bool ok = customPlot->saveJpg(dir.filePath("steps.jpg"), QCPExportOptions { .size = QSize(600, 360), .scale = 1.0, .quality = 90 })
        && customPlot->saveBmp(dir.filePath("steps.bmp"), QCPExportOptions { .size = QSize(600, 360) })
        && customPlot->saveRastered(dir.filePath("steps.ppm"), "PPM", QCPExportOptions { .size = QSize(600, 360), .scale = 1.0 })
        && customPlot->savePng(dir.filePath("steps-300dpi.png"), QCPExportOptions { .size = QSize(600, 360), .scale = 1.0, .quality = -1, .resolution = 300 });
    if (!ok)
        qWarning() << "an image format is missing; see QImageWriter::supportedImageFormats()";
    // [/export_formats]
}

DOC_CODE(export_pixmap)
{
    // [export_pixmap]
    QVector<double> t(300), v(300);
    for (int i = 0; i < 300; ++i)
    {
        t[i] = i / 30.0;
        v[i] = std::cos(t[i]) * std::exp(-t[i] / 5);
    }
    customPlot->axisRect()->line(t, v);
    customPlot->rescaleAxes();

    const QPixmap thumbnail = customPlot->toPixmap(QCPExportOptions { .size = QSize(300, 180) });    // 300 x 180 pixels
    QPixmap sharp = customPlot->toPixmap(QCPExportOptions { .size = QSize(300, 180), .scale = 2.0 });         // same layout, 600 x 360 pixels
    sharp.setDevicePixelRatio(2.0);                              // shows at 300 x 180 on HiDPI
    QTemporaryDir dir;
    if (!thumbnail.save(dir.filePath("thumbnail.png")))
        qWarning() << "could not write the thumbnail";
    // [/export_pixmap]
}

DOC_CODE(export_to_painter)
{
    // [export_to_painter]
    QVector<double> t(2000), v(2000);
    for (int i = 0; i < 2000; ++i)
    {
        t[i] = i / 100.0;
        v[i] = std::sin(t[i]) + 0.2 * std::sin(25 * t[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(t, v);
    customPlot->rescaleAxes();

    QImage figure(1200, 360, QImage::Format_ARGB32_Premultiplied);
    figure.fill(Qt::white);
    QCPPainter painter(&figure);
    customPlot->toPainter(&painter, 600, 360); // left panel: everything
    painter.translate(600, 0);
    ax->xAxis().setRange(4, 6);
    customPlot->toPainter(&painter, 600, 360); // right panel: a zoom
    painter.end();

    QTemporaryDir dir;
    if (!figure.save(dir.filePath("overview-and-zoom.png")))
        qWarning() << "could not write the figure";
    // [/export_to_painter]
}

DOC_CODE(export_transparent)
{
    customPlot->axisRect()->line(QVector<double> { 0, 1, 2 }, QVector<double> { 1, 0, 1 });
    customPlot->rescaleAxes();
    QTemporaryDir dir;
    const QString file = dir.filePath("transparent.png");
    // [export_transparent]
    customPlot->setBackground(Qt::NoBrush);
    if (!customPlot->savePng(file, QCPExportOptions { .size = QSize(600, 360), .scale = 2.0 }))
        qWarning() << "could not write" << file;
    // [/export_transparent]
}
