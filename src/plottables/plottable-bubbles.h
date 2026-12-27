#pragma once

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../data-adapters.h"
#include "../global.h"
#include "../layoutelements/layoutelement-legend.h"
#include "../misuse.h"
#include "plottable-colormapped.h"
#include "plottable1d.h"

#include <QPointer>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

class QCPBubbles;

class QCP_LIB_DECL QCPBubblesData
{
public:
    QCPBubblesData();
    QCPBubblesData(double key, double value, double size, double color);

    [[nodiscard]] inline double sortKey() const { return key; }
    [[nodiscard]] inline static QCPBubblesData fromSortKey(double sortKey)
    {
        return QCPBubblesData(sortKey, 0, 0, 0);
    }
    [[nodiscard]] inline static bool sortKeyIsMainKey() { return true; }
    [[nodiscard]] inline double mainKey() const { return key; }
    [[nodiscard]] inline double mainValue() const { return value; }
    [[nodiscard]] inline QCPRange valueRange() const { return QCPRange(value, value); }

    double key, value, size, color;
};

Q_DECLARE_TYPEINFO(QCPBubblesData, Q_PRIMITIVE_TYPE);

/*!
  How the axis rect and the polar area make bubbles: the colour values (none draws the cycle colour),
  the smallest and largest diameters, the gradient of the values, the name, and the axes of an axis rect.
*/
struct QCP_LIB_DECL QCPBubbleOptions
{
    std::optional<std::vector<double>> values = std::nullopt;
    std::pair<QCP::PixelLength, QCP::PixelLength> diameters {
        QCP::PixelLength { 4.0 }, QCP::PixelLength { 40.0 }
    };
    std::optional<QCPColorGradient> gradient = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  Bubbles: one disc per row at (key, value), its area proportional to its size between the size
  range's ends (the data's smallest and largest sizes, or setSizeRange()). The diameter is in
  pixels, so a disc stays round on any axis scale and a polar area. Large discs are drawn first so
  the small ones stay visible and clickable. Colours by value follow the area's colour scale.
*/
class QCP_LIB_DECL QCPBubbles : public QCPPlottable1D<QCPBubblesData, QCPColorMapped>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPBubbles)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(
        QCP::PixelLength minimumDiameter READ minimumDiameter WRITE setMinimumDiameter NOTIFY
            diametersChanged)
    Q_PROPERTY(
        QCP::PixelLength maximumDiameter READ maximumDiameter WRITE setMaximumDiameter NOTIFY
            diametersChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPBubblesOps<T>;

    QCPBubbles();
    template <QCPNumberRange K, QCPNumbersOnly V, QCPNumbersOnly S>
    QCPBubbles(K&& keys, V&& values, S&& sizes, bool alreadySorted = false)
            : QCPBubbles()
    {
        setData(std::forward<K>(keys), std::forward<V>(values), std::forward<S>(sizes),
                alreadySorted);
    }
    ~QCPBubbles() override;

    [[nodiscard]] QCPRowsFeed<QCPBubbles> feed();

    using QCPPlottable1D<QCPBubblesData, QCPColorMapped>::setData;
    using QCPPlottable1D<QCPBubblesData, QCPColorMapped>::addData;
    void setData(std::vector<double> keys, std::vector<double> values,
                 std::vector<double> sizes, std::vector<double> colors,
                 bool alreadySorted = false);
    void setData(std::vector<double> keys, std::vector<double> values, std::vector<double> sizes,
                 bool alreadySorted = false);

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly S = qcp::Doubles, QCPNumbersOnly C = qcp::Doubles>
    void setData(K&& keys, V&& values, S&& sizes, C&& colors, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)),
                qcp::toDoubles(std::forward<S>(sizes)),
                qcp::toDoubles(std::forward<C>(colors)), alreadySorted);
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly S = qcp::Doubles>
    void setData(K&& keys, V&& values, S&& sizes, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)),
                qcp::toDoubles(std::forward<S>(sizes)), alreadySorted);
    }
    void addData(std::vector<double> keys, std::vector<double> values,
                 std::vector<double> sizes, std::vector<double> colors,
                 bool alreadySorted = false);
    void addData(std::vector<double> keys, std::vector<double> values, std::vector<double> sizes,
                 bool alreadySorted = false);

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly S = qcp::Doubles, QCPNumbersOnly C = qcp::Doubles>
    void addData(K&& keys, V&& values, S&& sizes, C&& colors, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)),
                qcp::toDoubles(std::forward<S>(sizes)),
                qcp::toDoubles(std::forward<C>(colors)), alreadySorted);
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly S = qcp::Doubles>
    void addData(K&& keys, V&& values, S&& sizes, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)),
                qcp::toDoubles(std::forward<S>(sizes)), alreadySorted);
    }
    void addData(double key, double value, double size, double color);

    [[nodiscard]] QCP::PixelLength minimumDiameter() const { return mMinimumDiameter; }
    [[nodiscard]] QCP::PixelLength maximumDiameter() const { return mMaximumDiameter; }
    void setMinimumDiameter(QCP::PixelLength diameter);
    void setMaximumDiameter(QCP::PixelLength diameter);
    void setDiameters(QCP::PixelLength minimum, QCP::PixelLength maximum);
    void setPen(const QPen& pen) override;

    //! The size range the diameters map from: the one setSizeRange() fixed, or the data's sizes.
    [[nodiscard]] QCPRange sizeRange() const;
    //! Fixes the ends of the size mapping; an invalid range is misuse and changes nothing.
    void setSizeRange(double minimum, double maximum);
    void setSizeRange(const QCPRange& range);
    //! The diameter in pixels of a disc of \a size; its area grows linearly from the range's ends.
    [[nodiscard]] double diameterForSize(double size) const;

    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;

    [[nodiscard]] bool joinsOnArrival() const override { return mHasColors; }

