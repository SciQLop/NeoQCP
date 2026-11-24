#pragma once

#include "../handle-fwd.h"
#include "../misuse.h"
#include "../layoutelements/layoutelement-legend.h"
#include <QPointer>

class QCPPlottable;
class QCPPlottableGroupLegendItem;

/*! \class QCPPlottableGroup
  \brief A set of plottables shown as one legend row.

  Create it with \ref QCustomPlot::addPlottableGroup and delete it with \ref
  QCustomPlot::removePlottableGroup. A member loses its own legend row while it is grouped and
  gets it back when it leaves (if it \ref QCPPlottable::wantsLegend). The group holds its
  members, it doesn't own them: \ref QCustomPlot::removePlottable takes a plottable out of its group.

  An empty group stays alive, without a legend row.

  A double-click on the row emits \ref doubleClicked; the group doesn't change visibility by itself,
  so its owner decides what a double-click means.
*/

class QCP_LIB_DECL QCPPlottableGroup : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPlottableGroup)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPPlottableGroupOps<T>;

    ~QCPPlottableGroup() override;

    //! Out of line: a handle of the forward-declared QCustomPlot needs its complete type.
    [[nodiscard]] QCPHandle<QCustomPlot> parentPlot() const;
    QString name() const { return mName; }
    void setName(const QString& name);

    [[nodiscard]] QList<QCPPlottableOps<QCPPlottable>> members() const;
    //! False for a null plottable or one of another QCustomPlot. A member of another group moves.
    [[nodiscard]] bool addMember(const QCPHandle<QCPPlottable>& plottable);
    void removeMember(const QCPHandle<QCPPlottable>& plottable);

    //! True when any member is shown (for a QCPGraph: visible with a visible component).
    [[nodiscard]] bool visible() const;
    void setVisible(bool visible);

signals:
    void membersChanged();
    void doubleClicked();
    void nameChanged(const QString& name);
    void visibleChanged(bool visible);

private:
    QCPPlottableGroup(QCustomPlot* parentPlot, const QString& name);
    //! The live members raw (K8): the classes that read them per legend-row draw build no handles.
    QList<QCPPlottable*> membersRaw() const;
    void detach(QCPPlottable* plottable, bool restoreRow);
    void updateLegendRow();
    void memberLeft();
    void markRowDirty();
    //! Signals visible() when it moved since the last signal: members change it from outside.
    void noteVisibility();

    QCustomPlot* mParentPlot;
    QString mName;
    QList<QPointer<QCPPlottable>> mMembers;
    QPointer<QCPPlottableGroupLegendItem> mLegendRow;
    bool mShown = false; // visible() as last signalled

    friend class QCustomPlot;
    friend class QCPPlottableGroupLegendItem; // reads membersRaw() per legend-row draw
};

/*! \class QCPPlottableGroupLegendItem
  \brief The legend row of a \ref QCPPlottableGroup: the first shown member's icon and the group
  name. Dimmed while the group is hidden.
*/
class QCP_LIB_DECL QCPPlottableGroupLegendItem : public QCPLegendItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPlottableGroupLegendItem)

public:
    QCPPlottableGroupLegendItem(QCPLegend* parent, QCPPlottableGroup* group);

    [[nodiscard]] QCPPlottableGroupOps<QCPPlottableGroup> group() const;
    //! The group name, after the busy symbol while a member is visually busy.
    [[nodiscard]] QString rowText(bool withBusySymbol = true) const;
    //! Read at draw time, so a legend-wide text colour change can't undo the dimming.
    [[nodiscard]] QColor effectiveTextColor() const;

protected:
    void draw(QCPPainter* painter) override;
    [[nodiscard]] QSize minimumOuterSizeHint() const override;

private:
    [[nodiscard]] QCPPlottable* iconMember() const;
    QCPPlottable* busyMember() const;

    QPointer<QCPPlottableGroup> mGroup;
};

// The handle of a plottable group: created and owned by QCustomPlot::add<QCPPlottableGroup>(name).
template <typename T, typename Self>
class QCPPlottableGroupOps : public QCPObjectOps<T, qcp::OpsRet<Self, QCPPlottableGroupOps<T>>>
{
    using Base = QCPObjectOps<T, qcp::OpsRet<Self, QCPPlottableGroupOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setName(const QString& name)
    {
        return this->apply([&](T& p) { p.setName(name); });
    }
    Ret setVisible(bool visible)
    {
        return this->apply([&](T& p) { p.setVisible(visible); });
    }

    // The group holds its members without owning them; the class setter refuses, reporting once.
    template <typename P>
    Ret addMember(const QCPHandle<P>& member)
    {
        return this->apply(
            [&](T& g)
            {
                // The class setter names a refusal; the chain goes on.
                if (!g.addMember(QCPHandle<QCPPlottable>(member)))
                    return;
            });
    }
    template <typename P>
    Ret removeMember(const QCPHandle<P>& member)
    {
        return this->apply(
            [&](T& g)
            { g.removeMember(QCPHandle<QCPPlottable>(member)); });
    }
};
