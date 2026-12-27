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

#ifndef QCP_ITEM_LINE_H
#define QCP_ITEM_LINE_H

#include "../handle-fwd.h"
#include "../global.h"
#include "item.h"
#include "../lineending.h"

class QCPPainter;
class QCustomPlot;

class QCP_LIB_DECL QCPItemLine : public QCPItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemLine)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(QPen selectedPen READ selectedPen WRITE setSelectedPen NOTIFY selectedPenChanged)
    Q_PROPERTY(QCPLineEnding head READ head WRITE setHead NOTIFY headChanged)
    Q_PROPERTY(QCPLineEnding tail READ tail WRITE setTail NOTIFY tailChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPItemLineOps<T>;

    QCPItemLine();
    virtual ~QCPItemLine() override;

    // getters:
    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] QPen selectedPen() const { return mSelectedPen; }

    [[nodiscard]] QCPLineEnding head() const { return mHead; }

    [[nodiscard]] QCPLineEnding tail() const { return mTail; }

    // setters;
    void setPen(const QPen& pen);
    void setSelectedPen(const QPen& pen);
    void setHead(const QCPLineEnding& head);
    void setTail(const QCPLineEnding& tail);

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;


    const QCPItemPositionOps start;
    const QCPItemPositionOps end;

signals:
    void penChanged(const QPen& pen);
    void selectedPenChanged(const QPen& selectedPen);
    void headChanged(const QCPLineEnding& head);
    void tailChanged(const QCPLineEnding& tail);

protected:
    // The layer's spatial index asks this; where the data itself is, dataRect() answers.
    [[nodiscard]] std::optional<QCPItemExtent> indexExtent() const override;
    // property members:
    QPen mPen, mSelectedPen;
    QCPLineEnding mHead, mTail;

    // non-virtual methods:
    [[nodiscard]] QPen mainPen() const;

private:
    void followTheme(const QCPTheme& theme) override;
};

// Positions: start, end (coordinates in the position's current type, see QCPItemOps).
template <typename T, typename Self>
class QCPItemLineOps : public QCPItemOps<T, qcp::OpsRet<Self, QCPItemLineOps<T>>>
{
    using Base = QCPItemOps<T, qcp::OpsRet<Self, QCPItemLineOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setStart(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.start.set(position); });
    }
    Ret setEnd(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.end.set(position); });
    }
    Ret setHead(const QCPLineEnding& head)
    {
        return this->apply([&](T& i) { i.setHead(head); });
    }
    Ret setTail(const QCPLineEnding& tail)
    {
        return this->apply([&](T& i) { i.setTail(tail); });
    }
};

#endif // QCP_ITEM_LINE_H
