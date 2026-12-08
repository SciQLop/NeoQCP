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
    plot.replot();
    return plot.savePng(args.value(flag + 1), plot.width(), plot.height()) ? 0 : 1;
}

#endif // NEOQCP_USER_CODE_RUN_H
