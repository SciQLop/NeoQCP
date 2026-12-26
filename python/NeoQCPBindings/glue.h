// Native glue, included by bindings.h so every wrapper sees it. A part the plot owns crosses to Python
// with its plot kept alive and its wrapper invalidated when the C++ object dies. Every part type gets
// that from its converter (installPartConverter), so returns, signal arguments and list elements agree.
#ifndef NEOQCP_BINDINGS_GLUE_H
#define NEOQCP_BINDINGS_GLUE_H

#include <shiboken.h>
// Private shiboken header: we clear wrapper->d->hasOwnership directly because releaseOwnership would invalidate wrappers it refers to; safe because shiboken is pinned at exactly 6.12.0.
#include <basewrapper_p.h>
#include <QCoreApplication>
#include <QObject>
#include <array>
#include <atomic>
#include <chrono>
#include <optional>
#include <cstring>
#include <limits>
#include <memory>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

// Shiboken stores an exception raised in a Python override until the enclosing Python call returns,
// where it would be raised again. Reporting it through sys.unraisablehook lets one override fail
// without aborting a replot or an event delivery.
struct OverrideErrorReporter
{
    ~OverrideErrorReporter()
    {
        if (Shiboken::Errors::occurred() != nullptr)
            PyErr_WriteUnraisable(nullptr);
    }
};

// The Shiboken converter of a bound C++ enum, looked up by its full Qt meta type name. Null when
// the enum is not bound.
inline SbkConverter *enumDetailsConverter(const QMetaType &metaType)
{
    const char *name = metaType.name();
    if (!name)
        return nullptr;
    return Shiboken::Conversions::getConverter(name);
}

// The QVariant details a selectTest reports: invalid -> None, a QCPDataSelection copy, an int, a
// float, a bool, a str, a bound enum as its Python enum value, or a QVariantMap dict whose values
// convert the same way. Nested dicts stop at a fixed depth so cyclic or deep maps raise RecursionError.
inline PyObject *detailsToPythonAt(const QVariant& details, int depth)
{
    if (!details.isValid())
        Py_RETURN_NONE;
    if (details.typeId() == qMetaTypeId<QCPDataSelection>()) {
        SbkConverter *converter = Shiboken::Conversions::getConverter("QCPDataSelection");
        if (!converter) {
            PyErr_SetString(PyExc_RuntimeError, "no converter for QCPDataSelection");
            return nullptr;
        }
        QCPDataSelection selection = details.value<QCPDataSelection>();
        return Shiboken::Conversions::copyToPython(converter, &selection);
    }
    const QMetaType metaType = details.metaType();
    if (metaType.flags().testFlag(QMetaType::IsEnumeration)) {
        if (SbkConverter *converter = enumDetailsConverter(metaType))
            return Shiboken::Conversions::copyToPython(converter, details.constData());
        int value = 0;
        if (!QMetaType::convert(metaType, details.constData(), QMetaType::fromType<int>(), &value))
            value = details.toInt();
        return PyLong_FromLong(value);
    }
    switch (details.typeId())
    {
        case QMetaType::Int:
            return PyLong_FromLong(details.toInt());
        case QMetaType::UInt:
            return PyLong_FromUnsignedLong(details.toUInt());
        case QMetaType::LongLong:
            return PyLong_FromLongLong(details.toLongLong());
        case QMetaType::ULongLong:
            return PyLong_FromUnsignedLongLong(details.toULongLong());
        case QMetaType::Double:
            return PyFloat_FromDouble(details.toDouble());
        case QMetaType::Bool:
            return PyBool_FromLong(details.toBool());
        case QMetaType::QString: {
            const QByteArray text = details.toString().toUtf8();
            return PyUnicode_FromStringAndSize(text.constData(), text.size());
        }
        case QMetaType::QVariantMap: {
            constexpr int maxDetailsDepth = 32;
            if (depth >= maxDetailsDepth) {
                PyErr_SetString(PyExc_RecursionError, "selectTest details nested too deeply");
                return nullptr;
            }
            const QVariantMap map = details.toMap();
            PyObject *dict = PyDict_New();
            if (!dict)
                return nullptr;
            for (auto it = map.cbegin(); it != map.cend(); ++it) {
                PyObject *value = detailsToPythonAt(it.value(), depth + 1);
                const QByteArray key = it.key().toUtf8();
                if (!value || PyDict_SetItemString(dict, key.constData(), value) < 0) {
                    Py_XDECREF(value);
                    Py_DECREF(dict);
                    return nullptr;
                }
                Py_DECREF(value);
            }
            return dict;
        }
        default:
            break;
    }
    const char *typeName = details.metaType().name();
    PyErr_Format(PyExc_TypeError, "selectTest details cannot convert QVariant type %s",
                 typeName ? typeName : "unknown");
    return nullptr;
}

inline PyObject *detailsToPython(const QVariant& details)
{
    return detailsToPythonAt(details, 0);
}

