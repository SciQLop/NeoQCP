// Native glue, included by bindings.h so every wrapper sees it. A part the plot owns crosses to Python
// through neoqcpOwnedToPython: the wrapper keeps its plot alive, and the wrapper is invalidated when the
// C++ object dies. Nothing else converts such an object.
#ifndef NEOQCP_BINDINGS_GLUE_H
#define NEOQCP_BINDINGS_GLUE_H

#include <shiboken.h>
#include <QList>
#include <QObject>
#include <unordered_set>

// The objects whose destruction hook is connected, one entry each. Kept beside the object, not in
// its properties, so the QObject's dynamic property list stays what the user put there.
// simplify: a plain set, touched only on the GUI thread (parts are GUI-thread objects). If parts are ever
// destroyed off the GUI thread, guard it with a mutex and take the lock in the destroyed hook too.
inline std::unordered_set<const QObject *> &watchedObjects()
{
    static std::unordered_set<const QObject *> watched;
    return watched;
}

template <typename W>
void invalidateAndUnregister(W *wrapper)
{
    Shiboken::Object::setValidCpp(wrapper, false);
    Shiboken::BindingManager::instance().unregisterWrapper(wrapper);
}

// Watches \a object once, for the wrapper made by neoqcpOwnedToPython. When the C++ object dies, that
// wrapper is invalidated, so using it raises RuntimeError. Its map entry is dropped too, so a new object
// at the same address gets a new wrapper. If the interpreter is already gone (shutdown), there is no GIL
// to take and nothing left to invalidate.
template <typename T>
void invalidateOnDestroy(T *object)
{
    if (!watchedObjects().insert(object).second)
        return;
    QObject::connect(object, &QObject::destroyed, [key = static_cast<const QObject *>(object)] {
        watchedObjects().erase(key);
        if (!Py_IsInitialized())
            return;
        Shiboken::GilState gil;
        if (SbkObject *wrapper = Shiboken::BindingManager::instance().retrieveWrapper(static_cast<const void *>(key)))
            invalidateAndUnregister(wrapper);
    });
}

// Converts an object the plot owns to its Python wrapper; a null object becomes None.
// The wrapper keeps \a owner alive (a null owner keeps nothing alive). The plot is the root:
// nothing owns it, so parentPlot() passes no owner.
template <typename T>
PyObject *neoqcpOwnedToPython(PyTypeObject *type, T *object, PyObject *owner)
{
    if (!object)
        Py_RETURN_NONE;
    PyObject *wrapper = Shiboken::Conversions::pointerToPython(type, object);
    if (!wrapper)
        return nullptr;
    if (owner)
        Shiboken::Object::keepReference(reinterpret_cast<SbkObject *>(wrapper), "owner", owner);
    invalidateOnDestroy(object);
    return wrapper;
}

// A part as its object, owned by the part's own plot: the part lives as long as its plot. The types
// come from the typesystem rule that calls this (SbkType<...>() is declared only in the module header).
template <typename Part>
PyObject *neoqcpPartToPython(PyTypeObject *partType, PyTypeObject *plotType, Part *part)
{
    if (!part)
        Py_RETURN_NONE;
    QCustomPlot *plot = part->teardownPlot();
    PyObject *owner = plot ? Shiboken::Conversions::pointerToPython(plotType, plot) : nullptr;
    PyObject *wrapper = neoqcpOwnedToPython(partType, part, owner);
    Py_XDECREF(owner);
    return wrapper;
}

// A list of parts, element by element: each one is kept alive and hooked like a single return.
template <typename Part>
PyObject *neoqcpPartListToPython(PyTypeObject *partType, PyTypeObject *plotType, const QList<Part *> &parts)
{
    PyObject *list = PyList_New(parts.size());
    if (!list)
        return nullptr;
    for (qsizetype i = 0; i < parts.size(); ++i) {
        PyObject *item = neoqcpPartToPython(partType, plotType, parts[i]);
        if (!item) {
            Py_DECREF(list);
            return nullptr;
        }
        PyList_SetItem(list, i, item);
    }
    return list;
}

// A part handle as its object (a handle names nothing once its part is gone: None).
template <typename Handle>
PyObject *neoqcpHandlePartToPython(PyTypeObject *partType, PyTypeObject *plotType, const Handle &handle)
{
    return neoqcpPartToPython(partType, plotType, handle.get());
}

#endif
