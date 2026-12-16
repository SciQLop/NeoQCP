// Out-of-line implementation of QCPGraphPlottable1D's Python data constructor: injected into the
// generated wrapper after the data glue, so glue-plottables.h needs no glue include itself.
#ifndef NEOQCP_BINDINGS_GLUE_PLOTTABLES_IMPL_H
#define NEOQCP_BINDINGS_GLUE_PLOTTABLES_IMPL_H

// A concrete template instantiation only carries out the template's (keys, values) constructor:
// sorting, finiteness and the container belong to QCPPlottable1D.
class QCPGraphDataHolder : public QCPPlottable1D<QCPGraphData>
{
public:
    QCPGraphDataHolder(std::span<const double> keys, std::span<const double> values)
        : QCPPlottable1D<QCPGraphData>(keys, values)
    {
    }

    void draw(QCPDrawContext&) const override {}

    [[nodiscard]] QSharedPointer<QCPDataContainer<QCPGraphData>> container() const
    {
        return mDataContainer;
    }
};

// Reads one 1-D numeric key column and one 1-D numeric value column (one value per key) and fills
// through the template's (keys, values) constructor. Unlike rect.line(x, y), a 2-D values array is
// refused: a QCPGraphData holds one value per key.
inline bool QCPGraphPlottable1D::setDataFromPython(PyObject* keysObject, PyObject* valuesObject)
{
    const auto keysColumn = neoqcpColumn(keysObject, "keys");
    if (!keysColumn)
        return false;
    const auto valuesColumn = neoqcpColumn(valuesObject, "values");
    if (!valuesColumn)
        return false;
    if (sizeOf(*keysColumn) != sizeOf(*valuesColumn)) {
        PyErr_SetString(PyExc_ValueError, "keys and values must have equal length");
        return false;
    }
    const auto keys = asDoubles(keysColumn->numbers);
    const auto values = asDoubles(valuesColumn->numbers);
    const QCPGraphDataHolder holder(std::span<const double>(keys.data(), keys.size()),
                                    std::span<const double>(values.data(), values.size()));
    mDataContainer = holder.container();
    return true;
}

#endif
