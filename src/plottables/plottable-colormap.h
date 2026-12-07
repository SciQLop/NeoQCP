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

#ifndef QCP_PLOTTABLE_COLORMAP_H
#define QCP_PLOTTABLE_COLORMAP_H

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../colorgradient.h"
#include "../drawable.h"
#include "../global.h"
#include "../plottables/plottable.h"
#include "plottable-colormapped.h"

class QCPPainter;
class QCPColorMapDataOps;
class QCPAxis;
class QCPColorMap;
class QCPColorScale;

class QCP_LIB_DECL QCPColorMapData
{
public:
    QCPColorMapData(int keySize, int valueSize, const QCPRange& keyRange,
                    const QCPRange& valueRange);
    ~QCPColorMapData();
    QCPColorMapData(const QCPColorMapData& other);
    QCPColorMapData& operator=(const QCPColorMapData& other);

    // getters:
    [[nodiscard]] int keySize() const { return mKeySize; }

    [[nodiscard]] int valueSize() const { return mValueSize; }

    [[nodiscard]] QCPRange keyRange() const { return mKeyRange; }

    [[nodiscard]] QCPRange valueRange() const { return mValueRange; }

    [[nodiscard]] QCPRange dataBounds() const { return mDataBounds; }

    //! The cells, read row by row. Valid until the next setSize(), setData() or setRange(): those
    //! reallocate, so this pointer dangles after them.
    [[nodiscard]] const double* rawData() const { return mData; }

    [[nodiscard]] double* rawData() { return mData; }

    [[nodiscard]] double data(double key, double value);
    [[nodiscard]] double cell(int keyIndex, int valueIndex) const;
    [[nodiscard]] unsigned char alpha(int keyIndex, int valueIndex);

    // setters:
    void setSize(int keySize, int valueSize);
    void setKeySize(int keySize);
    void setValueSize(int valueSize);
    void setRange(const QCPRange& keyRange, const QCPRange& valueRange);
    void setKeyRange(const QCPRange& keyRange);
    void setValueRange(const QCPRange& valueRange);
    void setData(double key, double value, double z);
    void setCell(int keyIndex, int valueIndex, double z);
    void setAlpha(int keyIndex, int valueIndex, unsigned char alpha);

    // non-property methods:
    void recalculateDataBounds();
    void clear();
    void clearAlpha();
    void fill(double z);
    void fillAlpha(unsigned char alpha);

    [[nodiscard]] bool isEmpty() const { return mIsEmpty; }

    void coordToCell(double key, double value, int* keyIndex, int* valueIndex) const;
    void cellToCoord(int keyIndex, int valueIndex, double* key, double* value) const;

protected:
    // property members:
    int mKeySize, mValueSize;
    QCPRange mKeyRange, mValueRange;
    bool mIsEmpty;

    // non-property members:
    double* mData;
    unsigned char* mAlpha;
    QCPRange mDataBounds;
    bool mDataModified;

    void dataChanged();
    bool createAlpha(bool initializeOpaque = true);

    QPointer<QCPColorMap> mOwner; // the map that draws this data, null when none does

    friend class QCPColorMap;
};

