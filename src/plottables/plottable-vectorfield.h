#pragma once

#include <array>
#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../data-adapters.h"
#include "../global.h"
#include "plottable-colormapped.h"
#include "plottable1d.h"

#include <memory>
#include <optional>
#include <vector>

class QCPVectorField;

class QCP_LIB_DECL QCPVectorFieldData
{
public:
    QCPVectorFieldData();
    QCPVectorFieldData(double key, double value, double u, double v);

    [[nodiscard]] inline double sortKey() const { return key; }
    [[nodiscard]] inline static QCPVectorFieldData fromSortKey(double sortKey)
    {
        return QCPVectorFieldData(sortKey, 0, 0, 0);
    }
    [[nodiscard]] inline static bool sortKeyIsMainKey() { return true; }
    [[nodiscard]] inline double mainKey() const { return key; }
    [[nodiscard]] inline double mainValue() const { return value; }
    [[nodiscard]] inline QCPRange valueRange() const { return QCPRange(value, value); }

    double key, value, u, v;
};

Q_DECLARE_TYPEINFO(QCPVectorFieldData, Q_PRIMITIVE_TYPE);

/*!
  A vector field: one arrow per row at (key, value), the vector (u, v). Both components use one
  pixel scale, so the screen angle of an arrow is the angle of (u, v). With unitsPerPixel set an
  arrow is that many vector units per pixel; otherwise the longest arrow is as long as the mean
  on-screen distance between the points, sqrt(area of their box in pixels / number of points),
  each side using its own axis scale. A zero vector draws a dot; NaN in u or v draws nothing. With
  colorByLength the arrows take their colour from their length through the rect's colour scale.
*/
class QCP_LIB_DECL QCPVectorField : public QCPPlottable1D<QCPVectorFieldData, QCPColorMapped>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPVectorField)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool colorByLength READ colorByLength WRITE setColorByLength NOTIFY
                   colorByLengthChanged)
    Q_PROPERTY(QCPVectorField::Shape shape READ shape WRITE setShape NOTIFY shapeChanged)
    Q_PROPERTY(QCP::PixelLength barbLength READ barbLength WRITE setBarbLength NOTIFY barbLengthChanged)
    Q_PROPERTY(QCPVectorField::Pivot pivot READ pivot WRITE setPivot NOTIFY pivotChanged)
    Q_PROPERTY(std::optional<double> unitsPerPixel READ unitsPerPixel WRITE setUnitsPerPixel NOTIFY
                   unitsPerPixelChanged)
    Q_PROPERTY(double keyArrowLength READ keyArrowLength WRITE setKeyArrowLength NOTIFY
                   keyArrowChanged)
    Q_PROPERTY(QString keyArrowText READ keyArrowText WRITE setKeyArrowText NOTIFY keyArrowChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPVectorFieldOps<T>;

    enum class Pivot
    {
        Tail,
        Middle,
        Tip
    };
    Q_ENUM(Pivot)

    //! What stands at each point.
    enum class Shape
    {
        Arrow, ///< An arrow as long as its vector.
        Barb ///< A wind barb: a staff of one length from where the wind comes, with a flag for each 50 of the
             ///< vector's length, a full line for each 10 and a half one for 5. Up to 2.5 it is a circle.
    };
    Q_ENUM(Shape)

    QCPVectorField();
    template <QCPNumberRange K, QCPNumbersOnly V, QCPNumbersOnly U, QCPNumbersOnly W>
    QCPVectorField(K&& keys, V&& values, U&& u, W&& v,
                   bool alreadySorted = false)
            : QCPVectorField()
    {
        setData(std::forward<K>(keys), std::forward<V>(values), std::forward<U>(u),
                std::forward<W>(v), alreadySorted);
    }
    ~QCPVectorField() override;

    [[nodiscard]] QCPRowsFeed<QCPVectorField> feed();

    using QCPPlottable1D<QCPVectorFieldData, QCPColorMapped>::setData;
    using QCPPlottable1D<QCPVectorFieldData, QCPColorMapped>::addData;
    void setData(std::vector<double> keys, std::vector<double> values, std::vector<double> u,
                 std::vector<double> v, bool alreadySorted = false);

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly U = qcp::Doubles, QCPNumbersOnly W = qcp::Doubles>
    void setData(K&& keys, V&& values, U&& u, W&& v, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)),
                qcp::toDoubles(std::forward<U>(u)),
                qcp::toDoubles(std::forward<W>(v)), alreadySorted);
    }

    void addData(std::vector<double> keys, std::vector<double> values, std::vector<double> u,
                 std::vector<double> v, bool alreadySorted = false);

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly U = qcp::Doubles, QCPNumbersOnly W = qcp::Doubles>
    void addData(K&& keys, V&& values, U&& u, W&& v, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)),
                qcp::toDoubles(std::forward<U>(u)),
                qcp::toDoubles(std::forward<W>(v)), alreadySorted);
    }
    void addData(double key, double value, double u, double v);

    [[nodiscard]] std::optional<double> unitsPerPixel() const { return mUnitsPerPixel; }
    void setUnitsPerPixel(std::optional<double> unitsPerPixel);
    void setUnitsPerPixel(double unitsPerPixel)
    {
        setUnitsPerPixel(std::optional<double>(unitsPerPixel));
    }
    [[nodiscard]] Shape shape() const { return mShape; }
    void setShape(Shape shape);
    //! The length of the staff of a barb. Its flags and lines follow it.
    [[nodiscard]] QCP::PixelLength barbLength() const { return mBarbLength; }
    void setBarbLength(QCP::PixelLength length);
    [[nodiscard]] Pivot pivot() const { return mPivot; }
    void setPivot(Pivot pivot);
    [[nodiscard]] bool colorByLength() const { return mColorByLength; }
    void setColorByLength(bool enabled);
    //! The arrow that stands in the legend: its vector length in the field's units and its label.
    void setKeyArrow(double length, const QString& text);
    void setKeyArrowLength(double length) { setKeyArrow(length, mKeyArrowText); }
    void setKeyArrowText(const QString& text) { setKeyArrow(mKeyArrowLength, text); }
    [[nodiscard]] double keyArrowLength() const { return mKeyArrowLength; }
    [[nodiscard]] QString keyArrowText() const { return mKeyArrowText; }
    [[nodiscard]] QString legendText() const override
    {
        return mKeyArrowText.isEmpty() ? name() : mKeyArrowText;
    }

    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    [[nodiscard]] bool joinsOnArrival() const override { return mColorByLength; }
    [[nodiscard]] quint64 dependencyRevision() const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;

