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

#ifndef QCP_SELECTIONDECORATOR_BRACKET_H
#define QCP_SELECTIONDECORATOR_BRACKET_H

#include "plottables/plottable.h"
#include "coords.h"

#include <QPolygonF>

class QCPDrawContext;

class QCP_LIB_DECL QCPSelectionDecoratorBracket : public QCPSelectionDecorator
{
    Q_GADGET

public:
    /*!
      Defines which shape is drawn at the boundaries of selected data ranges.

      Some of the bracket styles further allow specifying a height and/or width, see \ref
      setBracketHeight and \ref setBracketWidth.
    */
    enum BracketStyle
    {
        bsSquareBracket ///< A square bracket is drawn.
        ,
        bsHalfEllipse ///< A half ellipse is drawn. The size of the ellipse is given by the bracket
                      ///< width/height properties.
        ,
        bsEllipse ///< An ellipse is drawn. The size of the ellipse is given by the bracket
                  ///< width/height properties.
        ,
        bsPlus ///< A plus is drawn.
        ,
        bsUserStyle ///< Start custom bracket styles at this index when subclassing and
                    ///< reimplementing \ref drawBracket.
    };
    Q_ENUM(BracketStyle)

    QCPSelectionDecoratorBracket();
    virtual ~QCPSelectionDecoratorBracket() override;

    // getters:
    [[nodiscard]] QPen bracketPen() const { return mBracketPen; }

    [[nodiscard]] QBrush bracketBrush() const { return mBracketBrush; }

    [[nodiscard]] QCP::PixelLength bracketWidth() const { return QCP::PixelLength { double(mBracketWidth) }; }

    [[nodiscard]] QCP::PixelLength bracketHeight() const { return QCP::PixelLength { double(mBracketHeight) }; }

    [[nodiscard]] BracketStyle bracketStyle() const { return mBracketStyle; }

    [[nodiscard]] bool tangentToData() const { return mTangentToData; }

    [[nodiscard]] int tangentAverage() const { return mTangentAverage; }

    // setters:
    void setBracketPen(const QPen& pen);
    void setBracketBrush(const QBrush& brush);
    void setBracketWidth(QCP::PixelLength width);
    void setBracketHeight(QCP::PixelLength height);
    void setBracketStyle(BracketStyle style);
    void setTangentToData(bool enabled);
    void setTangentAverage(int pointCount);

    // introduced virtual methods:
    virtual void drawBracket(QCPPainter* painter, int direction) const;

    /*! Records \a selection's brackets as draw commands instead of drawing them with a painter, so
      that a recorded plottable draws them after its own geometry. Returns false when the bracket
      style is a custom one: the caller then draws \ref drawDecoration through a painter callback,
      which lands with the plottable's other painted content.
    */
    [[nodiscard]] bool recordDecoration(QCPDrawContext& context, QCPDataSelection selection) const;

    // virtual methods:
    virtual void drawDecoration(QCPPainter* painter, QCPDataSelection selection) override;

protected:
    // property members:
    QPen mBracketPen;
    QBrush mBracketBrush;
    double mBracketWidth;
    double mBracketHeight;
    BracketStyle mBracketStyle;
    bool mTangentToData;
    int mTangentAverage;

    // non-virtual methods:
    [[nodiscard]] QList<QPolygonF> bracketOutline(int direction) const;
    [[nodiscard]] double getTangentAngle(const QCPPlottableInterface1D* interface1d,
                                         qsizetype dataIndex, int direction) const;
    [[nodiscard]] QPointF getPixelCoordinates(const QCPPlottableInterface1D* interface1d,
                                              qsizetype dataIndex) const;
    [[nodiscard]] int openDirection() const;
};

#endif // QCP_SELECTIONDECORATOR_BRACKET_H