signals:
    void diametersChanged(QCP::PixelLength minimumDiameter, QCP::PixelLength maximumDiameter);

protected:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void rowsChanged() override;
    void cycleColorsChanged() override;

private:
    friend class QCPBubbleSizeLegendItem;
    friend class TestBubbles;
    [[nodiscard]] bool showsColorScale() const override { return mHasColors; }

    QCP::PixelLength mMinimumDiameter { 4.0 };
    QCP::PixelLength mMaximumDiameter { 40.0 };
    std::optional<QCPRange> mFixedSizeRange;
    mutable QCPRange mAutoSizeRange;
    mutable bool mAutoSizeValid = false;
    bool mHasColors = false;
};

using QCPBubblesFeed = QCPRowsFeed<QCPBubbles>;

/*! One size row in a legend: a disc drawn by the bubbles' size mapping and the size as text. */
class QCP_LIB_DECL QCPBubbleSizeLegendItem : public QCPLegendItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPBubbleSizeLegendItem)

public:
    QCPBubbleSizeLegendItem(QCPLegend* parent, QCPBubbles* bubbles, double size);

    [[nodiscard]] qcp::HandleFor<QCPBubbles> bubbles() const;
    [[nodiscard]] double size() const { return mSize; }
    [[nodiscard]] QCP::PixelLength diameter() const;
    [[nodiscard]] QSize minimumOuterSizeHint() const override;

protected:
    [[nodiscard]] QCPTeardown* representedRaw() const override
    {
        return mRepresented.isNull() ? nullptr : static_cast<QCPTeardown*>(mRepresented.data());
    }
    void draw(QCPPainter* painter) override;

private:
    [[nodiscard]] QFont effectiveFont() const;

    QCPHandle<QCPBubbles> mBubbles;
    QPointer<QCPPlottable> mRepresented;
    double mSize;
};

template <typename T, typename Self>
class QCPBubblesOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPBubblesOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPBubblesOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setSizeRange(double minimum, double maximum)
    {
        return this->apply([&](T& b) { b.setSizeRange(minimum, maximum); });
    }
    Ret setDiameters(QCP::PixelLength minimum, QCP::PixelLength maximum)
    {
        return this->apply([&](T& b) { b.setDiameters(minimum, maximum); });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly S = qcp::Doubles>
    Ret setData(K&& keys, V&& values, S&& sizes, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& b)
            {
                b.setData(std::forward<K>(keys), std::forward<V>(values), std::forward<S>(sizes),
                          alreadySorted);
            });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly S = qcp::Doubles, QCPNumbersOnly C = qcp::Doubles>
    Ret setData(K&& keys, V&& values, S&& sizes, C&& colors, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& b)
            {
                b.setData(std::forward<K>(keys), std::forward<V>(values), std::forward<S>(sizes),
                          std::forward<C>(colors), alreadySorted);
            });
    }
    Ret setMinimumDiameter(QCP::PixelLength diameter)
    {
        return this->apply([&](T& o) { o.setMinimumDiameter(diameter); });
    }
    Ret setMaximumDiameter(QCP::PixelLength diameter)
    {
        return this->apply([&](T& o) { o.setMaximumDiameter(diameter); });
    }
};

namespace qcp::detail
{
//! What bubbles() of an axis rect and of a polar area do. \a make adds the bubbles to their axes.
template <typename Make>
auto bubblesOf(Make make, std::vector<double> keys, std::vector<double> values,
               std::vector<double> sizes, const QCPBubbleOptions& options) -> decltype(make())
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, sizes),
                        "bubbles need one value and one size per key", { });
    QCP_CHECK_OR_RETURN(!options.values || options.values->size() == keys.size(),
                        "each bubble needs one colour value", { });
    const auto plot = make();
    if (!plot)
        return plot;
    plot->setDiameters(options.diameters.first, options.diameters.second);
    if (options.gradient)
        plot->setGradient(*options.gradient);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    if (options.values)
    {
        plot->setData(std::move(keys), std::move(values), std::move(sizes), *options.values);
        plot->rescaleDataRange();
    }
    else
        plot->setData(std::move(keys), std::move(values), std::move(sizes));
    return plot;
}
} // namespace qcp::detail
