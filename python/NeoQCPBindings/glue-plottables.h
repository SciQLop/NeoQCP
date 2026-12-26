// Binding-side QCPGraphPlottable1D: the Python name of QCPPlottable1D<QCPGraphData>. For the parser that
// template is its own base (plottable1d.h), so Shiboken builds the wrapper overrides of QCPPlottable and
// QCustomPlot::add accepts the Python subclass.
// The implementation lives in glue-plottables-impl.h so this header stays free of the glue
// headers that use SbkType specializations before the module header declares them.
#ifndef NEOQCP_BINDINGS_GLUE_PLOTTABLES_H
#define NEOQCP_BINDINGS_GLUE_PLOTTABLES_H

#include <qcustomplot.h>
#include <cstdint>

class QCPGraphPlottable1D : public QCPPlottable1D<QCPGraphData>
{
public:
    QCPGraphPlottable1D() : QCPPlottable1D<QCPGraphData>() {}

    bool setDataFromPython(PyObject* keysObject, PyObject* valuesObject);
};

// Shiboken is shown one base per row plottable, so it casts between them without moving the pointer. A
// non-standard-layout class has no compile-time offset test, so measure the adjustment once at module init
// (installPartConverters). The probe address is never dereferenced; no QObject is constructed.
template <typename Plottable>
bool plottableBaseIsAtZeroOffset()
{
    const std::uintptr_t probeAddress = 0x1000;
    const auto* derived = reinterpret_cast<const Plottable*>(probeAddress);
    return reinterpret_cast<std::uintptr_t>(static_cast<const QCPPlottable*>(derived)) == probeAddress;
}

template <typename... Plottables>
bool plottableBasesAreAtZeroOffset()
{
    return (plottableBaseIsAtZeroOffset<Plottables>() && ...);
}

inline bool rowPlottablesAreTheirBase()
{
    return plottableBasesAreAtZeroOffset<QCPGraphPlottable1D, QCPBars, QCPCurve, QCPFinancial, QCPStatisticalBox,
                                         QCPPolarGraph, QCPPolarBars, QCPBubbles, QCPEvents, QCPViolin,
                                         QCPVectorField>();
}

#endif
