// Native glue for Python coordinate systems and the area that creates them.
#ifndef NEOQCP_BINDINGS_GLUE_SYSTEMS_H
#define NEOQCP_BINDINGS_GLUE_SYSTEMS_H

#include <qcustomplot.h>
#include <shiboken.h>
#include <algorithm>
#include <memory>
#include <utility>
#include "glue.h"

// The base implementation of QCPAxisRect's protected createSystem, called from the wrapper's
// Python-override fallback. The token paste keeps the protected function name out of injected
// snippets, which shiboken scans to decide whether the generated direct call is still needed.
#define NEOQCP_CREATE_SYSTEM_NAME createSystem
#define neoqcpBaseAxisRectCreateSystem(rect, key, value) \
    ((rect)->QCPAxisRect::NEOQCP_CREATE_SYSTEM_NAME((key), (value)))

inline bool systemRegisteredWithArea(const QCPCoordinateSystem* system)
{
    if (!system || !system->area().get())
        return false;
    const QList<QCPHandle<QCPCoordinateSystem>> systems = system->area()->systems();
    return std::any_of(systems.begin(), systems.end(),
                       [system](const QCPHandle<QCPCoordinateSystem>& registered) {
                           return registered.get() == system;
                       });
}

// Calls a Python QCPAxisRect::createSystem override. A returned system is handed to C++ (the area owns
// its children); None, a non-system, or a system made for another area/axis pair is misuse and falls
// back to the base class's system.
inline QCPCoordinateSystem* createSystemFromPython(PyObject* callable, QCPArea* area, QCPAxisBase* key,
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
    QCPCoordinateSystem* system = nullptr;
    bool valid = result.object() != Py_None
        && Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPCoordinateSystem>(),
                                                                  result.object());
    if (valid) {
        if (!Shiboken::Object::isValid(result.object(), true))
            return nullptr;
        Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<QCPCoordinateSystem>(),
                                                  result.object(), &system);
    }
    if (!system || system->area().get() != area || system->keyAxis().get() != key
        || system->valueAxis().get() != value) {
        if (system && !systemRegisteredWithArea(system)) {
            invalidateOnDestroy(system);
            delete system;
        }
        qcp::reportMisuse(Q_FUNC_INFO,
                          "createSystem must return a QCPCoordinateSystem for this area and axis pair");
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
