// Native glue for Python label renderers: the QPainter a draw override receives and the default
// renderer's Python references.
#ifndef NEOQCP_BINDINGS_GLUE_RENDERER_H
#define NEOQCP_BINDINGS_GLUE_RENDERER_H

#include <qcustomplot.h>
#include <algorithm>
#include <shiboken.h>
#include <memory>
#include <vector>
#include "glue.h"
#include "glue-axes.h"
#include "glue-draw.h"

// A Python renderer installed as the process default, or given to an axis, stays alive for the rest
// of the process: an axis keeps its raw pointer after the default is replaced, and a Python axis
// wrapper is transient. The list is leaked deliberately; stopPythonWork resets the C++ default to
// the built-in before finalization when Python set it.
struct HeldLabelRenderer
{
    std::shared_ptr<PyObject> object;
    QCPLabelRenderer* renderer;
};

inline std::vector<HeldLabelRenderer>& rendererHolds()
{
    static auto* holds = new std::vector<HeldLabelRenderer>();
    return *holds;
}

inline void holdLabelRenderer(PyObject* object, QCPLabelRenderer* renderer)
{
    auto& holds = rendererHolds();
    // simplify: a linear scan of the tiny process-lifetime list; use a set if many renderers are ever installed.
    if (std::none_of(holds.begin(), holds.end(),
                     [object](const auto& held) { return held.object.get() == object; }))
        holds.push_back(HeldLabelRenderer { holdPython(object), renderer });
}

inline bool setDefaultLabelRenderer(PyObject* object)
{
    if (!object || object == Py_None) {
        QCPLabelRenderer::setDefaultRenderer(nullptr);
        return true;
    }
    if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPLabelRenderer>(),
                                                                  object)) {
        PyErr_SetString(PyExc_TypeError, "the default renderer must be a label renderer or None");
        return false;
    }
    if (!Shiboken::Object::isValid(object, true))
        return false;
    QCPLabelRenderer* renderer = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<QCPLabelRenderer>(), object, &renderer);
    if (!renderer) {
        PyErr_SetString(PyExc_TypeError, "the default renderer must be a label renderer or None");
        return false;
    }
    holdLabelRenderer(object, renderer);
    QCPLabelRenderer::setDefaultRenderer(renderer);
    return true;
}

inline bool setAxisLabelRenderer(QCPAxis* axis, PyObject* object)
{
    QCPLabelRenderer* renderer = nullptr;
    if (!labelRendererOf(object, renderer))
        return false;
    if (renderer) {
        if (!Shiboken::Object::isValid(object, true))
            return false;
        holdLabelRenderer(object, renderer);
    }
    axis->setLabelRenderer(renderer);
    return true;
}

inline void resetDefaultLabelRendererIfPythonHeld()
{
    const QCPLabelRenderer* current = &QCPLabelRenderer::defaultRenderer();
    const auto& holds = rendererHolds();
    if (std::any_of(holds.begin(), holds.end(),
                    [current](const HeldLabelRenderer& held) { return held.renderer == current; }))
        QCPLabelRenderer::setDefaultRenderer(nullptr);
}

inline PyObject* defaultLabelRendererToPython()
{
    return Shiboken::Conversions::referenceToPython(Shiboken::SbkType<QCPLabelRenderer>(),
                                                     &QCPLabelRenderer::defaultRenderer());
}

// The painter argument of a Python draw() override, or None for a null painter.
inline PyObject* drawPainterArgument(QCPPainter* painter)
{
    if (!painter) {
        Py_INCREF(Py_None);
        return Py_None;
    }
    return drawPainterToPython(*painter);
}

// Invalidates the QPainter wrapper once the renderer override returns, whether it succeeded or
// raised. The wrapper is only valid during the call; a kept Python reference raises afterwards.
struct DrawPainterInvalidator
{
    PyObject* wrapper;

    explicit DrawPainterInvalidator(PyObject* object) : wrapper(object)
    {
        if (wrapper && wrapper != Py_None)
            Py_INCREF(wrapper);
    }

    ~DrawPainterInvalidator()
    {
        if (!wrapper || wrapper == Py_None || pythonIsGone())
            return;
        Shiboken::GilState gil;
        Shiboken::Object::invalidate(wrapper);
        Py_DECREF(wrapper);
    }
};

#endif