// The reverse of detailsToPython: None -> invalid, a QCPDataSelection copy, a bool, an int (int
// when it fits, qlonglong otherwise), a float, a str or a dict of these. Anything else is a
// TypeError and false. Nested dicts stop at a fixed depth so cyclic or deep maps raise RecursionError.
inline bool detailsFromPythonAt(PyObject *object, QVariant *details, int depth)
{
    if (!object || object == Py_None) {
        *details = QVariant();
        return true;
    }
    if (PyBool_Check(object)) {
        *details = QVariant(object == Py_True);
        return true;
    }
    if (PyLong_Check(object)) {
        int overflow = 0;
        const long long value = PyLong_AsLongLongAndOverflow(object, &overflow);
        if (value == -1 && PyErr_Occurred())
            return false;
        if (overflow) {
            PyErr_SetString(PyExc_OverflowError, "selectTest details int does not fit in a long long");
            return false;
        }
        if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
            *details = QVariant(static_cast<qlonglong>(value));
        else
            *details = QVariant(static_cast<int>(value));
        return true;
    }
    if (PyFloat_Check(object)) {
        const double value = PyFloat_AsDouble(object);
        if (value == -1.0 && PyErr_Occurred())
            return false;
        *details = QVariant(value);
        return true;
    }
    if (PyUnicode_Check(object)) {
        Py_ssize_t length = 0;
        const char *text = PyUnicode_AsUTF8AndSize(object, &length);
        if (!text)
            return false;
        *details = QVariant(QString::fromUtf8(text, length));
        return true;
    }
    SbkConverter *selectionConverter = Shiboken::Conversions::getConverter("QCPDataSelection");
    if (selectionConverter && Shiboken::Conversions::isPythonToCppConvertible(selectionConverter, object)) {
        QCPDataSelection selection;
        Shiboken::Conversions::pythonToCppCopy(selectionConverter, object, &selection);
        *details = QVariant::fromValue(selection);
        return true;
    }
    if (PyDict_Check(object)) {
        constexpr int maxDetailsDepth = 32;
        if (depth >= maxDetailsDepth) {
            PyErr_SetString(PyExc_RecursionError, "selectTest details nested too deeply");
            return false;
        }
        QVariantMap map;
        PyObject *key = nullptr;
        PyObject *value = nullptr;
        Py_ssize_t position = 0;
        bool ok = true;
        while (PyDict_Next(object, &position, &key, &value)) {
            if (!PyUnicode_Check(key)) {
                PyErr_SetString(PyExc_TypeError, "selectTest details dict keys must be strings");
                ok = false;
                break;
            }
            Py_ssize_t keyLength = 0;
            const char *keyText = PyUnicode_AsUTF8AndSize(key, &keyLength);
            if (!keyText) {
                ok = false;
                break;
            }
            QVariant converted;
            if (!detailsFromPythonAt(value, &converted, depth + 1)) {
                ok = false;
                break;
            }
            map.insert(QString::fromUtf8(keyText, keyLength), converted);
        }
        if (!ok)
            return false;
        *details = QVariant::fromValue(map);
        return true;
    }
    PyErr_Format(PyExc_TypeError,
                 "selectTest details must be a QCPDataSelection, an int, a float, a str, a dict or None, not %s",
                 Py_TYPE(object)->tp_name);
    return false;
}

inline bool detailsFromPython(PyObject *object, QVariant *details)
{
    return detailsFromPythonAt(object, details, 0);
}

// A selectTest result as Python sees it: the distance and its converted details.
inline PyObject *selectTestResultToPython(double distance, const QVariant &details)
{
    PyObject *pyDetails = detailsToPython(details);
    if (!pyDetails)
        return nullptr;
    return Py_BuildValue("(dN)", distance, pyDetails);
}

// A selectTest Python override returns a number or a (number, details) pair. C++ gets the distance,
// -1 when the shape is wrong or the override fails, and the error is reported through
// OverrideErrorReporter once.
inline double selectTestOverrideFromPython(PyObject *callable, const QPointF &pos, bool onlySelectable,
                                           QVariant *details, const char *ownerClassName, const char *funcName)
{
    OverrideErrorReporter reporter;
    Shiboken::AutoDecRef pyArgs(Py_BuildValue("(NN)",
        Shiboken::Conversions::copyToPython(Shiboken::Conversions::getConverter("QPointF"), &pos),
        Shiboken::Conversions::copyToPython(Shiboken::Conversions::PrimitiveTypeConverter<bool>(), &onlySelectable)));
    if (pyArgs.isNull())
        return -1;
    Shiboken::AutoDecRef pyResult(PyObject_Call(callable, pyArgs.object(), nullptr));
    if (pyResult.isNull()) {
        Shiboken::Errors::storePythonOverrideErrorOrPrint(ownerClassName, funcName);
        return -1;
    }
    PyObject *distanceObject = pyResult.object();
    PyObject *detailsObject = Py_None;
    if (PyTuple_Check(pyResult.object())) {
        if (PyTuple_Size(pyResult.object()) != 2) {
            PyErr_SetString(PyExc_TypeError, "selectTest must return a number or a (number, details) pair");
            return -1;
        }
        distanceObject = PyTuple_GetItem(pyResult.object(), 0);
        detailsObject = PyTuple_GetItem(pyResult.object(), 1);
    }
    Shiboken::Conversions::PythonToCppConversion conversion =
        Shiboken::Conversions::pythonToCppConversion(Shiboken::Conversions::PrimitiveTypeConverter<double>(), distanceObject);
    if (!conversion) {
        PyErr_SetString(PyExc_TypeError, "selectTest must return a number or a (number, details) pair");
        return -1;
    }
    double distance = 0.0;
    conversion(distanceObject, &distance);
    if (PyErr_Occurred())
        return -1;
    QVariant parsedDetails;
    if (!detailsFromPython(detailsObject, &parsedDetails))
        return -1;
    if (details)
        *details = parsedDetails;
    return distance;
}

inline PyObject *hitPartAndPointToPython(PyObject *part, const QCPDataPoint &point)
{
    if (!part)
        return nullptr;
    SbkConverter *converter = Shiboken::Conversions::getConverter("QCPDataPoint");
    if (!converter) {
        Py_DECREF(part);
        PyErr_SetString(PyExc_RuntimeError, "no converter for QCPDataPoint");
        return nullptr;
    }
    PyObject *pyPoint = Shiboken::Conversions::copyToPython(converter, &point);
    if (!pyPoint) {
        Py_DECREF(part);
        return nullptr;
    }
    PyObject *result = PyTuple_New(2);
    if (!result) {
        Py_DECREF(part);
        Py_DECREF(pyPoint);
        return nullptr;
    }
    PyTuple_SetItem(result, 0, part);
    PyTuple_SetItem(result, 1, pyPoint);
    return result;
}