class QCP_LIB_DECL QCPColorMap : public QCPColorMapped
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPColorMap)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool interpolate READ interpolate WRITE setInterpolate NOTIFY interpolateChanged)
    Q_PROPERTY(
        bool tightBoundary READ tightBoundary WRITE setTightBoundary NOTIFY tightBoundaryChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPColorMapOps<T>;

    QCPColorMap();
    //! The map data, in the forms setData() takes it.
    explicit QCPColorMap(std::unique_ptr<QCPColorMapData> data);
    explicit QCPColorMap(const QCPColorMapData& data);
    virtual ~QCPColorMap() override;

    // getters:
    [[nodiscard]] QCPColorMapDataOps data() const;

    [[nodiscard]] bool interpolate() const { return mInterpolate; }

    [[nodiscard]] bool tightBoundary() const { return mTightBoundary; }

    // setters:
    //! Takes \a data over: the map draws it and deletes it with itself.
    void setData(std::unique_ptr<QCPColorMapData> data);
    //! Keeps a copy of \a data: the caller keeps its object.
    void setData(const QCPColorMapData& data);
    void setInterpolate(bool enabled);
    void setTightBoundary(bool enabled);

    // non-property methods:
    void rescaleDataRange(bool recalculateDataBounds = false) override;
    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    Q_SLOT void updateLegendIcon(Qt::TransformationMode transformMode = Qt::SmoothTransformation,
                                 const QSize& thumbSize = QSize(32, 18));

    // reimplemented virtual methods:
    [[nodiscard]] virtual QCPRange getKeyRange(bool& foundRange,
                                 QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] virtual QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                   const QCPRange& inKeyRange = QCPRange()) const override;
    //! An image's four edges are sticky: a fit of the map alone leaves no blank band around it.
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override
    {
        return stickyDataRange(side);
    }

signals:
    void interpolateChanged(bool interpolate);
    void tightBoundaryChanged(bool tightBoundary);

protected:
    //! No colour of its own to take from the cycle: the map draws its own palette.
    [[nodiscard]] int cycleSlots() const override { return 0; }

    // property members:
    QCPColorMapData* mMapData;
    bool mInterpolate;
    bool mTightBoundary;
    QPointer<QCPColorScale> mColorScale;

    // non-property members:
    QImage mMapImage, mUndersampledMapImage;
    QPixmap mLegendIcon;
    bool mMapImageInvalidated;
    int mImageBuildCount = 0; //!< test hook: how many times updateMapImage() rebuilt the image

    // introduced virtual methods:
    virtual void updateMapImage();
    void colorMappingChanged() override;

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    friend class QCustomPlot;
    friend class QCPLegend;
    friend class QCPColorMapData;
    friend class TestColorMap;
};

// The fluent handle of a colour map; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPColorMapOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPColorMapOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPColorMapOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    // The map takes the data over (it frees it with itself).
    Ret setData(std::unique_ptr<QCPColorMapData> data)
    {
        return this->apply([&](T& p) { p.setData(std::move(data)); });
    }

    // The map keeps its own copy.
    Ret setData(const QCPColorMapData& data)
    {
        return this->apply([&](T& p) { p.setData(data); });
    }

    Ret setInterpolate(bool enabled)
    {
        return this->apply([&](T& p) { p.setInterpolate(enabled); });
    }

    Ret setTightBoundary(bool enabled)
    {
        return this->apply([&](T& p) { p.setTightBoundary(enabled); });
    }

    Ret setGradient(const QCPColorGradient& gradient)
    {
        return this->apply([&](T& p) { p.setGradient(gradient); });
    }

    Ret setDataRange(const QCPRange& range)
    {
        return this->apply([&](T& p) { p.setDataRange(range); });
    }

    Ret setDataScale(const QCPScale& scale)
    {
        return this->apply([&](T& p) { p.setDataScale(scale); });
    }

    // The scale the map follows; an empty or dead handle detaches it.
    Ret setColorScale(const QCPHandle<QCPColorScale>& scale)
    {
        return this->apply([&](T& p) { p.setColorScale(scale); });
    }
};

//! The cells a colour map draws, as a part handle of the map that holds them.
class QCPColorMapDataOps : public QCPPartHandle<QCPColorMap, QCPColorMapData>
{
public:
    using Base = QCPPartHandle<QCPColorMap, QCPColorMapData>;
    using Base::Base;

    [[nodiscard]] int keySize() const
    {
        return this->read(0, [](const QCPColorMapData& data) { return data.keySize(); });
    }

    [[nodiscard]] int valueSize() const
    {
        return this->read(0, [](const QCPColorMapData& data) { return data.valueSize(); });
    }

