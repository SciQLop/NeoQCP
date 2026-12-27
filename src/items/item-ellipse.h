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

#ifndef QCP_ITEM_ELLIPSE_H
#define QCP_ITEM_ELLIPSE_H

#include "../handle-fwd.h"
#include "../global.h"
#include "item.h"

class QCPPainter;
class QCustomPlot;

class QCP_LIB_DECL QCPItemEllipse : public QCPItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemEllipse)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(QPen selectedPen READ selectedPen WRITE setSelectedPen NOTIFY selectedPenChanged)
    Q_PROPERTY(QBrush brush READ brush WRITE setBrush NOTIFY brushChanged)
    Q_PROPERTY(
        QBrush selectedBrush READ selectedBrush WRITE setSelectedBrush NOTIFY selectedBrushChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPItemEllipseOps<T>;

    QCPItemEllipse();
    virtual ~QCPItemEllipse() override;

    // getters:
    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] QPen selectedPen() const { return mSelectedPen; }

    [[nodiscard]] QBrush brush() const { return mBrush; }

    [[nodiscard]] QBrush selectedBrush() const { return mSelectedBrush; }

    // setters;
    void setPen(const QPen& pen);
    void setSelectedPen(const QPen& pen);
    void setBrush(const QBrush& brush);
    void setSelectedBrush(const QBrush& brush);

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;


    const QCPItemPositionOps topLeft;
    const QCPItemPositionOps bottomRight;
    const QCPItemAnchorOps topLeftRim;
    const QCPItemAnchorOps top;
    const QCPItemAnchorOps topRightRim;
    const QCPItemAnchorOps right;
    const QCPItemAnchorOps bottomRightRim;
    const QCPItemAnchorOps bottom;
    const QCPItemAnchorOps bottomLeftRim;
    const QCPItemAnchorOps left;
    const QCPItemAnchorOps center;

signals:
    void penChanged(const QPen& pen);
    void selectedPenChanged(const QPen& selectedPen);
    void brushChanged(const QBrush& brush);
    void selectedBrushChanged(const QBrush& selectedBrush);

protected:
    // The layer's spatial index asks this; where the data itself is, dataRect() answers.
    [[nodiscard]] std::optional<QCPItemExtent> indexExtent() const override;
    // property members:
    QPen mPen, mSelectedPen;
    QBrush mBrush, mSelectedBrush;

    // non-virtual methods:
    //! The box the anchors sit on, in pixels.
    [[nodiscard]] QRectF anchorRect() const;
    [[nodiscard]] QPen mainPen() const;
    [[nodiscard]] QBrush mainBrush() const;

private:
    void followTheme(const QCPTheme& theme) override;
};

// The fluent handle of a QCPItemEllipse; see QCPItemOps for the subclass contract.
template <typename T, typename Self>
class QCPItemEllipseOps : public QCPItemOps<T, qcp::OpsRet<Self, QCPItemEllipseOps<T>>>
{
    using Base = QCPItemOps<T, qcp::OpsRet<Self, QCPItemEllipseOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setTopLeft(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.topLeft.set(position); });
    }

    Ret setBottomRight(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.bottomRight.set(position); });
    }

    Ret setSelectedPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setSelectedPen(pen); });
    }

    Ret setBrush(const QBrush& brush)
    {
        return this->apply([&](T& o) { o.setBrush(brush); });
    }

    Ret setSelectedBrush(const QBrush& brush)
    {
        return this->apply([&](T& o) { o.setSelectedBrush(brush); });
    }
};

#endif // QCP_ITEM_ELLIPSE_H