// Set by stopPythonWork, which the package registers with atexit. atexit runs before finalization starts,
// so from then on no cleanup takes the GIL. Py_IsFinalizing is not in the 3.12 limited API this module builds
// against, so this flag is the finalization test.
inline std::atomic<bool>& interpreterStopping()
{
    static std::atomic<bool> stopping { false };
    return stopping;
}

// True once the interpreter is shutting down. Taking the GIL then can hang, so cleanup that would need it is
// skipped: the objects are left for the process to end.
// A thread can still pass this check just before finalization begins and then ask for the GIL. That window is
// inherent to the limited API: it has no Py_IsFinalizing, and the atexit flag is set before finalization starts,
// so only a thread already past the check can be caught in it. What a worker may do makes a WorkerCall first, and
// stopPythonWork() waits for those.
inline bool pythonIsGone()
{
    return interpreterStopping().load() || !Py_IsInitialized();
}

inline std::atomic<int>& workerCalls()
{
    static std::atomic<int> running { 0 };
    return running;
}

// Made before pythonIsGone() is asked, by what a worker thread may do with Python: stopPythonWork() waits for the
// ones that were told Python is there.
struct WorkerCall
{
    WorkerCall() { ++workerCalls(); }
    ~WorkerCall() { --workerCalls(); }
    WorkerCall(const WorkerCall&) = delete;
    WorkerCall& operator=(const WorkerCall&) = delete;
};

// Each of them needs the GIL, which the caller has. There is a limit because some never end: after a bare os.fork()
// the worker is not in the child, and a weakref callback may wait for a lock that the exiting thread holds.
inline void waitForWorkerCalls()
{
    if (workerCalls() == 0)
        return;
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    PyThreadState* const state = PyEval_SaveThread();
    while (workerCalls() > 0 && std::chrono::steady_clock::now() < limit)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    PyEval_RestoreThread(state);
}

// The objects handling an event now, each with its depth. C++ can call Python inside an event (a slot, an item's
// draw, a Qt message handler), and the garbage collector may run there and drop the last reference to the very
// widget Qt is delivering to. Qt goes on using that widget after the event returns, so it must not be deleted then.
// simplify: a plain map, touched on the GUI thread only, like watchedObjects.
inline std::unordered_map<const QObject *, int> &objectsInEvent()
{
    static std::unordered_map<const QObject *, int> depths;
    return depths;
}

inline void markInEvent(const QObject *object)
{
    ++objectsInEvent()[object];
}

inline void unmarkInEvent(const QObject *object)
{
    const auto entry = objectsInEvent().find(object);
    if (entry != objectsInEvent().end() && --entry->second == 0)
        objectsInEvent().erase(entry);
}

// Marks \a object as handling an event for the scope's lifetime: the wrapper's event() holds one when Python does
// not override it.
class EventScope
{
public:
    explicit EventScope(const QObject *object) : mObject(object) { markInEvent(object); }
    ~EventScope() { unmarkInEvent(mObject); }
    EventScope(const EventScope &) = delete;
    EventScope &operator=(const EventScope &) = delete;

private:
    const QObject *mObject;
};

// A Python override of event() is a bound method holding the object: the wrapper's event() drops it after the
// override returns, still inside the event. So the mark ends only when the event loop runs after the override: a
// nested loop inside the override (a dialog's exec(), processEvents) cannot end it early.
template <typename T>
class OverriddenEventScope
{
public:
    explicit OverriddenEventScope(PyObject *boundOverride) : mObject(objectOf(boundOverride))
    {
        if (mObject)
            markInEvent(mObject);
    }
    ~OverriddenEventScope()
    {
        if (mObject)
            QMetaObject::invokeMethod(QCoreApplication::instance(), [object = mObject] { unmarkInEvent(object); },
                                      Qt::QueuedConnection);
    }
    OverriddenEventScope(const OverriddenEventScope &) = delete;
    OverriddenEventScope &operator=(const OverriddenEventScope &) = delete;

private:
    static const QObject *objectOf(PyObject *boundOverride)
    {
        Shiboken::AutoDecRef self(PyObject_GetAttrString(boundOverride, "__self__"));
        if (self.isNull() || !Shiboken::Object::checkType(self.object()))
        {
            PyErr_Clear();
            return nullptr;
        }
        return static_cast<const T *>(
            Shiboken::Object::cppPointer(reinterpret_cast<SbkObject *>(self.object()), Shiboken::SbkType<T>()));
    }

    const QObject *mObject;
};

// The destructor shiboken calls when Python drops the last reference to an object it owns. An object handling an
// event goes to deleteLater: Qt deletes it once the event and whatever Qt does after it are over.
template <typename T>
void deleteOutsideEvents(void *cppObject)
{
    auto *object = static_cast<T *>(cppObject);
    if (objectsInEvent().contains(object))
        object->deleteLater();
    else
        delete object;
}

// The objects whose destruction hook is connected, one entry each. Kept beside the object, not in
// its properties, so the QObject's dynamic property list stays what the user put there.
// simplify: a plain set, touched only on the GUI thread (parts are GUI-thread objects). If parts are ever
// destroyed off the GUI thread, guard it with a mutex and take the lock in the destroyed hook too.
inline std::unordered_set<const QObject *> &watchedObjects()
{
    static std::unordered_set<const QObject *> watched;
    return watched;
}