signals:
    void colorByLengthChanged(bool enabled);
    void shapeChanged(QCPVectorField::Shape shape);
    void barbLengthChanged(QCP::PixelLength length);
    void pivotChanged(QCPVectorField::Pivot pivot);
    void unitsPerPixelChanged(std::optional<double> unitsPerPixel);
    void keyArrowChanged();

protected:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void rowsChanged() override;
    void systemDidChange() override;
    void didLeavePlot() override;

private:
    friend class TestVectorField;

    //! The box and the longest vector of the rows the axes can place: a log axis shows one sign.
    struct PlacedRows
    {
        QCP::SignDomain keySigns = QCP::sdBoth, valueSigns = QCP::sdBoth;
        double keyMin = 0, keyMax = 0, valueMin = 0, valueMax = 0;
        double maxMagnitude = 0;
        qsizetype count = 0;
    };

    [[nodiscard]] const PlacedRows& placedRows() const;
    [[nodiscard]] double arrowScale() const;
    void followKeyArrowScale();
    void dropAxisLinks();
    void paintLegendIcon(QCPPainter* painter, const QRectF& rect) const;
    void paintLegendBarb(QCPPainter* painter, const QRectF& rect) const;
    //! \a wind: the vector in the directions of the screen, in the units of the field.
    void drawBarb(QCPDrawContext& context, QCP::Data at, QPointF wind, const QPen& pen, const QBrush& brush) const;

    mutable std::optional<PlacedRows> mPlaced;
    std::optional<double> mUnitsPerPixel;
    Pivot mPivot = Pivot::Tail;
    Shape mShape = Shape::Arrow;
    QCP::PixelLength mBarbLength { 30 };
    bool mColorByLength = false;
    double mKeyArrowLength = 0.0;
    QString mKeyArrowText;
    mutable double mKeyArrowScale = 0.0; //!< of the key arrow drawn last
    QList<QMetaObject::Connection> mAxisLinks;
};

