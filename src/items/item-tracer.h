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

#ifndef QCP_ITEM_TRACER_H
#define QCP_ITEM_TRACER_H

#include "../handle-fwd.h"
#include "../coords.h"
#include "../global.h"
#include "../items/item.h"
#include "../plottables/plottable.h"

class QCPPainter;
class QCustomPlot;

class QCP_LIB_DECL QCPItemTracer : public QCPItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemTracer)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(QPen selectedPen READ selectedPen WRITE setSelectedPen NOTIFY selectedPenChanged)
    Q_PROPERTY(QBrush brush READ brush WRITE setBrush NOTIFY brushChanged)
    Q_PROPERTY(
        QBrush selectedBrush READ selectedBrush WRITE setSelectedBrush NOTIFY selectedBrushChanged)
    Q_PROPERTY(QCP::PixelLength size READ size WRITE setSize NOTIFY sizeChanged)
    Q_PROPERTY(TracerStyle style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(QCPPlottable* target READ target WRITE setTargetRaw NOTIFY targetChanged)
    Q_PROPERTY(double key READ key WRITE setKey NOTIFY keyChanged)
    Q_PROPERTY(
        bool interpolating READ interpolating WRITE setInterpolating NOTIFY interpolatingChanged)
    Q_PROPERTY(int component READ component WRITE setComponent NOTIFY componentChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPItemTracerOps<T>;

    /*!
      The different visual appearances a tracer item can have. Some styles size may be controlled
      with \ref setSize.

      \see setStyle
    */
    enum TracerStyle
    {
        tsNone ///< The tracer is not visible
        ,
        tsPlus ///< A plus shaped crosshair with limited size
        ,
        tsCrosshair ///< A plus shaped crosshair which spans the complete axis rect
        ,
        tsCircle ///< A circle
        ,
        tsSquare ///< A square
    };
    Q_ENUM(TracerStyle)

    QCPItemTracer();
    virtual ~QCPItemTracer() override;

    // getters:
    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] QPen selectedPen() const { return mSelectedPen; }

    [[nodiscard]] QBrush brush() const { return mBrush; }

    [[nodiscard]] QBrush selectedBrush() const { return mSelectedBrush; }

    [[nodiscard]] QCP::PixelLength size() const { return QCP::PixelLength { mSize }; }

    [[nodiscard]] TracerStyle style() const { return mStyle; }

    //! The plottable this tracer follows, or an empty handle.
    [[nodiscard]] QCPHandle<QCPPlottable> target() const { return mTarget; }

    //! The followed component index (0 when none).
    [[nodiscard]] int component() const { return mComponent; }

    [[nodiscard]] double key() const { return mKey; }

    [[nodiscard]] bool interpolating() const { return mInterpolating; }

    // setters;
    void setPen(const QPen& pen);
    void setSelectedPen(const QPen& pen);
    void setBrush(const QBrush& brush);
    void setSelectedBrush(const QBrush& brush);
    void setSize(QCP::PixelLength size);
    void setStyle(TracerStyle style);
    //! Follows component \a component of \a target; an empty handle frees the tracer. A target
    //! that is not a QCPGraph, QCPCurve or QCPPolarGraph, a component outside its columns, or a
    //! dead handle is a misuse and changes nothing.
    void follow(const QCPHandle<QCPPlottable>& target, int component = 0);
    //! Changes the followed component; out of range is a misuse. Does nothing without a target
    //! (there is no target to select a column of).
    void setComponent(int component);
    void setKey(double key);
    void setInterpolating(bool enabled);

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;

    //! The graph the recorded position comes from: another one makes the recording stale.
    [[nodiscard]] const void* dataSourceIdentity() const override { return liveTarget(); }

    //! The target's revision: a new sample moves the tracer without a call on it.
    [[nodiscard]] quint64 dependencyRevision() const override;

    // non-virtual methods:
    void updatePosition();

    const QCPItemPositionOps position;

signals:
    void penChanged(const QPen& pen);
    void selectedPenChanged(const QPen& selectedPen);
    void brushChanged(const QBrush& brush);
    void selectedBrushChanged(const QBrush& selectedBrush);
    void sizeChanged(QCP::PixelLength size);
    void styleChanged(QCPItemTracer::TracerStyle style);
    void targetChanged(const QCPHandle<QCPPlottable>& target);
    void keyChanged(double key);
    void interpolatingChanged(bool interpolating);
    void componentChanged(int component);

protected:
    // property members:
    QPen mPen, mSelectedPen;
    QBrush mBrush, mSelectedBrush;
    double mSize;
    TracerStyle mStyle;
    QCPHandle<QCPPlottable> mTarget;
    int mComponent = 0;
    bool mFollowsTarget = false; // set by follow, so a target's death is told from no target
    double mKey;
    bool mInterpolating;

    [[nodiscard]] bool lostTarget() const
    {
        if (!mFollowsTarget)
            return false;
        QCPPlottable* const target = liveTarget();
        if (!target || mComponent < 0 || mComponent >= target->followedColumns())
            return true;
        // The target lost the column the tracer followed, or has no row to answer with.
        return !target->followedPoint(mKey, mComponent, mInterpolating).has_value();
    }

    //! The target it follows belongs to the plot it is leaving.
    void didLeavePlot() override { follow(nullptr); }

    // non-virtual methods:
    [[nodiscard]] QPen mainPen() const;
    [[nodiscard]] QBrush mainBrush() const;

private:
    void followTheme(const QCPTheme& theme) override;
    //! The followed plottable, or null once it is gone or tearing down.
    [[nodiscard]] QCPPlottable* liveTarget() const { return mTarget.get(); }

    // Raw, for the plot's walk over every item when it lets a plottable go (no handle per item).
    [[nodiscard]] QCPPlottable* targetRaw() const { return liveTarget(); }
    //! What the Q_PROPERTY WRITE names: Qt's property system hands a pointer, the public setter
    //! takes a handle and refuses a dead one.
    void setTargetRaw(QCPPlottable* target, int component = 0);

    friend class QCustomPlot;
};

// The fluent handle of a QCPItemTracer; see QCPItemOps for the subclass contract.
template <typename T, typename Self>
class QCPItemTracerOps : public QCPItemOps<T, qcp::OpsRet<Self, QCPItemTracerOps<T>>>
{
    using Base = QCPItemOps<T, qcp::OpsRet<Self, QCPItemTracerOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setPosition(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.position.set(position); });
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

    // The target component to follow; a dead handle is refused with one misuse (use with() and
    // nullptr to detach).
    Ret follow(const QCPHandle<QCPPlottable>& target, int component = 0)
    {
        return this->apply(
            [&](T& o)
            {
                o.follow(target, component);
            });
    }

    Ret setComponent(int component)
    {
        return this->apply([&](T& o) { o.setComponent(component); });
    }

    Ret setSize(const QCP::PixelLength& size)
    {
        return this->apply([&](T& o) { o.setSize(size); });
    }

    Ret setStyle(QCPItemTracer::TracerStyle style)
    {
        return this->apply([&](T& o) { o.setStyle(style); });
    }

    Ret setKey(double key)
    {
        return this->apply([&](T& o) { o.setKey(key); });
    }

    Ret setInterpolating(bool enabled)
    {
        return this->apply([&](T& o) { o.setInterpolating(enabled); });
    }
};

#endif // QCP_ITEM_TRACER_H
