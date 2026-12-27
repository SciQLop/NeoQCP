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

#ifndef QCP_POLARGRID_H
#define QCP_POLARGRID_H

#include "../handle-fwd.h"
#include "../global.h"
#include "../handle-ops.h"
#include "radialaxis.h"

class QCPPolarArea;
class QCPPolarAxisAngular;

class QCP_LIB_DECL QCPPolarGrid : public QCPLayerable
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(
        QCPPolarAxisRadial* radialAxis READ radialAxisRaw WRITE setRadialAxisRaw NOTIFY
            radialAxisChanged)
    Q_PROPERTY(GridTypes type READ type WRITE setType NOTIFY typeChanged)
    Q_PROPERTY(
        GridTypes subGridType READ subGridType WRITE setSubGridType NOTIFY subGridTypeChanged)
    Q_PROPERTY(bool antialiasedSubGrid READ antialiasedSubGrid WRITE setAntialiasedSubGrid NOTIFY
                   antialiasedSubGridChanged)
    Q_PROPERTY(bool antialiasedZeroLine READ antialiasedZeroLine WRITE setAntialiasedZeroLine NOTIFY
                   antialiasedZeroLineChanged)
    Q_PROPERTY(QPen angularPen READ angularPen WRITE setAngularPen NOTIFY angularPenChanged)
    Q_PROPERTY(QPen angularSubGridPen READ angularSubGridPen WRITE setAngularSubGridPen NOTIFY
                   angularSubGridPenChanged)
    Q_PROPERTY(QPen radialPen READ radialPen WRITE setRadialPen NOTIFY radialPenChanged)
    Q_PROPERTY(QPen radialSubGridPen READ radialSubGridPen WRITE setRadialSubGridPen NOTIFY
                   radialSubGridPenChanged)
    Q_PROPERTY(QPen radialZeroLinePen READ radialZeroLinePen WRITE setRadialZeroLinePen NOTIFY
                   radialZeroLinePenChanged)
    /// \endcond

public:
    /*!
      TODO
    */
    enum GridType
    {
        gtAngular = 0x01 ///<
        ,
        gtRadial = 0x02 ///<
        ,
        gtAll = 0xFF ///<
        ,
        gtNone = 0x00 ///<
    };
    Q_ENUM(GridType)
    Q_DECLARE_FLAGS(GridTypes, GridType)
    Q_FLAG(GridTypes)

    template <typename T>
    using OpsFor = QCPPolarGridOps<T>;

private:
    friend class QCPPolarArea;
    explicit QCPPolarGrid(QCPPolarArea* area);

public:
    // Out of line: it unlists from the area, whose definition needs this class complete.
    virtual ~QCPPolarGrid() override;

    // getters:
    [[nodiscard]] qcp::HandleFor<QCPPolarAxisRadial> radialAxis() const
    {
        return qcp::makeHandle<qcp::HandleFor<QCPPolarAxisRadial>>(mRadialAxis);
    }

    [[nodiscard]] GridTypes type() const { return mType; }

    [[nodiscard]] GridTypes subGridType() const { return mSubGridType; }

    [[nodiscard]] bool antialiasedSubGrid() const { return mAntialiasedSubGrid; }

    [[nodiscard]] bool antialiasedZeroLine() const { return mAntialiasedZeroLine; }

    [[nodiscard]] QPen angularPen() const { return mAngularPen; }

    [[nodiscard]] QPen angularSubGridPen() const { return mAngularSubGridPen; }

    [[nodiscard]] QPen radialPen() const { return mRadialPen; }

    [[nodiscard]] QPen radialSubGridPen() const { return mRadialSubGridPen; }

    [[nodiscard]] QPen radialZeroLinePen() const { return mRadialZeroLinePen; }

    // setters:
    void setRadialAxis(const QCPHandle<QCPPolarAxisRadial>& axis);
    void setType(GridTypes type);
    void setSubGridType(GridTypes type);
    void setAntialiasedSubGrid(bool enabled);
    void setAntialiasedZeroLine(bool enabled);
    void setAngularPen(const QPen& pen);
    void setAngularSubGridPen(const QPen& pen);
    void setRadialPen(const QPen& pen);
    void setRadialSubGridPen(const QPen& pen);
    void setRadialZeroLinePen(const QPen& pen);

