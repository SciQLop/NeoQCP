// Out-of-line implementation of QCPGraphPlottable1D's Python data constructor: injected into the
// generated wrapper after the data glue, so glue-plottables.h needs no glue include itself.
#ifndef NEOQCP_BINDINGS_GLUE_PLOTTABLES_IMPL_H
#define NEOQCP_BINDINGS_GLUE_PLOTTABLES_IMPL_H

// Reads one 1-D numeric key column and one 1-D numeric value column (one value per key) and gives
// them to the template, which sorts them. Unlike rect.line(x, y), a 2-D values array is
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
    setColumns(asDoubles(keysColumn->numbers), { asDoubles(valuesColumn->numbers) }, false);
    return true;
}

#endif