// PySide 6.12 leaks the class dict of a Python QObject subclass once its feature machinery (true_property,
// snake_case) has touched the class: the dict's staticMetaObject wrapper outlives the class and the QMetaObject the
// class freed, and stays registered at that freed address. Shiboken keeps every wrapper registered at an address, so a
// NeoQCP object made there later sits next to the leftover. Every lookup that takes the first wrapper at the address,
// whatever its type, can get the leftover: PySide's conversion of a QObject (the part came back as a QMetaObject), the
// wrapper class's metaObject() and qt_metacast(), and the shiboken 6.12.0 destroy() of a Python-made object C++ owns,
// which releases its wrapper again when any wrapper is left at the address (after its last reference was dropped).
// Which wrapper comes first depends on the standard library's multimap. A live QMetaObject never shares an address with
// a live NeoQCP object, so a QMetaObject wrapper found there is the leftover: it is invalidated and unregistered.
// Called by the C++ wrapper's constructor of every NeoQCP QObject class Python can construct (typesystem), when an
// object goes to Python, and when a Python-made object goes to C++.
// simplify: drops QMetaObject leftovers only, the one leak seen. A leftover of another type would need a scan of every
// wrapper at the address against the object's type.
inline void dropLeftoverWrappers(const void *address)
{
    static PyTypeObject *metaObjectType = nullptr;
    if (!metaObjectType)
        metaObjectType = Shiboken::Conversions::getPythonTypeObject("QMetaObject");
    if (!metaObjectType)
        return; // the type was never loaded, so no QMetaObject wrapper exists
    auto &bindings = Shiboken::BindingManager::instance();
    SbkObject *previous = nullptr;
    while (SbkObject *leftover = bindings.retrieveWrapper(address, metaObjectType)) {
        if (leftover == previous)
            break; // a wrapper with no C++ pointer left cannot be unregistered: stop rather than spin
        bindings.releaseWrapper(leftover);
        previous = leftover;
    }
}

// Hands a Python-made object to C++, which destroys it later: shiboken's destroy() must then find no leftover wrapper
// at its address. \a T is the static type the caller knows, so the pointer is read without a base-index search.
template <typename T>
void giveToCpp(SbkObject *wrapper)
{
    dropLeftoverWrappers(Shiboken::Object::cppPointer(wrapper, Shiboken::SbkType<T>()));
    Shiboken::Object::releaseOwnership(wrapper);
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
        if (pythonIsGone())
            return;
        Shiboken::GilState gil;
        if (SbkObject *wrapper = Shiboken::BindingManager::instance().retrieveWrapper(static_cast<const void *>(key)))
            invalidateAndUnregister(wrapper);
    });
}

class QInputEvent;

// Events whose wrapper already existed when they were offered: an outer Python frame (a subclass's
// override) still holds them, so they stay valid after the slots.
inline std::unordered_set<const void*>& inputEventsWrappedBefore()
{
    static std::unordered_set<const void*> events;
    return events;
}

// Invalidates the wrapper of a key, mouse or wheel event that the event's signals made, once they have run,
// so a slot that kept the event gets RuntimeError instead of reading freed memory. Qt owns the event.
// A wrapper the caller made in Python, or one that existed before the event was offered, stays valid.
inline void invalidateInputEvent(QInputEvent* event, bool afterDelivery)
{
    if (pythonIsGone())
        return;
    Shiboken::GilState gil;
    const auto key = static_cast<const void*>(event);
    auto& wrappedBefore = inputEventsWrappedBefore();
    SbkObject* wrapper = Shiboken::BindingManager::instance().retrieveWrapper(key);
    if (!afterDelivery) {
        if (wrapper)
            wrappedBefore.insert(key);
        return;
    }
    const bool heldBeforehand = wrappedBefore.erase(key) > 0;
    if (wrapper && !heldBeforehand && !Shiboken::Object::hasOwnership(wrapper))
        invalidateAndUnregister(wrapper);
}

// A wrapper that C++ owns but that is a shiboken C++ wrapper class (a Python-made part, or a subclass) holds one
// extra reference of its own until the C++ destructor runs, and that destructor invalidates it. An "owner" reference
// from such a wrapper to its plot would close a cycle the collector cannot see (the plot would never die). So no
// part gets the link in that state, whatever its type: it is C++'s, and dies with its plot like any part. Parts
// C++ made and creator results are plain wrappers and keep the link (holding one keeps the plot alive).
inline bool ownerLinkWouldLeak(PyObject *wrapper)
{
    auto *object = reinterpret_cast<SbkObject *>(wrapper);
    return Shiboken::Object::hasCppWrapper(object) && !Shiboken::Object::hasOwnership(object);
}

// Converts an object the plot owns to its Python wrapper; a null object becomes None.
// The wrapper keeps \a owner alive (a null owner keeps nothing alive). The plot is the root:
// nothing owns it, so parentPlot() passes no owner.
template <typename T>
PyObject *neoqcpOwnedToPython(PyTypeObject *type, T *object, PyObject *owner)
{
    if (!object)
        Py_RETURN_NONE;
    dropLeftoverWrappers(object);
    PyObject *wrapper = Shiboken::Conversions::pointerToPython(type, object);
    if (!wrapper)
        return nullptr;
    if (owner && !ownerLinkWouldLeak(wrapper))
        Shiboken::Object::keepReference(reinterpret_cast<SbkObject *>(wrapper), "owner", owner);
    invalidateOnDestroy(object);
    return wrapper;
}

