/***************************************************************************
**                                                                        **
**  NeoQCP                                                                **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
****************************************************************************/

#pragma once

#include "../axis/range.h"
#include "../global.h"

/*! \class QCPGraphData
  \brief Holds the data of one single (key, value) data point, e.g. for QCPPolarGraph.

  The stored data is:
  \li \a key: coordinate on the key axis of this data point (this is the \a mainKey and the \a
  sortKey)
  \li \a value: coordinate on the value axis of this data point (this is the \a mainValue)

  \see qcp::RowOfNumbers
*/
class QCP_LIB_DECL QCPGraphData
{
public:
    QCPGraphData() : key(0), value(0) { }
    QCPGraphData(double key, double value) : key(key), value(value) { }

    [[nodiscard]] inline double sortKey() const { return key; }

    inline static QCPGraphData fromSortKey(double sortKey) { return QCPGraphData(sortKey, 0); }

    [[nodiscard]] inline static bool sortKeyIsMainKey() { return true; }

    [[nodiscard]] inline double mainKey() const { return key; }

    [[nodiscard]] inline double mainValue() const { return value; }

    [[nodiscard]] inline QCPRange valueRange() const { return QCPRange(value, value); }

    double key, value;
};

Q_DECLARE_TYPEINFO(QCPGraphData, Q_PRIMITIVE_TYPE);

/* start documentation of inline functions */

/*! \fn double QCPGraphData::sortKey() const

  Returns the \a key member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn static QCPGraphData QCPGraphData::fromSortKey(double sortKey)

  Returns a data point with the specified \a sortKey. All other members are set to zero.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn static static bool QCPGraphData::sortKeyIsMainKey()

  Since the member \a key is both the data point key coordinate and the data ordering parameter,
  this method returns true.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn double QCPGraphData::mainKey() const

  Returns the \a key member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn double QCPGraphData::mainValue() const

  Returns the \a value member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn QCPRange QCPGraphData::valueRange() const

  Returns a QCPRange with both lower and upper boundary set to \a value of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/* end documentation of inline functions */
