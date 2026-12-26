/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                            **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
**           Author: Emanuel Eichhammer                                   **
**  Website/Contact: https://www.qcustomplot.com/                         **
**             Date: 06.11.22                                             **
**          Version: 2.1.1                                                **
****************************************************************************/

#pragma once

#include "../axis/range.h"
#include "../coords.h"
#include "../global.h"

#include <QPointer>
#include <QVector>

class QCPColorMap;

class QCP_LIB_DECL QCPColorMapData
{
public:
    QCPColorMapData(QCP::GridSize size, const QCP::Extent& range);
    QCPColorMapData(QCP::GridSize size, const QCP::Extent& range, QVector<double> cells,
                    QVector<unsigned char> alpha = {});
    QCPColorMapData(const QCPColorMapData& other);
    QCPColorMapData& operator=(const QCPColorMapData& other);

    // getters:
    [[nodiscard]] int keySize() const { return mKeySize; }

    [[nodiscard]] int valueSize() const { return mValueSize; }

    [[nodiscard]] QCPRange keyRange() const { return mKeyRange; }

    [[nodiscard]] QCPRange valueRange() const { return mValueRange; }

    [[nodiscard]] QCPRange dataBounds() const { return mDataBounds; }

    //! The cells, row by row: cell (k, v) is at v * keySize() + k. Valid until the next change.
    [[nodiscard]] const double* rawData() const { return mCells.constData(); }

    //! The alpha of the cells in the same order, or null when every cell is opaque.
    [[nodiscard]] const unsigned char* rawAlpha() const
    {
        return mAlpha.isEmpty() ? nullptr : mAlpha.constData();
    }

    [[nodiscard]] double data(QCP::Data at) const;
    [[nodiscard]] double cell(QCP::CellIndex cell) const;
    [[nodiscard]] unsigned char alpha(QCP::CellIndex cell) const;

    // setters:
    void setSize(QCP::GridSize size);
    void setKeySize(int keySize);
    void setValueSize(int valueSize);
    void setRange(const QCP::Extent& range);
    void setKeyRange(const QCPRange& keyRange);
    void setValueRange(const QCPRange& valueRange);
    void setData(QCP::Data at, double z);
    void setCell(QCP::CellIndex cell, double z);
    void setAlpha(QCP::CellIndex cell, unsigned char alpha);

    // non-property methods:
    void recalculateDataBounds();
    void clear();
    void clearAlpha();
    void fill(double z);
    void fillAlpha(unsigned char alpha);

    [[nodiscard]] bool isEmpty() const { return mCells.isEmpty(); }

    [[nodiscard]] QCP::CellIndex coordToCell(QCP::Data at) const;
    [[nodiscard]] QCP::Data cellToCoord(QCP::CellIndex cell) const;

private:
    [[nodiscard]] bool hasCell(int keyIndex, int valueIndex) const;
    [[nodiscard]] qsizetype indexOf(int keyIndex, int valueIndex) const;
    void widenDataBounds(double z);
    void dataChanged();

    int mKeySize = 0;
    int mValueSize = 0;
    QCPRange mKeyRange;
    QCPRange mValueRange;
    QVector<double> mCells;
    QVector<unsigned char> mAlpha; // empty when every cell is opaque
    QCPRange mDataBounds;

    bool mDataModified = true;
    QPointer<QCPColorMap> mOwner; // the map that draws this data, null when none does

    friend class QCPColorMap;
};