// The cell store of a colour map, as its Python object: the map owns the data, so the wrapper keeps the
// map alive and is invalidated when the map dies. The store is never replaced, so its
// address holds for the map's lifetime.
inline PyObject *colorMapDataToPython(QCPColorMap *map, PyObject *mapWrapper)
{
    QCPColorMapData *data = map->data().get();
    if (!data)
        Py_RETURN_NONE;
    PyObject *wrapper = Shiboken::Conversions::pointerToPython(Shiboken::SbkType<QCPColorMapData>(), data);
    if (!wrapper)
        return nullptr;
    Shiboken::Object::keepReference(reinterpret_cast<SbkObject *>(wrapper), "owner", mapWrapper);
    static std::unordered_set<const void *> watched;
    if (watched.insert(data).second) {
        QObject::connect(map, &QObject::destroyed, [data] {
            watched.erase(data);
            if (pythonIsGone())
                return;
            Shiboken::GilState gil;
            if (SbkObject *dead = Shiboken::BindingManager::instance().retrieveWrapper(data))
                invalidateAndUnregister(dead);
        });
    }
    return wrapper;
}

// The decorator each watched plottable has, by address, null when it has none. A decorator dies in two ways: its
// plottable dies, or it is replaced, and the only replacement Python reaches is installSelectionDecorator, which
// updates this map on every path. The plottable's selectionDecoratorChanged signal cannot drive this instead: it
// carries only the new pointer (not the one going away) and is skipped during plot teardown. Plain statics: the
// thread rule keeps every caller on the GUI thread.
inline std::unordered_map<const void *, const void *> &watchedDecorators()
{
    static std::unordered_map<const void *, const void *> decorators;
    return decorators;
}

inline void watchDecorator(QCPPlottable *plottable, QCPSelectionDecorator *decorator)
{
    const bool first = watchedDecorators().insert_or_assign(plottable, decorator).second;
    if (!first)
        return;
    QObject::connect(plottable, &QObject::destroyed, [key = static_cast<const void *>(plottable)] {
        const void *decorator = watchedDecorators()[key];
        watchedDecorators().erase(key);
        if (pythonIsGone() || !decorator)
            return;
        Shiboken::GilState gil;
        if (SbkObject *dead = Shiboken::BindingManager::instance().retrieveWrapper(decorator))
            invalidateAndUnregister(dead);
    });
}

// The selection decorator of a plottable, as its Python object: the plottable owns it, so the wrapper keeps the
// plottable alive and is invalidated when the plottable dies or replaces the decorator.
inline PyObject *selectionDecoratorToPython(QCPPlottable *plottable, PyObject *plottableWrapper)
{
    QCPSelectionDecorator *decorator = plottable->selectionDecorator().get();
    if (!decorator)
        Py_RETURN_NONE;
    PyObject *wrapper = Shiboken::Conversions::pointerToPython(Shiboken::SbkType<QCPSelectionDecorator>(), decorator);
    if (!wrapper)
        return nullptr;
    if (!ownerLinkWouldLeak(wrapper))
        Shiboken::Object::keepReference(reinterpret_cast<SbkObject *>(wrapper), "owner", plottableWrapper);
    watchDecorator(plottable, decorator);
    return wrapper;
}

// plottable.setSelectionDecorator(decorator_or_None). In order: the argument is a decorator or None (TypeError);
// its wrapper is still valid (RuntimeError); it is not installed on another plottable (ValueError); C++ takes its
// ownership; the wrapper of the decorator it replaces is invalidated, so Python never touches the deleted one (a
// Python-made one is invalidated by its own C++ destructor, which also drops its extra reference); then the C++
// setter runs. The installed wrapper gets no "owner" reference to the plottable: that would be a cycle.
inline bool installSelectionDecorator(QCPPlottable *plottable, [[maybe_unused]] PyObject *plottableWrapper, PyObject *argument)
{
    QCPSelectionDecorator *decorator = nullptr;
    if (argument != Py_None) {
        if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPSelectionDecorator>(), argument)) {
            PyErr_SetString(PyExc_TypeError, "the selection decorator must be a selection decorator or None");
            return false;
        }
        Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<QCPSelectionDecorator>(), argument, &decorator);
    }
    if (argument != Py_None && !Shiboken::Object::isValid(argument, true))
        return false;
    QCPSelectionDecorator *current = plottable->selectionDecorator().get();
    if (decorator == current)
        return true;
    auto *wrapper = reinterpret_cast<SbkObject *>(argument);
    if (decorator && !Shiboken::Object::hasOwnership(wrapper)) {
        PyErr_SetString(PyExc_ValueError, "this selection decorator is already installed on a plottable");
        return false;
    }
    if (decorator)
        giveToCpp<QCPSelectionDecorator>(wrapper);
    if (current)
        if (SbkObject *old = Shiboken::BindingManager::instance().retrieveWrapper(current); old && !ownerLinkWouldLeak(reinterpret_cast<PyObject *>(old)))
            invalidateAndUnregister(old);
    plottable->setSelectionDecorator(std::unique_ptr<QCPSelectionDecorator>(decorator));
    if (decorator) {
        watchDecorator(plottable, decorator);
    } else if (auto watched = watchedDecorators().find(plottable); watched != watchedDecorators().end()) {
        watched->second = nullptr; // the freed address may be reused by a live object: the hook must not look it up
    }
    return true;
}

// QObject.setProperty on a plottable. Qt's meta-object reaches the private WRITE of the selectionDecorator property
// (setSelectionDecoratorRaw, which takes ownership), bypassing the checks above. That name goes through the same glue
// as setSelectionDecorator, so the outcome is identical; every other name is QObject.setProperty itself. The other
// pointer-valued properties take parts the plot already owns and are safe (test_axes_tickers_bars.py pins them).
inline PyObject *plottableSetProperty(QCPPlottable *plottable, PyObject *self, const char *name, PyObject *value)
{
    if (std::strcmp(name, "selectionDecorator") == 0) {
        if (!installSelectionDecorator(plottable, self, value))
            return nullptr;
        Py_RETURN_TRUE;
    }
    Shiboken::AutoDecRef qtCore(PyImport_ImportModule("PySide6.QtCore"));
    Shiboken::AutoDecRef qObject(PyObject_GetAttrString(qtCore, "QObject"));
    Shiboken::AutoDecRef setProperty(PyObject_GetAttrString(qObject, "setProperty"));
    return PyObject_CallFunction(setProperty, "OsO", self, name, value);
}

