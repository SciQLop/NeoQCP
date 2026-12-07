// Native glue for the typesystem. Each @snippet below is injected into the wrappers that
// return an object the plot owns (see typesystem.xml); nothing else converts such an object.

// @snippet owned-to-python
// Watches \a object once, whichever wrapper exists. The flag is a dynamic property, so
// wrappers made by other paths (findChildren, signals) are covered too. When the C++ object
// dies, the live wrapper, if any, is invalidated, so using it raises RuntimeError.
template <typename T>
void invalidateOnDestroy(T *object)
{
    constexpr const char *watchedFlag = "neoqcpWatched";
    if (object->property(watchedFlag).isValid())
        return;
    object->setProperty(watchedFlag, true);
    QObject::connect(object, &QObject::destroyed, [key = static_cast<const void *>(object)] {
        Shiboken::GilState gil;
        if (SbkObject *wrapper = Shiboken::BindingManager::instance().retrieveWrapper(key))
            Shiboken::Object::setValidCpp(wrapper, false);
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
// @snippet owned-to-python
