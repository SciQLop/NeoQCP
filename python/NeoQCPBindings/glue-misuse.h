// Native glue for the misuse handler: while the module is loaded, every qcp::reportMisuse becomes a
// warning of the Python class NeoQCP.MisuseWarning. It is included by the module wrapper only; it
// is not part of the header the generator parses.
#ifndef NEOQCP_BINDINGS_GLUE_MISUSE_H
#define NEOQCP_BINDINGS_GLUE_MISUSE_H

#include "misuse.h"
#include <shiboken.h>

// The class the handler warns with, set once by installMisuseHandler when the package is imported.
inline PyObject *&misuseWarningClass()
{
    static PyObject *warningClass = nullptr;
    return warningClass;
}

// Runs on the thread that made the report, which may not hold the GIL. Under a warnings filter that
// makes the warning an error, the error stays set: shiboken raises it when the bound call returns, and
// the library has already refused the call. A second report in the same call finds that error set and
// is dropped, since the first one stands.
inline void warnMisuse(const char *where, const char *what)
{
    if (!Py_IsInitialized() || !misuseWarningClass())
        return;
    Shiboken::GilState gil;
    if (PyErr_Occurred())
        return;
    PyErr_WarnFormat(misuseWarningClass(), 1, "%s: %s", where, what);
}

inline void installMisuseHandler(PyObject *warningClass)
{
    Py_XINCREF(warningClass);
    misuseWarningClass() = warningClass;
    qcp::setMisuseHandler(warnMisuse);
}

#endif
