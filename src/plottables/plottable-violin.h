#pragma once

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../data-adapters.h"
#include "../global.h"
#include "plottable1d.h"

#include <QVector>
#include <optional>
#include <vector>

class QCPViolin;

class QCP_LIB_DECL QCPViolinData
{
public:
    QCPViolinData();
    QCPViolinData(double key, double minimum, double lowerQuartile, double median,
                  double upperQuartile, double maximum);

    [[nodiscard]] inline double sortKey() const { return key; }
    [[nodiscard]] inline static QCPViolinData fromSortKey(double sortKey)
    {
        return QCPViolinData(sortKey, 0, 0, 0, 0, 0);
    }
    [[nodiscard]] inline static bool sortKeyIsMainKey() { return true; }
    [[nodiscard]] inline double mainKey() const { return key; }
    [[nodiscard]] inline double mainValue() const { return median; }
    [[nodiscard]] inline QCPRange valueRange() const { return QCPRange(minimum, maximum); }

    double key, minimum, lowerQuartile, median, upperQuartile, maximum;
};

Q_DECLARE_TYPEINFO(QCPViolinData, Q_PRIMITIVE_TYPE);

/*!
  Violins: one Gaussian kernel density per key, drawn as a symmetric filled body of \ref width key
  units. The bandwidth follows Scott's rule unless \ref setBandwidth fixes it; the density is
  sampled at 128 points between the smallest and largest finite sample. Each row keeps its finite
  samples beside the numeric row columns; the five-number summary and the density are computed from
  them when rows arrive or the bandwidth changes. A row with no samples draws nothing. Median,
  quartile and mean marks are drawn inside the body when enabled.
*/
class QCP_LIB_DECL QCPViolin : public QCPPlottable1D<QCPViolinData>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPViolin)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(double width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(bool median READ median WRITE setMedian NOTIFY medianChanged)
    Q_PROPERTY(bool quartiles READ quartiles WRITE setQuartiles NOTIFY quartilesChanged)
    Q_PROPERTY(bool mean READ mean WRITE setMean NOTIFY meanChanged)
    Q_PROPERTY(bool extrema READ extrema WRITE setExtrema NOTIFY extremaChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPViolinOps<T>;

    static constexpr int kDensityPoints = 128;

    QCPViolin();
    template <QCPNumberRange K, QCPColumns S>
    QCPViolin(K&& keys, S&& samplesPerKey) : QCPViolin()
    {
        setData(std::forward<K>(keys), std::forward<S>(samplesPerKey));
    }
    ~QCPViolin() override;

    [[nodiscard]] QCPRowsFeed<QCPViolin> feed();

    using QCPPlottable1D<QCPViolinData>::setData;
    using QCPPlottable1D<QCPViolinData>::addData;
    void setData(std::vector<double> keys, std::vector<std::vector<double>> samplesPerKey);
    template <QCPNumberRange K = qcp::Doubles, QCPColumns S>
    void setData(K&& keys, S&& samplesPerKey)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::detail::toColumnsOfDoubles(std::forward<S>(samplesPerKey)));
    }
    void addData(std::vector<double> keys, std::vector<std::vector<double>> samplesPerKey);
    template <QCPNumberRange K = qcp::Doubles, QCPColumns S>
    void addData(K&& keys, S&& samplesPerKey)
    {
        addData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::detail::toColumnsOfDoubles(std::forward<S>(samplesPerKey)));
    }

    [[nodiscard]] double width() const { return mWidth; }
    [[nodiscard]] bool median() const { return mMedian; }
    [[nodiscard]] bool quartiles() const { return mQuartiles; }
    [[nodiscard]] bool mean() const { return mMean; }
    [[nodiscard]] bool extrema() const { return mExtrema; }
    [[nodiscard]] std::optional<double> bandwidth() const { return mBandwidth; }
    //! The normalized density values at a row's 128 grid points, from its smallest to its largest
    //! finite sample.
    [[nodiscard]] std::vector<double> densityAt(qsizetype index) const;

    void setWidth(double width);
    void setMedian(bool enabled);
    void setQuartiles(bool enabled);
    //! Marks the mean across the body.
    void setMean(bool enabled);
    //! Marks the smallest and the largest sample, and joins them.
    void setExtrema(bool enabled);
    //! A fixed Gaussian bandwidth; none follows Scott's rule.
    void setBandwidth(std::optional<double> bandwidth);
    void setBandwidth(double bandwidth) { setBandwidth(std::optional<double>(bandwidth)); }

    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect,
                                                  bool onlySelectable) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;

signals:
    void widthChanged(double width);
    void medianChanged(bool median);
    void quartilesChanged(bool quartiles);
    void meanChanged(bool mean);
    void extremaChanged(bool extrema);

protected:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void rowsChanged() override;
    void rowsRemoved(double from, double to) override;

private:
    friend class TestViolin;
    struct Density
    {
        double minimum = 0;
        double maximum = 0;
        std::vector<double> offsets;
    };
    //! One violin: its row, and what the row's numbers leave out.
    struct Body
    {
        QCPViolinData row;
        std::vector<double> samples;
        Density density;
    };

    [[nodiscard]] std::optional<std::vector<Body>> bodiesOf(
        const std::vector<double>& keys, const std::vector<std::vector<double>>& samplesPerKey) const;
    [[nodiscard]] Density densityOf(const Body& body) const;
    [[nodiscard]] static double scottBandwidth(const std::vector<double>& samples);
    [[nodiscard]] static Density makeDensity(double minimum, double maximum, double bandwidth,
                                             const std::vector<double>& samples);

    double mWidth = 0.8;
    bool mMedian = true;
    bool mQuartiles = true;
    bool mMean = false;
    bool mExtrema = false;
    std::optional<double> mBandwidth;
    std::vector<Body> mBodies; // one per row, in the order of the rows
    std::vector<Body> mAdded; // of the rows that a data call is about to add
};

using QCPViolinFeed = QCPRowsFeed<QCPViolin>;

template <typename T, typename Self>
class QCPViolinOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPViolinOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPViolinOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setWidth(double width)
    {
        return this->apply([&](T& v) { v.setWidth(width); });
    }
    Ret setMedian(bool enabled)
    {
        return this->apply([&](T& v) { v.setMedian(enabled); });
    }
    Ret setQuartiles(bool enabled)
    {
        return this->apply([&](T& v) { v.setQuartiles(enabled); });
    }
    Ret setMean(bool enabled)
    {
        return this->apply([&](T& v) { v.setMean(enabled); });
    }
    Ret setExtrema(bool enabled)
    {
        return this->apply([&](T& v) { v.setExtrema(enabled); });
    }
    Ret setBandwidth(std::optional<double> bandwidth)
    {
        return this->apply([&](T& v) { v.setBandwidth(bandwidth); });
    }
    template <QCPNumberRange K = qcp::Doubles, QCPColumns S>
    Ret setData(K&& keys, S&& samplesPerKey)
    {
        return this->apply([&](T& v)
                           { v.setData(std::forward<K>(keys), std::forward<S>(samplesPerKey)); });
    }
};
