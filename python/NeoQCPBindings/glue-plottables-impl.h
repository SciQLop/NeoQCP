// Out-of-line implementation of the binding-side QCPGraphPlottable1D helpers: injected into the
// generated wrapper after the data glue, so glue-plottables.h needs no glue include itself.
#ifndef NEOQCP_BINDINGS_GLUE_PLOTTABLES_IMPL_H
#define NEOQCP_BINDINGS_GLUE_PLOTTABLES_IMPL_H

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
    QVector<QCPGraphData> data;
    data.reserve(static_cast<qsizetype>(keys.size()));
    for (std::size_t i = 0; i < keys.size(); ++i)
        data.append(QCPGraphData(keys[i], values[i]));
    mDataContainer->set(data, false);
    return true;
}

#endif
