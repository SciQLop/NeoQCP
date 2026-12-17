// Native glue for Python axis ticker hooks: validated return conversions and a per-generate
// failure state so a bad hook in one frame gives empty ticks/labels and one report.
#ifndef NEOQCP_BINDINGS_GLUE_TICKERS_H
#define NEOQCP_BINDINGS_GLUE_TICKERS_H

#include <qcustomplot.h>
#include <shiboken.h>
#include <QString>
#include <QList>
#include <climits>
#include <cmath>
#include "glue.h"

// Tickers run on the GUI thread only (the hook is called by QCPAxis::setupTickVectors during
// replot/layout), so a plain static flag is safe; it is also why it is not thread_local.
inline bool& tickerFrameFailed()
{
    static bool failed = false;
    return failed;
}

// Reuse the 100000 ceiling qcp::minuteHourSubTickCount uses for tick steps
// (src/axis/axisticker-utils.h). It also keeps tick/sub-tick vector allocation bounded.
inline constexpr int kMaxTickerCount = 100000;

inline void tickerSetTypeError(const char* hook, const char* expected)
{
    tickerFrameFailed() = true;
    PyErr_Clear();
    PyErr_Format(PyExc_TypeError, "QCPAxisTicker.%s must return %s", hook, expected);
}

inline void tickerSetValueError(const char* hook, const char* what)
{
    tickerFrameFailed() = true;
    PyErr_Clear();
    PyErr_Format(PyExc_ValueError, "QCPAxisTicker.%s must be %s", hook, what);
}

inline bool tickerIsStringObject(PyObject* object)
{
    return PyUnicode_Check(object) || PyBytes_Check(object);
}

inline double tickerFallbackDouble()
{
    tickerFrameFailed() = true;
    return qQNaN();
}

inline int tickerFallbackInt()
{
    tickerFrameFailed() = true;
    return 0;
}

inline QString tickerFallbackString()
{
    tickerFrameFailed() = true;
    return QString();
}

inline QList<double> tickerFallbackDoubles()
{
    tickerFrameFailed() = true;
    return {};
}

inline QList<QString> tickerFallbackStrings()
{
    tickerFrameFailed() = true;
    return {};
}

inline double tickerTickStepFromPython(PyObject* object, const QCPRange& range)
{
    if (!object || tickerIsStringObject(object)) {
        tickerSetTypeError("getTickStep", "a number");
        return qQNaN();
    }
    PyObject* number = PyNumber_Float(object);
    if (!number) {
        tickerSetTypeError("getTickStep", "a number");
        return qQNaN();
    }
    Shiboken::AutoDecRef held(number);
    const double value = PyFloat_AsDouble(number);
    if (value == -1.0 && PyErr_Occurred()) {
        tickerSetTypeError("getTickStep", "a number");
        return qQNaN();
    }
    if (!std::isfinite(value) || value <= 0.0 || value > QCPRange::maxRange) {
        tickerSetValueError("getTickStep", "a finite positive number");
        return qQNaN();
    }
    const double span = range.size();
    if (std::isfinite(span) && span > 0.0) {
        const double count = span / value;
        if (!std::isfinite(count) || count > kMaxTickerCount) {
            tickerSetValueError("getTickStep", "a step that does not produce too many ticks");
            return qQNaN();
        }
    }
    return value;
}

inline int tickerSubTickCountFromPython(PyObject* object)
{
    if (!object || tickerIsStringObject(object)) {
        tickerSetTypeError("getSubTickCount", "an integer");
        return 0;
    }
    PyObject* index = PyNumber_Index(object);
    if (!index) {
        tickerSetTypeError("getSubTickCount", "an integer");
        return 0;
    }
    Shiboken::AutoDecRef held(index);
    const long long value = PyLong_AsLongLong(index);
    if (value == -1 && PyErr_Occurred()) {
        tickerSetTypeError("getSubTickCount", "an integer");
        return 0;
    }
    if (value < 0 || value > kMaxTickerCount) {
        tickerSetValueError("getSubTickCount", "between 0 and 100000");
        return 0;
    }
    return static_cast<int>(value);
}

inline QString tickerStringFromPython(PyObject* object, const char* hook)
{
    if (!object || !PyUnicode_Check(object)) {
        tickerSetTypeError(hook, "a string");
        return QString();
    }
    Py_ssize_t length = 0;
    const char* data = PyUnicode_AsUTF8AndSize(object, &length);
    if (!data) {
        tickerSetTypeError(hook, "a string");
        return QString();
    }
    return QString::fromUtf8(data, static_cast<int>(length));
}