signals:
    void radialAxisChanged(QCPPolarAxisRadial* radialAxis);
    void typeChanged(QCPPolarGrid::GridTypes type);
    void subGridTypeChanged(QCPPolarGrid::GridTypes subGridType);
    void antialiasedSubGridChanged(bool antialiasedSubGrid);
    void antialiasedZeroLineChanged(bool antialiasedZeroLine);
    void angularPenChanged(const QPen& angularPen);
    void angularSubGridPenChanged(const QPen& angularSubGridPen);
    void radialPenChanged(const QPen& radialPen);
    void radialSubGridPenChanged(const QPen& radialSubGridPen);
    void radialZeroLinePenChanged(const QPen& radialZeroLinePen);

protected:
    // property members:
    GridTypes mType;
    GridTypes mSubGridType;
    bool mAntialiasedSubGrid, mAntialiasedZeroLine;
    QPen mAngularPen, mAngularSubGridPen;
    QPen mRadialPen, mRadialSubGridPen, mRadialZeroLinePen;

    // non-property members:
    QCPPolarArea* mArea;
    QCPHandle<QCPPolarAxisRadial> mRadialAxis;

    // reimplemented virtual methods:
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;

    // non-virtual methods:
    [[nodiscard]] bool showsZeroRing() const;
    void drawZeroRing(QCPPainter* painter, const QPointF& center);
    void drawRadialGrid(QCPPainter* painter, const QPointF& center, const QVector<double>& coords,
                        const QPen& pen);
    void drawAngularGrid(QCPPainter* painter, const QPointF& center, double radius,
                         const QVector<QPointF>& ticksCosSin, const QPen& pen);

private:
    Q_DISABLE_COPY_MOVE(QCPPolarGrid)

    void followTheme(const QCPTheme& theme) override;

    // What the Q_PROPERTY READs and WRITEs name: Qt's property system hands a pointer, the public
    // setter takes a handle and refuses a dead one.
    [[nodiscard]] QCPPolarAxisRadial* radialAxisRaw() const { return mRadialAxis.get(); }
    void setRadialAxisRaw(QCPPolarAxisRadial* axis)
    {
        setRadialAxis(QCPHandle<QCPPolarAxisRadial>(axis));
    }
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QCPPolarGrid::GridTypes)


// The handle of QCPPolarGrid: what add<T>() returns for it.
template <typename T, typename Self>
class QCPPolarGridOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPPolarGridOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPPolarGridOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setType(QCPPolarGrid::GridTypes type)
    {
        return this->apply([&](T& o) { o.setType(type); });
    }
    Ret setSubGridType(QCPPolarGrid::GridTypes type)
    {
        return this->apply([&](T& o) { o.setSubGridType(type); });
    }
    Ret setAntialiasedSubGrid(bool enabled)
    {
        return this->apply([&](T& o) { o.setAntialiasedSubGrid(enabled); });
    }
    Ret setAntialiasedZeroLine(bool enabled)
    {
        return this->apply([&](T& o) { o.setAntialiasedZeroLine(enabled); });
    }
    Ret setAngularPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setAngularPen(pen); });
    }
    Ret setAngularSubGridPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setAngularSubGridPen(pen); });
    }
    Ret setRadialPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setRadialPen(pen); });
    }
    Ret setRadialSubGridPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setRadialSubGridPen(pen); });
    }
    Ret setRadialZeroLinePen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setRadialZeroLinePen(pen); });
    }
    Ret setRadialAxis(const QCPHandle<QCPPolarAxisRadial>& axis)
    {
        return this->apply([&](T& o) { o.setRadialAxis(axis); });
    }
};

#endif // QCP_POLARGRID_H
