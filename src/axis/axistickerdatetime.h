/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                            **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
**           Author: Emanuel Eichhammer                                   **
**  Website/Contact: https://www.qcustomplot.com/                         **
**             Date: 06.11.22                                             **
**          Version: 2.1.1                                                **
****************************************************************************/

#ifndef QCP_AXISTICKERDATETIME_H
#define QCP_AXISTICKERDATETIME_H

#include "axisticker.h"

class QCP_LIB_DECL QCPAxisTickerDateTime : public QCPAxisTicker
{
public:
    QCPAxisTickerDateTime();

    // getters:
    [[nodiscard]] QString dateTimeFormat() const { return mDateTimeFormat; }

    [[nodiscard]] Qt::TimeSpec dateTimeSpec() const { return mDateTimeSpec; }

    [[nodiscard]] QTimeZone timeZone() const { return mTimeZone; }

    // setters:
    void setDateTimeFormat(const QString& format);
    void setDateTimeSpec(Qt::TimeSpec spec);
    void setTimeZone(const QTimeZone& zone);
    void setTickOrigin(double origin); // hides base class method but calls baseclass implementation
                                       // ("using" throws off IDEs and doxygen)
    void setTickOrigin(const QDateTime& origin);

    // static methods:
    [[nodiscard]] static QDateTime keyToDateTime(double key);
    [[nodiscard]] static double dateTimeToKey(const QDateTime& dateTime);
    [[nodiscard]] static double dateTimeToKey(const QDate& date, Qt::TimeSpec timeSpec = Qt::LocalTime);

protected:
    // property members:
    QString mDateTimeFormat;
    Qt::TimeSpec mDateTimeSpec;
    QTimeZone mTimeZone;

    // non-property members:
    enum DateStrategy
    {
        dsNone,
        dsUniformTimeInDay,
        dsUniformDayInMonth
    } mDateStrategy;

    // reimplemented virtual methods:
    [[nodiscard]] virtual double getTickStep(const QCPRange& range) override;
    [[nodiscard]] virtual int getSubTickCount(double tickStep) override;
    [[nodiscard]] virtual QString getTickLabel(double tick, const QLocale& locale, QChar formatChar,
                                 int precision) override;
    [[nodiscard]] virtual QVector<double> createTickVector(double tickStep,
                                             const QCPRange& range) override;
};

#endif // QCP_AXISTICKERDATETIME_H