inline QList<double> tickerDoublesFromPython(PyObject* object, const char* hook)
{
    if (!object || tickerIsStringObject(object)) {
        tickerSetTypeError(hook, "a sequence of numbers");
        return {};
    }
    const Py_ssize_t count = PySequence_Size(object);
    if (count < 0) {
        tickerSetTypeError(hook, "a sequence of numbers");
        return {};
    }
    QList<double> result;
    result.reserve(static_cast<int>(count));
    for (Py_ssize_t i = 0; i < count; ++i) {
        Shiboken::AutoDecRef item(PySequence_GetItem(object, i));
        if (item.isNull() || tickerIsStringObject(item.object())) {
            tickerSetTypeError(hook, "a sequence of numbers");
            return {};
        }
        PyObject* number = PyNumber_Float(item.object());
        if (!number) {
            tickerSetTypeError(hook, "a sequence of numbers");
            return {};
        }
        Shiboken::AutoDecRef held(number);
        const double value = PyFloat_AsDouble(number);
        if (value == -1.0 && PyErr_Occurred()) {
            tickerSetTypeError(hook, "a sequence of numbers");
            return {};
        }
        result.append(value);
    }
    return result;
}

inline QList<QString> tickerStringsFromPython(PyObject* object, const char* hook)
{
    if (!object || tickerIsStringObject(object)) {
        tickerSetTypeError(hook, "a sequence of strings");
        return {};
    }
    const Py_ssize_t count = PySequence_Size(object);
    if (count < 0) {
        tickerSetTypeError(hook, "a sequence of strings");
        return {};
    }
    QList<QString> result;
    result.reserve(static_cast<int>(count));
    for (Py_ssize_t i = 0; i < count; ++i) {
        Shiboken::AutoDecRef item(PySequence_GetItem(object, i));
        if (item.isNull() || !PyUnicode_Check(item.object())) {
            tickerSetTypeError(hook, "a sequence of strings");
            return {};
        }
        Py_ssize_t length = 0;
        const char* data = PyUnicode_AsUTF8AndSize(item.object(), &length);
        if (!data) {
            tickerSetTypeError(hook, "a sequence of strings");
            return {};
        }
        result.append(QString::fromUtf8(data, static_cast<int>(length)));
    }
    return result;
}

inline PyObject* tickerDoubleToPython(double value) { return PyFloat_FromDouble(value); }

inline PyObject* tickerIntToPython(int value) { return PyLong_FromLong(value); }

inline PyObject* tickerStringToPython(const QString& value)
{
    const QByteArray utf8 = value.toUtf8();
    return PyUnicode_FromStringAndSize(utf8.constData(), utf8.size());
}

inline PyObject* tickerDoublesToPython(const QList<double>& values)
{
    PyObject* list = PyList_New(values.size());
    if (!list)
        return nullptr;
    for (int i = 0; i < values.size(); ++i) {
        PyObject* item = PyFloat_FromDouble(values.at(i));
        if (!item) {
            Py_DECREF(list);
            return nullptr;
        }
        PyList_SetItem(list, i, item);
    }
    return list;
}

inline PyObject* tickerStringsToPython(const QList<QString>& values)
{
    PyObject* list = PyList_New(values.size());
    if (!list)
        return nullptr;
    for (int i = 0; i < values.size(); ++i) {
        PyObject* item = tickerStringToPython(values.at(i));
        if (!item) {
            Py_DECREF(list);
            return nullptr;
        }
        PyList_SetItem(list, i, item);
    }
    return list;
}

// One generate() frame: saves the outer frame state (for a nested replot from a hook), resets the
// failure flag, and clears every output vector the frame produced when any hook failed.
struct TickerGenerateGuard
{
    TickerGenerateGuard(QList<double>& ticks, QList<double>* subTicks, QList<QString>* tickLabels)
        : mTicks(ticks)
        , mSubTicks(subTicks)
        , mTickLabels(tickLabels)
        , mPreviousFailed(tickerFrameFailed())
    {
        tickerFrameFailed() = false;
    }
    ~TickerGenerateGuard()
    {
        if (tickerFrameFailed()) {
            mTicks.clear();
            if (mSubTicks)
                mSubTicks->clear();
            if (mTickLabels)
                mTickLabels->clear();
        }
        tickerFrameFailed() = mPreviousFailed;
    }
    QList<double>& mTicks;
    QList<double>* mSubTicks;
    QList<QString>* mTickLabels;
    bool mPreviousFailed;
};

// The base generate call, wrapped by the C++ ticker wrapper. A Python subclass method named
// generate is never called: generate is not a Python override point (out-parameters).
inline void tickerGenerateBase(QCPAxisTicker* ticker, const QCPRange& range, const QLocale& locale,
                               QChar formatChar, int precision, QList<double>& ticks,
                               QList<double>* subTicks, QList<QString>* tickLabels)
{
    TickerGenerateGuard guard(ticks, subTicks, tickLabels);
    ticker->QCPAxisTicker::generate(range, locale, formatChar, precision, ticks, subTicks, tickLabels);
}

#endif