// The plot a part belongs to, which keeps the part's Python wrapper alive. The plot is the root.
template <typename Part>
QCustomPlot *plotOf(Part *part)
{
    return part->teardownPlot();
}

inline QCustomPlot *plotOf(QCustomPlot *) { return nullptr; }

inline QCustomPlot *plotOf(QCPLayer *layer) { return layer->parentPlot(); }

// The Python type each part converts to when PySide has no wrapper for the object yet.
template <typename Part>
PyTypeObject *&partType()
{
    static PyTypeObject *type = nullptr;
    return type;
}

// PySide's lookup returns the wrapper of the object's dynamic type (existing or new). It is declared
// here, not included: the generator parses this header without PySide's include path.
namespace PySide {
PyObject *getWrapperForQObject(QObject *cppSelf, PyTypeObject *sbkType);
}

// The C++ pointer to Python conversion of a part type. A part's plot is its owner: the wrapper keeps the
// plot alive. The part is hooked, so its wrapper is invalidated when the C++ object is destroyed.
template <typename Part>
PyObject *partPointerToPython(const void *cppIn)
{
    Part *part = static_cast<Part *>(const_cast<void *>(cppIn));
    if (!part)
        Py_RETURN_NONE;
    dropLeftoverWrappers(static_cast<QObject *>(part));
    PyObject *wrapper = PySide::getWrapperForQObject(part, partType<Part>());
    if (!wrapper)
        return nullptr;
    QCustomPlot *plot = plotOf(part);
    PyObject *owner = plot ? partPointerToPython<QCustomPlot>(plot) : nullptr;
    if (owner) {
        if (!ownerLinkWouldLeak(wrapper))
            Shiboken::Object::keepReference(reinterpret_cast<SbkObject *>(wrapper), "owner", owner);
        Py_DECREF(owner);
    }
    invalidateOnDestroy(part);
    return wrapper;
}

// A part the plot owns, as its Python object: the plot's wrapper is its owner. A null plot (a part with none)
// has no owner and goes on with None; null with the error set only when the conversion itself fails.
template <typename T>
PyObject *plotOwnedToPython(PyTypeObject *type, T *object, QCustomPlot *plot)
{
    PyObject *owner = partPointerToPython<QCustomPlot>(plot);
    if (!owner)
        return nullptr;
    PyObject *result = neoqcpOwnedToPython(type, object, owner);
    Py_DECREF(owner);
    return result;
}

// Replaces the conversion of the type named \a name. Called once per part type, when the module is
// imported (installPartConverters in the typesystem). A name the module does not know is a typo or a type that
// is not bound: ImportError, false.
template <typename Part>
bool installPartConverter(const char *name)
{
    SbkConverter *converter = Shiboken::Conversions::getConverter(name);
    if (!converter) {
        PyErr_Format(PyExc_ImportError, "no part converter to install: %s is not a bound type", name);
        return false;
    }
    partType<Part>() = Shiboken::SbkType<Part>();
    Shiboken::Conversions::setCppPointerToPythonFunction(converter, &partPointerToPython<Part>);
    return true;
}

// A handle parameter takes the part itself too. The part's own Python object converts to a handle of that
// part, which holds the part for the call only (the plot keeps it alive). Installed once per handle type.
template <typename Part>
void partToHandle(PyObject *object, void *handle)
{
    Part *part = nullptr;
    if (object != Py_None && !Shiboken::Object::isValid(object, true))
        return; // RuntimeError is set; the generated call code checks for it before calling C++
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<Part>(), object, &part);
    *static_cast<QCPHandle<Part> *>(handle) = QCPHandle<Part>(part);
}

template <typename Part>
decltype(&partToHandle<Part>) partIsHandleSource(PyObject *object)
{
    return Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<Part>(), object)
        ? &partToHandle<Part>
        : nullptr;
}

template <typename Part>
void installHandleConverter()
{
    Shiboken::Conversions::addPythonToCppValueConversion(Shiboken::SbkType<QCPHandle<Part>>(), &partToHandle<Part>,
                                                         &partIsHandleSource<Part>);
}

// A handle a signal carries arrives in Python as the part itself (None when it is dead), and a
// signal emitted from Python takes the part for it. Only a transient argument: the C++ slot gets
// a handle of its own, which cannot read the object once it is gone.
template <typename Part>
PyObject *handlePartToPython(const void *cppIn)
{
    const auto *handle = static_cast<const QCPHandle<Part> *>(cppIn);
    Part *part = handle ? handle->get() : nullptr;
    if (!part)
        Py_RETURN_NONE;
    return partPointerToPython<Part>(part);
}

template <typename Part>
void installSignalHandleConverter(const char *name)
{
    SbkConverter *converter =
        Shiboken::Conversions::createConverter(Shiboken::SbkType<Part>(), &handlePartToPython<Part>);
    Shiboken::Conversions::registerConverterName(converter, name);
    Shiboken::Conversions::addPythonToCppValueConversion(converter, &partToHandle<Part>,
                                                         &partIsHandleSource<Part>);
}

// An element whose wrapper still owns it was made in Python and no layout has taken it yet. Ownership
// decides, not the plot: a plotless layout takes an element too, and then the element is C++'s.
inline bool isPythonMade(const QCPLayoutElement *element, PyObject *wrapper)
{
    return element && Shiboken::Object::hasOwnership(reinterpret_cast<SbkObject *>(wrapper));
}

