#pragma once

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../global.h"
#include "plottable1d.h"

#include <vector>

class QCPEvents;

class QCP_LIB_DECL QCPEventsData
{
public:
    QCPEventsData();
    QCPEventsData(double key, double line);

    [[nodiscard]] inline double sortKey() const { return key; }
    [[nodiscard]] inline static QCPEventsData fromSortKey(double sortKey)
    {
        return QCPEventsData(sortKey, 0);
    }
    [[nodiscard]] inline static bool sortKeyIsMainKey() { return true; }
    [[nodiscard]] inline double mainKey() const { return key; }
    [[nodiscard]] inline double mainValue() const { return line; }
    [[nodiscard]] inline QCPRange valueRange() const { return QCPRange(line, line); }

    double key, line;
};

Q_DECLARE_TYPEINFO(QCPEventsData, Q_PRIMITIVE_TYPE);

/*!
  Event ticks: one row per event, a key (when it happens) and a line (where its tick sits).

  A tick runs from \a line to \a line + length in value units. Only one tick per pixel column and
  line is recorded, so a million events record what the width of the plot can show. The pixel bins
  follow the frame's key window: a pan inside it reuses the recording, a zoom records again.
*/
class QCP_LIB_DECL QCPEvents : public QCPPlottable1D<QCPEventsData>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPEvents)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(double length READ length WRITE setLength NOTIFY lengthChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPEventsOps<T>;

    QCPEvents();
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPEvents(K&& keys, V&& lines, bool alreadySorted = false) : QCPEvents()
    {
        setData(std::forward<K>(keys), std::forward<V>(lines), alreadySorted);
    }
    ~QCPEvents() override;

    [[nodiscard]] QCPRowsFeed<QCPEvents> feed();

    [[nodiscard]] double length() const { return mLength; }
    void setLength(double length);

    using QCPPlottable1D<QCPEventsData>::setData;
    using QCPPlottable1D<QCPEventsData>::addData;
    void setData(std::vector<double> keys, std::vector<double> lines,
                 bool alreadySorted = false);
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void setData(K&& keys, V&& lines, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(lines)), alreadySorted);
    }
    void addData(std::vector<double> keys, std::vector<double> lines,
                 bool alreadySorted = false);
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void addData(K&& keys, V&& lines, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(lines)), alreadySorted);
    }
    void addData(double key, double line);

    [[nodiscard]] QCPRange dataValueRange(qsizetype index) const override;
    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect,
                                                  bool onlySelectable) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;

signals:
    void lengthChanged(double length);

protected:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;

private:
    friend class TestEvents;
    double mLength = 0.8;
};

using QCPEventsFeed = QCPRowsFeed<QCPEvents>;

template <typename T, typename Self>
class QCPEventsOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPEventsOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPEventsOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setLength(double length)
    {
        return this->apply([&](T& e) { e.setLength(length); });
    }
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    Ret setData(K&& keys, V&& lines, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& e) { e.setData(std::forward<K>(keys), std::forward<V>(lines), alreadySorted); });
    }
};
