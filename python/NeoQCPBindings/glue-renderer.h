// Native glue for Python label renderers: the QPainter a draw override receives and the default
// renderer.
#ifndef NEOQCP_BINDINGS_GLUE_RENDERER_H
#define NEOQCP_BINDINGS_GLUE_RENDERER_H

#include <qcustomplot.h>
#include <shiboken.h>
#include <memory>
#include "glue.h"
#include "glue-axes.h"
#include "glue-draw.h"

// The default renderer that came from Python, if any: stopPythonWork gives the built-in one back before the
// interpreter finalises.
inline std::weak_ptr<QCPLabelRenderer>& defaultRendererFromPython()
{
    static std::weak_ptr<QCPLabelRenderer> installed;
    return installed;
}

inline bool setDefaultLabelRenderer(PyObject* object)
{
    std::shared_ptr<QCPLabelRenderer> renderer;
    if (!labelRendererOf(object, renderer))
        return false;
    defaultRendererFromPython() = renderer;
    QCPLabelRenderer::setDefaultRenderer(renderer);
    return true;
}

inline bool setAxisLabelRenderer(QCPAxis* axis, PyObject* object)
{
    std::shared_ptr<QCPLabelRenderer> renderer;
    if (!labelRendererOf(object, renderer))
        return false;
    axis->setLabelRenderer(renderer);
    return true;
}

inline void resetDefaultLabelRendererIfPythonHeld()
{
    const auto fromPython = defaultRendererFromPython().lock();
    if (fromPython && fromPython == QCPLabelRenderer::defaultRenderer())
        QCPLabelRenderer::setDefaultRenderer(nullptr);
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