/*!
  How the axis rect makes a vector field: the scale, the pivot point of each arrow, whether the
  arrows take their colour from their length through the rect's colour scale, their gradient, the name and axes.
*/
struct QCP_LIB_DECL QCPVectorFieldOptions
{
    std::optional<double> unitsPerPixel = std::nullopt;
    QCPVectorField::Pivot pivot = QCPVectorField::Pivot::Tail;
    bool colorByLength = false;
    std::optional<QCPColorGradient> gradient = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How the axis rect makes wind barbs: the length of the staff, which end of it is at the point (the head,
  away from the flags, as on a weather map), the colours, the name and axes.
*/
struct QCP_LIB_DECL QCPBarbOptions
{
    QCP::PixelLength length { 30 };
    QCPVectorField::Pivot pivot = QCPVectorField::Pivot::Tip;
    std::optional<QPen> pen = std::nullopt;
    bool colorByLength = false;
    std::optional<QCPColorGradient> gradient = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

namespace qcp::detail
{
//! A wind barb for \a speed, in staff lengths: x along the staff from its head at 0 to its end at 1, y beside it.
struct Barb
{
    std::vector<std::array<QPointF, 2>> lines;
    std::vector<std::array<QPointF, 3>> flags;
};
[[nodiscard]] QCP_LIB_DECL Barb barbOf(double speed);
}

using QCPVectorFieldFeed = QCPRowsFeed<QCPVectorField>;

template <typename T, typename Self>
class QCPVectorFieldOps
        : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPVectorFieldOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPVectorFieldOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setUnitsPerPixel(std::optional<double> unitsPerPixel)
    {
        return this->apply([&](T& f) { f.setUnitsPerPixel(unitsPerPixel); });
    }
    Ret setShape(QCPVectorField::Shape shape)
    {
        return this->apply([&](T& f) { f.setShape(shape); });
    }
    Ret setBarbLength(QCP::PixelLength length)
    {
        return this->apply([&](T& f) { f.setBarbLength(length); });
    }
    Ret setPivot(QCPVectorField::Pivot pivot)
    {
        return this->apply([&](T& f) { f.setPivot(pivot); });
    }
    Ret setColorByLength(bool enabled)
    {
        return this->apply([&](T& f) { f.setColorByLength(enabled); });
    }
    Ret setKeyArrow(double length, const QString& text)
    {
        return this->apply([&](T& f) { f.setKeyArrow(length, text); });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly U = qcp::Doubles, QCPNumbersOnly W = qcp::Doubles>
    Ret setData(K&& keys, V&& values, U&& u, W&& v, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& f)
            {
                f.setData(std::forward<K>(keys), std::forward<V>(values), std::forward<U>(u),
                          std::forward<W>(v), alreadySorted);
            });
    }
    Ret setKeyArrowLength(double length)
    {
        return this->apply([&](T& o) { o.setKeyArrowLength(length); });
    }
    Ret setKeyArrowText(const QString& text)
    {
        return this->apply([&](T& o) { o.setKeyArrowText(text); });
    }
};
