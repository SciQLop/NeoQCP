// Native glue for the misuse handler: while the module is loaded, every qcp::reportMisuse becomes a
// warning of the Python class NeoQCP.MisuseWarning. It is included by the module wrapper only; it
// is not part of the header the generator parses.
#ifndef NEOQCP_BINDINGS_GLUE_MISUSE_H
#define NEOQCP_BINDINGS_GLUE_MISUSE_H

#include "misuse.h"
#include "glue-renderer.h"
#include <axis/labelrenderer.h>
#include <shiboken.h>
#include <atomic>

// The class the handler warns with, set once by installMisuseHandler when the package is imported.
inline PyObject *&misuseWarningClass()
{
    static PyObject *warningClass = nullptr;
    return warningClass;
}


// Runs on the thread that made the report, which may not hold the GIL. The warning is raised as a
// Python exception only if a warnings filter makes it an error; that exception is reported through
// sys.unraisablehook at once and cleared, so no error is ever left set for later code. A report made
// while Python already holds an error is made anyway: the warning cannot run with an error set, so that
// error is taken away for the report and put back after it. Both reach the user.
inline void warnMisuse(const char *where, const char *what)
{
    const WorkerCall call;
    if (pythonIsGone() || !misuseWarningClass())
        return;
    Shiboken::GilState gil;
    PyObject *pending = PyErr_GetRaisedException();
    if (PyErr_WarnFormat(misuseWarningClass(), 1, "%s: %s", where, what) < 0)
        PyErr_WriteUnraisable(nullptr);
    PyErr_SetRaisedException(pending);
}

inline void installMisuseHandler(PyObject *warningClass)
{
    Py_XINCREF(warningClass);
    misuseWarningClass() = warningClass;
    qcp::setMisuseHandler(warnMisuse);
}

inline void stopPythonWork()
{
    resetDefaultLabelRendererIfPythonHeld();
    interpreterStopping() = true;
    waitForWorkerCalls();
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
