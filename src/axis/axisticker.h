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

#ifndef QCPAXISTICKER_H
#define QCPAXISTICKER_H

#include "../global.h"
#include "range.h"

class QCPItemAxisTag;

class QCP_LIB_DECL QCPAxisTicker
{
    Q_GADGET

public:
    /*!
      Defines the strategies that the axis ticker may follow when choosing the size of the tick
      step.

      \see setTickStepStrategy
    */
    enum TickStepStrategy
    {
        tssReadability ///< A nicely readable tick step is prioritized over matching the requested
                       ///< number of ticks (see \ref setTickCount)
        ,
        tssMeetTickCount ///< Less readable tick steps are allowed which in turn facilitates getting
                         ///< closer to the requested tick count
    };
    Q_ENUM(TickStepStrategy)

    QCPAxisTicker();
    virtual ~QCPAxisTicker();

    // getters:
    [[nodiscard]] TickStepStrategy tickStepStrategy() const { return mTickStepStrategy; }

    [[nodiscard]] int tickCount() const { return mTickCount; }

    [[nodiscard]] double tickOrigin() const { return mTickOrigin; }

    // setters:
    void setTickStepStrategy(TickStepStrategy strategy);
    void setTickCount(int count);
    void setTickOrigin(double origin);

    // introduced virtual methods:
    virtual void generate(const QCPRange& range, const QLocale& locale, QChar formatChar,
                          int precision, QVector<double>& ticks, QVector<double>* subTicks,
                          QVector<QString>* tickLabels);
    //! Whether the ticks are whole indices, so crowded labels thin at a regular step.
    [[nodiscard]] virtual bool numberedTicks() const { return false; }

protected:
    // property members:
    TickStepStrategy mTickStepStrategy;
    int mTickCount;
    double mTickOrigin;

    // introduced virtual methods:
    [[nodiscard]] virtual double getTickStep(const QCPRange& range);
    [[nodiscard]] virtual int getSubTickCount(double tickStep);
    [[nodiscard]] virtual QString getTickLabel(double tick, const QLocale& locale, QChar formatChar,
                                 int precision);
    [[nodiscard]] virtual QVector<double> createTickVector(double tickStep, const QCPRange& range);
    [[nodiscard]] virtual QVector<double> createSubTickVector(int subTickCount, const QVector<double>& ticks);
    [[nodiscard]] virtual QVector<QString> createLabelVector(const QVector<double>& ticks, const QLocale& locale,
                                               QChar formatChar, int precision);

    friend class QCPItemAxisTag; // formats an axis tag value as the axis labels it
    friend class QCPItemCrosshair; // the same for its coordinates

    // non-virtual methods:
    void trimTicks(const QCPRange& range, QVector<double>& ticks, bool keepOneOutlier) const;
    [[nodiscard]] double pickClosest(double target, const QVector<double>& candidates) const;
    [[nodiscard]] double getMantissa(double input, double* magnitude = nullptr) const;
    [[nodiscard]] double cleanMantissa(double input) const;
    //! Whether an axis can show \a count ticks. A count it cannot show, or that is not finite, is
    //! warned about once, until one fits again: a ticker is asked at every replot.
    [[nodiscard]] bool fitsAxis(double count);

private:
    bool mToldOfTooManyTicks = false;

    Q_DISABLE_COPY(QCPAxisTicker)
};
Q_DECLARE_METATYPE(QSharedPointer<QCPAxisTicker>)

namespace qcp {
//! A formatted number label split as an axis draws it: base part, superscript exponent, suffix.
struct NumberLabelParts
{
    QString basePart, expPart, suffixPart;
    bool beautified = false;
};

//! Splits \a text at the locale's exponential marker when beautiful powers are on.
[[nodiscard]] inline NumberLabelParts splitNumberLabel(const QString& text, const QString& exponential,
                                         bool substituteExponent, bool abbreviateDecimalPowers,
                                         bool multiplyCross)
{
    NumberLabelParts result;
    bool useBeautifulPowers = false;
    int ePos = -1;
    int eLast = -1;
    if (substituteExponent)
    {
        ePos = text.indexOf(exponential, 0, Qt::CaseInsensitive);
        if (ePos > 0 && text.at(ePos - 1).isDigit())
        {
            eLast = ePos;
            while (eLast + 1 < text.size()
                   && (text.at(eLast + 1) == QLatin1Char('+')
                       || text.at(eLast + 1) == QLatin1Char('-')
                       || text.at(eLast + 1).isDigit()))
                ++eLast;
            if (eLast > ePos)
                useBeautifulPowers = true;
        }
    }
    if (useBeautifulPowers)
    {
        result.beautified = true;
        result.basePart = text.left(ePos);
        result.suffixPart = text.mid(eLast + 1);
        if (abbreviateDecimalPowers && result.basePart == QLatin1String("1"))
            result.basePart = QLatin1String("10");
        else
            result.basePart += (multiplyCross ? QString(QChar(215)) : QString(QChar(183)))
                + QLatin1String("10");
        result.expPart = text.mid(ePos + 1, eLast - ePos);
        while (result.expPart.length() > 2 && result.expPart.at(1) == QLatin1Char('0'))
            result.expPart.remove(1, 1);
        if (!result.expPart.isEmpty() && result.expPart.at(0) == QLatin1Char('+'))
            result.expPart.remove(0, 1);
    }
    else
        result.basePart = text;
    return result;
}
} // namespace qcp

#endif // QCPAXISTICKER_H