// The layout takes a Python-made element: its wrapper gives the element up, and the wrapper is invalidated
// when the element dies, whether the layout keeps it or refuses it.
inline std::unique_ptr<QCPLayoutElement> adoptPythonElement(QCPLayoutElement *element, PyObject *wrapper)
{
    giveToCpp<QCPLayoutElement>(reinterpret_cast<SbkObject *>(wrapper));
    invalidateOnDestroy(element);
    return std::unique_ptr<QCPLayoutElement>(element);
}

// QCustomPlot.add(obj) for a Python-made item or plottable (QCustomPlot::add(std::unique_ptr<T>)). The glue
// refuses first: an object that Python does not own, or one that has a parent, already belongs somewhere else.
// A refused C++ add destroys its unique_ptr, so that refusal must not reach C++ for an object the caller still
// owns. On acceptance the wrapper gives up ownership and gets its owner link from the plot, not from Python.
template <typename Part>
PyObject *addOwnedPythonPart(QCustomPlot *plot, PyObject *plotWrapper, PyObject *object, SbkObject *wrapper, Part *part)
{
    if (!Shiboken::Object::hasOwnership(wrapper) || part->parent() != nullptr) {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "add() takes a Python-made object with no plot or parent: this one already has an owner");
        Py_RETURN_NONE;
    }
    const bool cppWrapper = Shiboken::Object::hasCppWrapper(wrapper);
    if (cppWrapper) {
        giveToCpp<Part>(wrapper);
    } else {
        dropLeftoverWrappers(part);
        wrapper->d->hasOwnership = false;
    }
    invalidateOnDestroy(part);
    auto handle = plot->add(std::unique_ptr<Part>(part));
    if (!handle.get())
        Py_RETURN_NONE;
    if (!cppWrapper)
        Shiboken::Object::keepReference(wrapper, "owner", plotWrapper);
    Py_INCREF(object);
    return object;
}

template <typename Part>
PyObject *addOwnedPythonPart(QCustomPlot *plot, PyObject *plotWrapper, PyObject *object, SbkObject *wrapper)
{
    Part *part = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<Part>(), object, &part);
    return addOwnedPythonPart(plot, plotWrapper, object, wrapper, part);
}

template <typename Concrete>
std::optional<PyObject *> addConcretePlottable(QCustomPlot *plot, PyObject *plotWrapper, PyObject *object)
{
    if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<Concrete>(), object))
        return std::nullopt;
    if (!Shiboken::Object::isValid(object, true))
        return static_cast<PyObject *>(nullptr);
    Concrete *concrete = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<Concrete>(), object, &concrete);
    return addOwnedPythonPart(plot, plotWrapper, object, reinterpret_cast<SbkObject *>(object),
                              static_cast<QCPPlottable *>(concrete));
}

// None is a valid C++ null pointer for Shiboken's pointer check, but not an object argument: add and take
// refuse it with TypeError instead of casting Py_None to a wrapper.
inline bool rejectMissingPythonObject(PyObject *object, const char *message)
{
    if (object != nullptr && object != Py_None)
        return false;
    PyErr_SetString(PyExc_TypeError, message);
    return true;
}

inline PyObject *addPythonObject(QCustomPlot *plot, PyObject *plotWrapper, PyObject *object)
{
    if (rejectMissingPythonObject(object, "add() takes a QCPItem or a QCPPlottable"))
        return nullptr;
    if (Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPItem>(), object)) {
        if (!Shiboken::Object::isValid(object, true))
            return nullptr;
        return addOwnedPythonPart<QCPItem>(plot, plotWrapper, object, reinterpret_cast<SbkObject *>(object));
    }
    if (Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPPlottable>(), object)) {
        if (!Shiboken::Object::isValid(object, true))
            return nullptr;
        return addOwnedPythonPart<QCPPlottable>(plot, plotWrapper, object, reinterpret_cast<SbkObject *>(object));
    }
    if (auto result = addConcretePlottable<QCPBars>(plot, plotWrapper, object))
        return *result;
    if (auto result = addConcretePlottable<QCPCurve>(plot, plotWrapper, object))
        return *result;
    if (auto result = addConcretePlottable<QCPFinancial>(plot, plotWrapper, object))
        return *result;
    if (auto result = addConcretePlottable<QCPStatisticalBox>(plot, plotWrapper, object))
        return *result;
    if (auto result = addConcretePlottable<QCPPolarGraph>(plot, plotWrapper, object))
        return *result;
    PyErr_SetString(PyExc_TypeError, "add() takes a QCPItem or a QCPPlottable");
    return nullptr;
}

// QCustomPlot.take(obj), the inverse of addPythonObject: the object leaves the plot and python owns it
// again. The wrapper gives up its keep-alive reference to the old plot so the taken object cannot keep it alive.
template <typename Part>
PyObject *takeOwnedPythonPart(QCustomPlot *plot, PyObject *object, SbkObject *wrapper, Part *part)
{
    std::unique_ptr<Part> taken = plot->take(QCPHandle<Part>(part));
    if (!taken)
        Py_RETURN_NONE;
    Shiboken::Object::keepReference(wrapper, "owner", Py_None);
    Shiboken::Object::getOwnership(wrapper);
    taken.release();
    Py_INCREF(object);
    return object;
}

template <typename Part>
PyObject *takeOwnedPythonPart(QCustomPlot *plot, PyObject *object, SbkObject *wrapper)
{
    Part *part = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<Part>(), object, &part);
    return takeOwnedPythonPart(plot, object, wrapper, part);
}

