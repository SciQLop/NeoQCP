// Binding-side QCPGraphPlottable1D: the Python name of QCPPlottable1D<QCPGraphData>.
// Shiboken cannot resolve the template base QCPPlottable1D<QCPGraphData> (its Python base would be
// Shiboken.Object), and it skips default-superclass for template bases. Compiled code derives the
// template; the parser-only branch presents the concrete QCPPlottable base so Shiboken builds the
// wrapper overrides and QCustomPlot::add accepts the Python subclass.
// The implementation lives in glue-plottables-impl.h so this header stays free of the glue
// headers that use SbkType specializations before the module header declares them.
#ifndef NEOQCP_BINDINGS_GLUE_PLOTTABLES_H
#define NEOQCP_BINDINGS_GLUE_PLOTTABLES_H

#include <qcustomplot.h>
#include <type_traits>

#ifdef QCP_SHIBOKEN_GENERATOR
class QCPGraphPlottable1D : public QCPPlottable
{
public:
    QCPGraphPlottable1D();

    bool setDataFromPython(PyObject* keysObject, PyObject* valuesObject);
};
#else
class QCPGraphPlottable1D : public QCPPlottable1D<QCPGraphData>
{
public:
    QCPGraphPlottable1D() : QCPPlottable1D<QCPGraphData>() {}

    bool setDataFromPython(PyObject* keysObject, PyObject* valuesObject);
};
#endif

// plottable1d.h declares QCPPlottable1D as `public Base, public QCPPlottableInterface1D` with
// `Base = QCPPlottable` first, so QCPPlottable is the zero-offset base of this subclass.
static_assert(std::is_base_of_v<QCPPlottable, QCPGraphPlottable1D>);

#endif
