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

#ifndef QCP_ITEM_BRACKET_H
#define QCP_ITEM_BRACKET_H

#include "../handle-fwd.h"
#include "../coords.h"
#include "../global.h"
#include "item.h"

class QCPPainter;
class QCustomPlot;

class QCP_LIB_DECL QCPItemBracket : public QCPItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemBracket)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(QPen selectedPen READ selectedPen WRITE setSelectedPen NOTIFY selectedPenChanged)
    Q_PROPERTY(QCP::PixelLength length READ length WRITE setLength NOTIFY lengthChanged)
    Q_PROPERTY(BracketStyle style READ style WRITE setStyle NOTIFY styleChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPItemBracketOps<T>;

    /*!
      Defines the various visual shapes of the bracket item. The appearance can be further modified
      by \ref setLength and \ref setPen.

      \see setStyle
    */
    enum BracketStyle
    {
        bsSquare ///< A brace with angled edges
        ,
        bsRound ///< A brace with round edges
        ,
        bsCurly ///< A curly brace
        ,
        bsCalligraphic ///< A curly brace with varying stroke width giving a calligraphic impression
    };
    Q_ENUM(BracketStyle)

    QCPItemBracket();
    virtual ~QCPItemBracket() override;

    // getters:
    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] QPen selectedPen() const { return mSelectedPen; }

    [[nodiscard]] QCP::PixelLength length() const { return QCP::PixelLength { mLength }; }

    [[nodiscard]] BracketStyle style() const { return mStyle; }

    // setters;
    void setPen(const QPen& pen);
    void setSelectedPen(const QPen& pen);
    void setLength(QCP::PixelLength length);
    void setStyle(BracketStyle style);

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;


    const QCPItemPositionOps left;
    const QCPItemPositionOps right;
    const QCPItemAnchorOps center;

signals:
    void penChanged(const QPen& pen);
    void selectedPenChanged(const QPen& selectedPen);
    void lengthChanged(QCP::PixelLength length);
    void styleChanged(QCPItemBracket::BracketStyle style);

protected:
    // The layer's spatial index asks this; where the data itself is, dataRect() answers.
    [[nodiscard]] std::optional<QCPItemExtent> indexExtent() const override;
    // property members:
    QPen mPen, mSelectedPen;
    double mLength;
    BracketStyle mStyle;

    // non-virtual methods:
    //! Where the center anchor sits, in pixels.
    [[nodiscard]] QCP::Pixels centerPixel() const;
    [[nodiscard]] QPen mainPen() const;

private:
    void followTheme(const QCPTheme& theme) override;
};

// The fluent handle of a QCPItemBracket; see QCPItemOps for the subclass contract.
template <typename T, typename Self>
class QCPItemBracketOps : public QCPItemOps<T, qcp::OpsRet<Self, QCPItemBracketOps<T>>>
{
    using Base = QCPItemOps<T, qcp::OpsRet<Self, QCPItemBracketOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setLeft(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.left.set(position); });
    }

    Ret setRight(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.right.set(position); });
    }

    Ret setSelectedPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setSelectedPen(pen); });
    }

    Ret setLength(const QCP::PixelLength& length)
    {
        return this->apply([&](T& o) { o.setLength(length); });
    }

    Ret setStyle(QCPItemBracket::BracketStyle style)
    {
        return this->apply([&](T& o) { o.setStyle(style); });
    }
};

#endif // QCP_ITEM_BRACKET_H
