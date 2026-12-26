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

#ifndef QCP_LINEENDING_H
#define QCP_LINEENDING_H

#include "global.h"
#include "coords.h"
#include "vector2d.h"

#include <QPainterPath>

class QCPPainter;

class QCP_LIB_DECL QCPLineEnding
{
    Q_GADGET
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(EndingStyle style READ style WRITE setStyle)
    Q_PROPERTY(QCP::PixelLength width READ width WRITE setWidth)
    Q_PROPERTY(QCP::PixelLength length READ length WRITE setLength)
    Q_PROPERTY(bool inverted READ inverted WRITE setInverted)
    /// \endcond

public:
    /*!
      Defines the type of ending decoration for line-like items, e.g. an arrow.

      \image html QCPLineEnding.png

      The width and length of these decorations can be controlled with the functions \ref setWidth
      and \ref setLength. Some decorations like \ref esDisc, \ref esSquare, \ref esDiamond and \ref
      esBar only support a width, the length property is ignored.

      \see QCPItemLine::setHead, QCPItemLine::setTail, QCPItemCurve::setHead, QCPItemCurve::setTail,
      QCPAxis::setLowerEnding, QCPAxis::setUpperEnding
    */
    enum EndingStyle
    {
        esNone ///< No ending decoration
        ,
        esFlatArrow ///< A filled arrow head with a straight/flat back (a triangle)
        ,
        esSpikeArrow ///< A filled arrow head with an indented back
        ,
        esLineArrow ///< A non-filled arrow head with open back
        ,
        esDisc ///< A filled circle
        ,
        esSquare ///< A filled square
        ,
        esDiamond ///< A filled diamond (45 degrees rotated square)
        ,
        esBar ///< A bar perpendicular to the line
        ,
        esHalfBar ///< A bar perpendicular to the line, pointing out to only one side (to which side
                  ///< can be changed with \ref setInverted)
        ,
        esSkewedBar ///< A bar that is skewed (skew controllable via \ref setLength)
    };
    Q_ENUM(EndingStyle)

    QCPLineEnding();
    QCPLineEnding(EndingStyle style, QCP::PixelLength width = QCP::PixelLength { 8 }, QCP::PixelLength length = QCP::PixelLength { 10 }, bool inverted = false);

    // getters:
    [[nodiscard]] EndingStyle style() const { return mStyle; }

    [[nodiscard]] QCP::PixelLength width() const { return QCP::PixelLength { mWidth }; }

    [[nodiscard]] QCP::PixelLength length() const { return QCP::PixelLength { mLength }; }

    [[nodiscard]] bool inverted() const { return mInverted; }

    // setters:
    void setStyle(EndingStyle style);
    void setWidth(QCP::PixelLength width);
    void setLength(QCP::PixelLength length);
    void setInverted(bool inverted);

    // non-property methods:
    bool operator==(const QCPLineEnding&) const = default;
    [[nodiscard]] double boundingDistance() const;
    [[nodiscard]] double realLength() const;
    void draw(QCPPainter* painter, const QCPVector2D& pos, const QCPVector2D& dir) const;
    void draw(QCPPainter* painter, const QCPVector2D& pos, double angle) const;

    //! The ending's outline with its tip at the origin, pointing along \a direction. \a penWidth
    //! is the width of the pen it is drawn with: a skewed bar is shifted along the line by half of
    //! it.
    [[nodiscard]] QPainterPath path(const QCPVector2D& direction, double penWidth) const;

    //! Whether a brush fills the ending (a solid shape), or the pen alone strokes it.
    [[nodiscard]] bool filled() const;

    //! The pen to draw this ending with, given the pen of the line it decorates.
    [[nodiscard]] QPen penFor(const QPen& base) const;

    //! The brush to fill this ending with, given the pen of the line it decorates.
    [[nodiscard]] QBrush brushFor(const QPen& base) const;

protected:
    // property members:
    EndingStyle mStyle;
    double mWidth, mLength;
    bool mInverted;
};

Q_DECLARE_TYPEINFO(QCPLineEnding, Q_MOVABLE_TYPE);

#endif // QCP_LINEENDING_H
