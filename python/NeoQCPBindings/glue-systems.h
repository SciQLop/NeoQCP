// Native glue for Python coordinate systems and the area that creates them.
#ifndef NEOQCP_BINDINGS_GLUE_SYSTEMS_H
#define NEOQCP_BINDINGS_GLUE_SYSTEMS_H

#include <qcustomplot.h>
#include <shiboken.h>
#include <memory>
#include <utility>
#include "glue.h"

// The base implementation of QCPAxisRect's protected createSystem, called from the wrapper's
// Python-override fallback. The token paste keeps the protected function name out of injected
// snippets, which shiboken scans to decide whether the generated direct call is still needed.
#define NEOQCP_CREATE_SYSTEM_NAME createSystem
#define neoqcpBaseAxisRectCreateSystem(rect, key, value) \
    ((rect)->QCPAxisRect::NEOQCP_CREATE_SYSTEM_NAME((key), (value)))

// Calls a Python QCPAxisRect::createSystem override. A returned system is handed to C++ (the area owns
// its children); None or a non-system is misuse and falls back to the base class's system.
inline QCPCoordinateSystem* createSystemFromPython(PyObject* callable, QCPAxisBase* key,
                                                   QCPAxisBase* value, const char* owner,
                                                   const char* funcName)
{
    PyObject* keyObject = partPointerToPython<QCPAxisBase>(key);
    if (!keyObject)
        return nullptr;
    PyObject* valueObject = partPointerToPython<QCPAxisBase>(value);
    if (!valueObject) {
        Py_DECREF(keyObject);
        return nullptr;
    }
    PyObject* args = PyTuple_New(2);
    if (!args) {
        Py_DECREF(keyObject);
        Py_DECREF(valueObject);
        return nullptr;
    }
    PyTuple_SetItem(args, 0, keyObject);
    PyTuple_SetItem(args, 1, valueObject);
    Shiboken::AutoDecRef pyArgs(args);
    Shiboken::AutoDecRef result(PyObject_Call(callable, pyArgs.object(), nullptr));
    if (result.isNull()) {
        Shiboken::Errors::storePythonOverrideErrorOrPrint(owner, funcName);
        return nullptr;
    }
    if (result.object() == Py_None) {
        qcp::reportMisuse(Q_FUNC_INFO, "createSystem must return a QCPCoordinateSystem");
        return nullptr;
    }
    if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPCoordinateSystem>(),
                                                                 result.object())) {
        qcp::reportMisuse(Q_FUNC_INFO, "createSystem must return a QCPCoordinateSystem");
        return nullptr;
    }
    if (!Shiboken::Object::isValid(result.object(), true))
        return nullptr;
    QCPCoordinateSystem* system = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<QCPCoordinateSystem>(), result.object(),
                                              &system);
    if (!system) {
        qcp::reportMisuse(Q_FUNC_INFO, "createSystem must return a QCPCoordinateSystem");
        return nullptr;
    }
    auto* wrapper = reinterpret_cast<SbkObject*>(result.object());
    if (Shiboken::Object::hasOwnership(wrapper))
        Shiboken::Object::releaseOwnership(wrapper);
    invalidateOnDestroy(system);
    return system;
}

// A coordinate system a Python subclass constructs belongs to its area (the QObject parent), so the
// wrapper gives up ownership and is invalidated once C++ deletes it.
inline void giveCoordinateSystemToItsParent(PyObject* self)
{
    giveToItsParent<QCPCoordinateSystem>(self);
    auto* system = static_cast<QCPCoordinateSystem*>(
        Shiboken::Object::cppPointer(reinterpret_cast<SbkObject*>(self), Shiboken::SbkType<QCPCoordinateSystem>()));
    if (system)
        invalidateOnDestroy(system);
}

#endif
