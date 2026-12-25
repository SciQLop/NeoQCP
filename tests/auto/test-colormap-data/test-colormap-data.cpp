#include "test-colormap-data.h"

#include <functional>

namespace
{
int gMisuses = 0;

struct CountMisuses
{
    CountMisuses()
    {
        gMisuses = 0;
        qcp::setMisuseHandler([](const char*, const char*) { ++gMisuses; });
    }
    ~CountMisuses() { qcp::setMisuseHandler(nullptr); }
};

//! 3 x 2 cells holding 1 to 6, with an alpha of 100.
QCPColorMapData sixCells()
{
    QCPColorMapData cells(3, 2, QCPRange(0, 2), QCPRange(0, 1), { 1, 2, 3, 4, 5, 6 });
    cells.fillAlpha(100);
    return cells;
}

bool isSixCells(const QCPColorMapData& cells)
{
    if (cells.keySize() != 3 || cells.valueSize() != 2 || cells.keyRange() != QCPRange(0, 2)
        || cells.valueRange() != QCPRange(0, 1) || cells.dataBounds() != QCPRange(1, 6))
        return false;
    for (int value = 0; value < 2; ++value)
        for (int key = 0; key < 3; ++key)
            if (cells.cell(key, value) != value * 3 + key + 1 || cells.alpha(key, value) != 100)
                return false;
    return true;
}

using Edit = void (*)(QCPColorMapData&);
}
Q_DECLARE_METATYPE(Edit)

void TestColorMapData::aCopySharesItsCells()
{
    const QCPColorMapData original = sixCells();
    const QCPColorMapData copy = original;
    QVERIFY(isSixCells(copy));
    QCOMPARE(copy.rawData(), original.rawData());
    QCOMPARE(copy.rawAlpha(), original.rawAlpha());

    QCPColorMapData assigned(1, 1, QCPRange(), QCPRange());
    assigned = original;
    QVERIFY(isSixCells(assigned));
    QCOMPARE(assigned.rawData(), original.rawData());
}

void TestColorMapData::anEditOfACopyLeavesTheOriginal_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::newRow("setCell") << Edit([](QCPColorMapData& cells) { cells.setCell(1, 1, 50); });
    QTest::newRow("setData") << Edit([](QCPColorMapData& cells) { cells.setData(1, 1, 50); });
    QTest::newRow("fill") << Edit([](QCPColorMapData& cells) { cells.fill(50); });
    QTest::newRow("clear") << Edit([](QCPColorMapData& cells) { cells.clear(); });
    QTest::newRow("setSize") << Edit([](QCPColorMapData& cells) { cells.setSize(4, 4); });
    QTest::newRow("setRange")
        << Edit([](QCPColorMapData& cells) { cells.setRange(QCPRange(5, 6), QCPRange(7, 8)); });
    QTest::newRow("setAlpha") << Edit([](QCPColorMapData& cells) { cells.setAlpha(1, 1, 7); });
    QTest::newRow("fillAlpha") << Edit([](QCPColorMapData& cells) { cells.fillAlpha(7); });
    QTest::newRow("clearAlpha") << Edit([](QCPColorMapData& cells) { cells.clearAlpha(); });
}

void TestColorMapData::anEditOfACopyLeavesTheOriginal()
{
    QFETCH(Edit, edit);
    const QCPColorMapData original = sixCells();
    QCPColorMapData copy = original;
    edit(copy);
    QVERIFY(isSixCells(original));
    QVERIFY(!isSixCells(copy));
}

void TestColorMapData::anEditOfTheOriginalLeavesTheCopy()
{
    QCPColorMapData original = sixCells();
    const QCPColorMapData copy = original;
    original.setCell(0, 0, -9);
    original.setAlpha(0, 0, 3);
    QVERIFY(isSixCells(copy));
    QCOMPARE(original.cell(0, 0), -9.0);
    QCOMPARE(original.alpha(0, 0), static_cast<unsigned char>(3));
}

void TestColorMapData::readingDoesNotCopyTheCells()
{
    QCPColorMapData original = sixCells();
    const QCPColorMapData copy = original;
    QCOMPARE(original.cell(2, 1), 6.0);
    QCOMPARE(original.data(2, 1), 6.0);
    QCOMPARE(original.alpha(2, 1), static_cast<unsigned char>(100));
    original.recalculateDataBounds();
    QCOMPARE(original.rawData(), copy.rawData());
    QCOMPARE(original.rawAlpha(), copy.rawAlpha());
}

void TestColorMapData::aCopyRepaintsNoMap()
{
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    map->setData(sixCells());
    plot.replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!plot.isRepaintQueued());

    QCPColorMapData copy = *map->data().get();
    copy.setCell(0, 0, 50);
    QVERIFY(!plot.isRepaintQueued());
    QCOMPARE(map->data()->cell(0, 0), 1.0);
}

void TestColorMapData::assigningToTheCellsOfAMapRepaintsIt()
{
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    plot.replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!plot.isRepaintQueued());

    *map->data().get() = sixCells();
    QVERIFY(plot.isRepaintQueued());
    plot.replot(QCustomPlot::rpImmediateRefresh);
    map->data()->setCell(0, 0, 50);
    QVERIFY(plot.isRepaintQueued()); // the assigned cells still belong to the map
}

void TestColorMapData::cellsGivenToTheConstructorAreTheGrid()
{
    const CountMisuses misuses;
    const QVector<double> numbers { 1, 2, 3, 4, std::nan(""), 6 };
    const QCPColorMapData cells(3, 2, QCPRange(0, 2), QCPRange(0, 1), numbers);
    QCOMPARE(cells.rawData(), numbers.constData());
    QCOMPARE(cells.cell(2, 0), 3.0);
    QCOMPARE(cells.cell(0, 1), 4.0);
    QCOMPARE(cells.dataBounds(), QCPRange(1, 6));
    QVERIFY(!cells.rawAlpha());
    QCOMPARE(gMisuses, 0);
}

void TestColorMapData::aWrongNumberOfCellsIsAMisuse()
{
    const CountMisuses misuses;
    const QCPColorMapData cells(3, 2, QCPRange(0, 2), QCPRange(0, 1), { 1, 2, 3 });
    QCOMPARE(gMisuses, 1);
    QVERIFY(cells.isEmpty());
    QCOMPARE(cells.keySize(), 0);
    QCOMPARE(cells.cell(0, 0), 0.0);
}

void TestColorMapData::aNegativeSizeIsEmpty()
{
    const CountMisuses misuses;
    QCPColorMapData cells(2, 2, QCPRange(0, 1), QCPRange(0, 1));
    cells.setSize(-3, -4);
    QCOMPARE(gMisuses, 1);
    QVERIFY(cells.isEmpty());
    QCOMPARE(cells.keySize(), 0);
}

void TestColorMapData::theHandleHasEveryCallOfTheCells()
{
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    map->setData(sixCells());
    QCPColorMapDataOps cells = map->data();
    cells.fillAlpha(9);
    QCOMPARE(cells.alpha(2, 1), static_cast<unsigned char>(9));
    cells.clearAlpha();
    QCOMPARE(cells.alpha(2, 1), static_cast<unsigned char>(255));

    int keyIndex = -1, valueIndex = -1;
    cells.coordToCell(2, 1, &keyIndex, &valueIndex);
    QCOMPARE(keyIndex, 2);
    QCOMPARE(valueIndex, 1);
    double key = -1, value = -1;
    cells.cellToCoord(1, 1, &key, &value);
    QCOMPARE(key, 1.0);
    QCOMPARE(value, 1.0);
}
