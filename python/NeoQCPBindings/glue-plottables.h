// Binding-side QCPGraphPlottable1D: shiboken 6.12 refuses add-functions under a
// <typedef-type>, and it cannot resolve the template base QCPPlottable1D<QCPGraphData>
// (its Python base would be only Shiboken.Object, so plot.add would refuse it).
// This subclass spells out the template's QCPPlottable1D<QCPGraphData> data interface
// directly over QCPPlottable and QCPPlottableInterface1D so the Python class has those bases.
// The implementation lives in glue-plottables-impl.h so this header stays free of
// the glue headers that use SbkType specializations before the module header declares them.
#ifndef NEOQCP_BINDINGS_GLUE_PLOTTABLES_H
#define NEOQCP_BINDINGS_GLUE_PLOTTABLES_H

#include <qcustomplot.h>

class QCPGraphPlottable1D : public QCPPlottable, public QCPPlottableInterface1D
{
public:
    QCPGraphPlottable1D()
        : QCPPlottable(QCP::capRectangular | QCP::capStraightKey),
          mDataContainer(new QCPDataContainer<QCPGraphData>)
    {
    }

    void draw(QCPDrawContext& context) const override = 0;

    void drawLegendIcon(QCPDrawContext& icon) const override { draw(icon); }

    [[nodiscard]] int dataCount() const override { return mDataContainer->size(); }

    [[nodiscard]] const QCPGraphData& at(int index) const
    {
        static const QCPGraphData none {};
        if (mDataContainer->isEmpty())
            return none;
        return *(mDataContainer->constBegin() + qBound(0, index, mDataContainer->size() - 1));
    }

    [[nodiscard]] double dataMainKey(int index) const override
    {
        if (const auto* data = dataAt(index))
            return data->mainKey();
        return 0;
    }

    [[nodiscard]] double dataSortKey(int index) const override
    {
        if (const auto* data = dataAt(index))
            return data->sortKey();
        return 0;
    }

    [[nodiscard]] double dataMainValue(int index) const override
    {
        if (const auto* data = dataAt(index))
            return data->mainValue();
        return 0;
    }

    [[nodiscard]] QCPRange dataValueRange(int index) const override
    {
        if (const auto* data = dataAt(index))
            return data->valueRange();
        return QCPRange(0, 0);
    }

    [[nodiscard]] QPointF dataPixelPosition(int index) const override
    {
        if (const auto* data = dataAt(index))
            return coordsToPixels(data->mainKey(), data->mainValue());
        return QPointF();
    }

    [[nodiscard]] bool sortKeyIsMainKey() const override
    {
        return QCPGraphData::sortKeyIsMainKey();
    }

    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect,
                                                  bool onlySelectable) const override
    {
        QCPDataSelection result;
        if ((onlySelectable && mSelectable == QCP::stNone) || mDataContainer->isEmpty())
            return result;
        if (!mSystem)
            return result;
        if (!keyAxisRaw() || !valueAxisRaw()) {
            const auto begin = mDataContainer->constBegin();
            const int count = int(mDataContainer->constEnd() - begin);
            const auto size = static_cast<std::size_t>(count);
            std::vector<QPointF> data(size);
            std::vector<QPointF> pixels(size);
            for (std::size_t i = 0; i < size; ++i)
                data[i] = QPointF(begin[int(i)].mainKey(), begin[int(i)].mainValue());
            mSystem->transform().map(std::span<const QPointF>(data), std::span<QPointF>(pixels));
            int segmentBegin = -1;
            for (int i = 0; i < count; ++i) {
                const bool inside = rect.contains(pixels[std::size_t(i)]);
                if (segmentBegin == -1 && inside)
                    segmentBegin = i;
                else if (segmentBegin != -1 && !inside) {
                    result.addDataRange(QCPDataRange(segmentBegin, i), false);
                    segmentBegin = -1;
                }
            }
            if (segmentBegin != -1)
                result.addDataRange(QCPDataRange(segmentBegin, count), false);
            result.simplify();
            return result;
        }
        double key1, value1, key2, value2;
        pixelsToCoords(rect.topLeft(), key1, value1);
        pixelsToCoords(rect.bottomRight(), key2, value2);
        const QCPRange keyRange(key1, key2);
        const QCPRange valueRange(value1, value2);
        auto begin = mDataContainer->constBegin();
        auto end = mDataContainer->constEnd();
        if (QCPGraphData::sortKeyIsMainKey()) {
            begin = mDataContainer->findBegin(keyRange.lower, false);
            end = mDataContainer->findEnd(keyRange.upper, false);
        }
        if (begin == end)
            return result;
        int currentSegmentBegin = -1;
        for (auto it = begin; it != end; ++it) {
            const bool inRect = valueRange.contains(it->mainValue())
                                && keyRange.contains(it->mainKey());
            const int idx = int(it - mDataContainer->constBegin());
            if (currentSegmentBegin == -1 && inRect)
                currentSegmentBegin = idx;
            else if (currentSegmentBegin != -1 && !inRect) {
                result.addDataRange(QCPDataRange(currentSegmentBegin, idx), false);
                currentSegmentBegin = -1;
            }
        }
        if (currentSegmentBegin != -1)
            result.addDataRange(
                QCPDataRange(currentSegmentBegin, int(end - mDataContainer->constBegin())), false);
        result.simplify();
        return result;
    }

    [[nodiscard]] int findBegin(double sortKey, bool expandedRange = true) const override
    {
        return int(mDataContainer->findBegin(sortKey, expandedRange) - mDataContainer->constBegin());
    }

    [[nodiscard]] int findEnd(double sortKey, bool expandedRange = true) const override
    {
        return int(mDataContainer->findEnd(sortKey, expandedRange) - mDataContainer->constBegin());
    }

    [[nodiscard]] const void* dataSourceIdentity() const override { return mDataContainer.get(); }

    [[nodiscard]] quint64 dependencyRevision() const override { return mDataContainer->revision(); }

    bool setDataFromPython(PyObject* keysObject, PyObject* valuesObject);

protected:
    [[nodiscard]] QCPPlottableInterface1D* doInterface1D() override { return this; }

    QSharedPointer<QCPDataContainer<QCPGraphData>> mDataContainer;

private:
    [[nodiscard]] const QCPGraphData* dataAt(int index) const
    {
        if (index >= 0 && index < mDataContainer->size())
            return &*(mDataContainer->constBegin() + index);
        return nullptr;
    }
};

#endif
