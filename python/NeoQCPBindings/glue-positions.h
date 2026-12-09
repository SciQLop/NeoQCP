// The position forms of an item call, and the items that take positions.
// Included by bindings.h, after glue-buffers.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_POSITIONS_H
#define NEOQCP_BINDINGS_GLUE_POSITIONS_H

#include <shiboken.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

// The C++ type name each position form converts under (its shiboken converter).
inline const char* positionTypeName(const QCP::Data&) { return "QCP::Data"; }
inline const char* positionTypeName(const QCP::AxisRatio&) { return "QCP::AxisRatio"; }
inline const char* positionTypeName(const QCP::Pixels&) { return "QCP::Pixels"; }
inline const char* positionTypeName(const QCP::AnchorOffset&) { return "QCP::AnchorOffset"; }
inline const char* positionTypeName(const QCP::DataOffset&) { return "QCP::DataOffset"; }
inline const char* positionTypeName(const QCP::DataXRatioY&) { return "QCP::DataXRatioY"; }
inline const char* positionTypeName(const QCP::RatioXDataY&) { return "QCP::RatioXDataY"; }

// Sets \a position to the Python object as \a Point when the object is one, and reports whether it was.
template <typename Point>
bool pointFromPython(PyObject* object, QCP::Position& position)
{
    SbkConverter* converter = Shiboken::Conversions::getConverter(positionTypeName(Point {}));
    if (!converter || !Shiboken::Conversions::isPythonToCppConvertible(converter, object))
        return false;
    Point point;
    Shiboken::Conversions::pythonToCppCopy(converter, object, &point);
    position = point;
    return true;
}

// A copy of the value a Python object holds, when the object is a \a typeName (a value type of the typesystem).
// Another object is a TypeError, and false is returned.
template <typename Value>
bool copyValueFromPython(const char* typeName, PyObject* object, Value& value)
{
    SbkConverter* converter = Shiboken::Conversions::getConverter(typeName);
    if (converter && Shiboken::Conversions::isPythonToCppConvertible(converter, object)) {
        Shiboken::Conversions::pythonToCppCopy(converter, object, &value);
        return true;
    }
    PyErr_Format(PyExc_TypeError, "expected a %s", typeName);
    return false;
}

// The capabilities a constructor call names: None or nothing is \a fallback (the C++ default), a QCP.Capability or an
// OR of them is itself. False with the error set when it is anything else.
inline bool capabilitiesArgument(PyObject* object, QCP::Capabilities fallback, QCP::Capabilities& capabilities)
{
    if (!object || object == Py_None) {
        capabilities = fallback;
        return true;
    }
    return copyValueFromPython("QCP::Capabilities", object, capabilities);
}

// The position a Python object names: any of the seven QCP.Position forms. Another object is a TypeError, and
// false is returned.
inline bool positionFromPython(PyObject* object, QCP::Position& position)
{
    if (pointFromPython<QCP::Data>(object, position) || pointFromPython<QCP::AxisRatio>(object, position)
        || pointFromPython<QCP::Pixels>(object, position) || pointFromPython<QCP::AnchorOffset>(object, position)
        || pointFromPython<QCP::DataOffset>(object, position) || pointFromPython<QCP::DataXRatioY>(object, position)
        || pointFromPython<QCP::RatioXDataY>(object, position))
        return true;
    PyErr_SetString(PyExc_TypeError, "a position must be a QCP.Data, QCP.AxisRatio, QCP.Pixels, QCP.AnchorOffset, "
                                     "QCP.DataOffset, QCP.DataXRatioY or QCP.RatioXDataY");
    return false;
}

// What \a make gives for the positions the Python objects name, one per object, in order. Nullopt with the error
// set when an object is not a position, or when \a make set an error (it parses the other arguments, so a bad
// position is reported before a bad pen). The creators of the position-taking items all go through it.
template <typename Make, typename... Objects>
auto itemAtPositions(Make make, Objects... objects)
{
    using Positions = std::array<QCP::Position, sizeof...(Objects)>;
    using Item = decltype(std::apply(make, std::declval<Positions>()));
    Positions positions;
    std::size_t next = 0;
    if (!(positionFromPython(objects, positions[next++]) && ...))
        return std::optional<Item>();
    const Item item = std::apply(make, positions);
    return PyErr_Occurred() ? std::optional<Item>() : std::optional<Item>(item);
}

// The Python object of a position, in the form it is held.
inline PyObject* positionToPython(const QCP::Position& position)
{
    return std::visit(
        [](const auto& form) {
            return Shiboken::Conversions::copyToPython(Shiboken::Conversions::getConverter(positionTypeName(form)), &form);
        },
        position);
}

#endif