template <typename Concrete>
std::optional<PyObject *> takeConcretePlottable(QCustomPlot *plot, PyObject *object)
{
    if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<Concrete>(), object))
        return std::nullopt;
    if (!Shiboken::Object::isValid(object, true))
        return static_cast<PyObject *>(nullptr);
    Concrete *concrete = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<Concrete>(), object, &concrete);
    return takeOwnedPythonPart(plot, object, reinterpret_cast<SbkObject *>(object),
                               static_cast<QCPPlottable *>(concrete));
}

inline PyObject *takePythonObject(QCustomPlot *plot, PyObject *object)
{
    if (rejectMissingPythonObject(object, "take() takes a QCPItem or a QCPPlottable"))
        return nullptr;
    if (Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPItem>(), object)) {
        if (!Shiboken::Object::isValid(object, true))
            return nullptr;
        return takeOwnedPythonPart<QCPItem>(plot, object, reinterpret_cast<SbkObject *>(object));
    }
    if (Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPPlottable>(), object)) {
        if (!Shiboken::Object::isValid(object, true))
            return nullptr;
        return takeOwnedPythonPart<QCPPlottable>(plot, object, reinterpret_cast<SbkObject *>(object));
    }
    if (auto result = takeConcretePlottable<QCPBars>(plot, object))
        return *result;
    if (auto result = takeConcretePlottable<QCPCurve>(plot, object))
        return *result;
    if (auto result = takeConcretePlottable<QCPFinancial>(plot, object))
        return *result;
    if (auto result = takeConcretePlottable<QCPStatisticalBox>(plot, object))
        return *result;
    if (auto result = takeConcretePlottable<QCPPolarGraph>(plot, object))
        return *result;
    PyErr_SetString(PyExc_TypeError, "take() takes a QCPItem or a QCPPlottable");
    return nullptr;
}

// A part made in Python with a QObject parent (its plot) belongs to that parent, as in C++: the wrapper gives it up
// in the constructor, so whichever way the part is handed over, the collector does not free it. Made with no parent,
// it stays Python's.
template <typename T>
void giveToItsParent(PyObject *self)
{
    auto *object = static_cast<T *>(Shiboken::Object::cppPointer(reinterpret_cast<SbkObject *>(self), Shiboken::SbkType<T>()));
    if (object && object->parent())
        giveToCpp<T>(reinterpret_cast<SbkObject *>(self));
}

// A part a creator made for the Python caller: its wrapper keeps \a owner alive (the plot, or the rect the
// creator belongs to). A null part, a refused creation, becomes None.
template <typename T>
PyObject *createdPartToPython(T *object, PyObject *owner)
{
    return neoqcpOwnedToPython(Shiboken::SbkType<T>(), object, owner);
}

// A part handle as its object (a handle names nothing once its part is gone: None). The part's
// converter does the keep-alive and the hook.
template <typename Handle>
PyObject *neoqcpHandlePartToPython(PyTypeObject *type, const Handle &handle)
{
    if (!handle.get())
        Py_RETURN_NONE;
    dropLeftoverWrappers(handle.get());
    return Shiboken::Conversions::pointerToPython(type, handle.get());
}

// The parts of a Python sequence, as handles. Nullopt with the error set when an item is not a \a T, or when its
// wrapper is no longer valid: shiboken leaves the stored pointer of a part the event loop freed dangling, so the
// pointer is read only from a valid wrapper (RuntimeError otherwise, as for every use of a dead part).
template <typename T>
std::optional<QList<QCPHandle<T>>> handlesOf(PyObject *object, const char *notAPart)
{
    Shiboken::AutoDecRef iterator(PyObject_GetIter(object));
    if (iterator.isNull())
        return std::nullopt;
    QList<QCPHandle<T>> handles;
    while (PyObject *item = PyIter_Next(iterator.object())) {
        Shiboken::AutoDecRef part(item);
        if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<T>(), item)) {
            PyErr_SetString(PyExc_TypeError, notAPart);
            return std::nullopt;
        }
        if (item != Py_None && !Shiboken::Object::isValid(item, true))
            return std::nullopt;
        T *pointer = nullptr;
        Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<T>(), item, &pointer);
        handles.append(QCPHandle<T>(pointer));
    }
    if (PyErr_Occurred())
        return std::nullopt;
    return handles;
}

inline std::optional<QList<QCPHandle<QCPLayoutElement>>> layoutElementsOf(PyObject *object)
{
    return handlesOf<QCPLayoutElement>(object, "members must be layout elements");
}

inline std::optional<QList<QCPHandle<QCPAxis>>> axisHandlesOf(PyObject *object)
{
    return handlesOf<QCPAxis>(object, "axes must be a sequence of QCPAxis");
}

// Calls \a set with the axis handles of one or two Python sequences. False with the error set when one is no
// sequence of axes; \a set is not called then.
template <typename Set>
bool applyAxisLists(Set set, PyObject *axes)
{
    const auto handles = axisHandlesOf(axes);
    if (handles)
        set(*handles);
    return handles.has_value();
}

template <typename Set>
bool applyAxisLists(Set set, PyObject *horizontal, PyObject *vertical)
{
    const auto horizontals = axisHandlesOf(horizontal);
    const auto verticals = horizontals ? axisHandlesOf(vertical) : std::nullopt;
    if (verticals)
        set(*horizontals, *verticals);
    return verticals.has_value();
}

// The typesystem spells these defaults as literals (QCPScale.log, QCPScale.symlog): the C++ spelling names a
// static member the signature parser cannot evaluate. This keeps the two apart from drifting.
static_assert(QCPScale::kDefaultBase == 10.0 && QCPScale::kDefaultThreshold == 2.0
              && QCPScale::kDefaultLinearScale == 1.0);

#include "glue-types.h"

#endif
