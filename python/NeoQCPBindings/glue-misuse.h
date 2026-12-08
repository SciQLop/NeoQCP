// Native glue for the misuse handler: while the module is loaded, every qcp::reportMisuse becomes a
// warning of the Python class NeoQCP.MisuseWarning. It is included by the module wrapper only; it
// is not part of the header the generator parses.
#ifndef NEOQCP_BINDINGS_GLUE_MISUSE_H
#define NEOQCP_BINDINGS_GLUE_MISUSE_H

#include "misuse.h"
#include <shiboken.h>
#include <atomic>

// The class the handler warns with, set once by installMisuseHandler when the package is imported.
inline PyObject *&misuseWarningClass()
{
    static PyObject *warningClass = nullptr;
    return warningClass;
}

// Set by stopMisuseWarnings, which the package registers with atexit. Py_IsFinalizing is not in the
// limited API before 3.13 and the abi3 floor is 3.12, so the guard is this flag: atexit runs before
// finalization starts, and from then on no report takes the GIL. A report dropped here is one the
// interpreter is too far gone to show.
inline std::atomic<bool> &misuseWarningsStopped()
{
    static std::atomic<bool> stopped { false };
    return stopped;
}

// Runs on the thread that made the report, which may not hold the GIL. The warning is raised as a
// Python exception only if a warnings filter makes it an error; that exception is reported through
// sys.unraisablehook at once and cleared, so no error is ever left set for later code. A report made
// while Python already holds an error is dropped: the warning cannot run with an error set.
inline void warnMisuse(const char *where, const char *what)
{
    if (misuseWarningsStopped().load() || !Py_IsInitialized() || !misuseWarningClass())
        return;
    Shiboken::GilState gil;
    if (PyErr_Occurred())
        return;
    if (PyErr_WarnFormat(misuseWarningClass(), 1, "%s: %s", where, what) < 0)
        PyErr_WriteUnraisable(nullptr);
}

inline void installMisuseHandler(PyObject *warningClass)
{
    Py_XINCREF(warningClass);
    misuseWarningClass() = warningClass;
    qcp::setMisuseHandler(warnMisuse);
}

inline void stopMisuseWarnings()
{
    misuseWarningsStopped() = true;
}

// A debug build (no QT_NO_DEBUG) aborts on misuse unless a handler is installed.
inline bool isDebugBuild()
{
#ifdef QT_NO_DEBUG
    return false;
#else
    return true;
#endif
}

#endif
