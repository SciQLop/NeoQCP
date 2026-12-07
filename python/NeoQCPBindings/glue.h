// Native glue for the typesystem. Each @snippet below is injected into the wrappers that
// return an object the plot owns (see typesystem.xml); nothing else converts such an object.

// @snippet owned-to-python
// Converts an object the plot owns to its Python wrapper; a null object becomes None.
// The wrapper keeps \a owner alive, so the plot outlives any rect taken from it. The wrapper
// is invalidated when the C++ object is destroyed, so using it afterwards raises RuntimeError
// instead of touching freed memory.
template <typename T>
PyObject *neoqcpOwnedToPython(PyTypeObject *type, T *object, PyObject *owner)
{
    if (!object)
        Py_RETURN_NONE;
    PyObject *wrapper = Shiboken::Conversions::pointerToPython(type, object);
    if (!wrapper)
        return nullptr;
    Shiboken::Object::keepReference(reinterpret_cast<SbkObject *>(wrapper), "owner", owner);
    // A weak reference: the wrapper may die before the object does, and then nothing is invalidated.
    PyObject *weak = PyWeakref_NewRef(wrapper, nullptr);
    QObject::connect(object, &QObject::destroyed, [weak] {
        Shiboken::GilState gil;
        PyObject *alive = PyWeakref_GetObject(weak);
        if (alive && alive != Py_None)
            Shiboken::Object::invalidate(reinterpret_cast<SbkObject *>(alive));
        Py_DECREF(weak);
    });
    return wrapper;
}
// @snippet owned-to-python
