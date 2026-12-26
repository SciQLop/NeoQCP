#ifndef NEOQCP_USER_CODE_RUN_H
#define NEOQCP_USER_CODE_RUN_H

#include <qcustomplot.h>

#include <QApplication>
#include <QStringList>

// `--png <file>` saves the picture at the widget's size and exits, which is how the Python twins are
// compared with these programs (python/tests/test_pictures.py). Otherwise the window is shown.
inline int run(QApplication& app, QCustomPlot& plot)
{
    const QStringList args = app.arguments();
    const int flag = args.indexOf(QStringLiteral("--png"));
    if (flag < 0)
    {
        plot.show();
        return app.exec();
    }
    const int file = flag + 1;
    if (file >= args.size())
    {
        qWarning().noquote() << "--png needs a file";
        return 2;
    }
    plot.replot();
    return plot.savePng(args.at(file), QCPExportOptions { .size = QSize(plot.width(), plot.height()) }) ? 0 : 1;
}

#endif // NEOQCP_USER_CODE_RUN_H