    [[nodiscard]] QCPRange keyRange() const
    {
        return this->read(QCPRange(), [](const QCPColorMapData& data) { return data.keyRange(); });
    }

    [[nodiscard]] QCPRange valueRange() const
    {
        return this->read(QCPRange(), [](const QCPColorMapData& data) { return data.valueRange(); });
    }

    [[nodiscard]] QCPRange dataBounds() const
    {
        return this->read(QCPRange(), [](const QCPColorMapData& data) { return data.dataBounds(); });
    }

    [[nodiscard]] const double* rawData() const
    {
        return this->read(static_cast<const double*>(nullptr),
                          [](const QCPColorMapData& data) { return data.rawData(); });
    }

    [[nodiscard]] double data(double key, double value) const
    {
        return this->read(0.0, [&](QCPColorMapData& data) { return data.data(key, value); });
    }

    [[nodiscard]] double cell(int keyIndex, int valueIndex) const
    {
        return this->read(0.0, [&](const QCPColorMapData& data) { return data.cell(keyIndex, valueIndex); });
    }

    [[nodiscard]] unsigned char alpha(int keyIndex, int valueIndex) const
    {
        return this->read(static_cast<unsigned char>(0),
                          [&](QCPColorMapData& data) { return data.alpha(keyIndex, valueIndex); });
    }

    [[nodiscard]] bool isEmpty() const
    {
        return this->read(true, [](const QCPColorMapData& data) { return data.isEmpty(); });
    }

    QCPColorMapDataOps& setSize(int keySize, int valueSize)
    {
        this->change([&](QCPColorMapData& data) { data.setSize(keySize, valueSize); });
        return *this;
    }

    QCPColorMapDataOps& setKeySize(int keySize)
    {
        this->change([&](QCPColorMapData& data) { data.setKeySize(keySize); });
        return *this;
    }

    QCPColorMapDataOps& setValueSize(int valueSize)
    {
        this->change([&](QCPColorMapData& data) { data.setValueSize(valueSize); });
        return *this;
    }

    QCPColorMapDataOps& setRange(const QCPRange& keyRange, const QCPRange& valueRange)
    {
        this->change([&](QCPColorMapData& data) { data.setRange(keyRange, valueRange); });
        return *this;
    }

    QCPColorMapDataOps& setKeyRange(const QCPRange& keyRange)
    {
        this->change([&](QCPColorMapData& data) { data.setKeyRange(keyRange); });
        return *this;
    }

    QCPColorMapDataOps& setValueRange(const QCPRange& valueRange)
    {
        this->change([&](QCPColorMapData& data) { data.setValueRange(valueRange); });
        return *this;
    }

    QCPColorMapDataOps& setData(double key, double value, double z)
    {
        this->change([&](QCPColorMapData& data) { data.setData(key, value, z); });
        return *this;
    }

    QCPColorMapDataOps& setCell(int keyIndex, int valueIndex, double z)
    {
        this->change([&](QCPColorMapData& data) { data.setCell(keyIndex, valueIndex, z); });
        return *this;
    }

    QCPColorMapDataOps& setAlpha(int keyIndex, int valueIndex, unsigned char alpha)
    {
        this->change([&](QCPColorMapData& data) { data.setAlpha(keyIndex, valueIndex, alpha); });
        return *this;
    }

    QCPColorMapDataOps& recalculateDataBounds()
    {
        this->change([](QCPColorMapData& data) { data.recalculateDataBounds(); });
        return *this;
    }

    QCPColorMapDataOps& clear()
    {
        this->change([](QCPColorMapData& data) { data.clear(); });
        return *this;
    }

    QCPColorMapDataOps& fill(double z)
    {
        this->change([&](QCPColorMapData& data) { data.fill(z); });
        return *this;
    }
};

#endif // QCP_PLOTTABLE_COLORMAP_H
