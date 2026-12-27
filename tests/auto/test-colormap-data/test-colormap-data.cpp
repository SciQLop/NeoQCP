#include "test-colormap-data.h"

#include <functional>
#include <type_traits>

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
    QCPColorMapData cells(QCP::GridSize { 3, 2 }, QCP::Extent { QCPRange(0, 2), QCPRange(0, 1) }, { 1, 2, 3, 4, 5, 6 });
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
            if (cells.cell(QCP::CellIndex { key, value }) != value * 3 + key + 1 || cells.alpha(QCP::CellIndex { key, value }) != 100)
                return false;
    return true;
}

using Edit = void (*)(QCPColorMapData&);

template <typename Rect>
concept TakesAxisPair = requires(Rect& rect, QCPHandle<QCPAxis> axis)
{
    rect.setRangeDragAxes(axis, axis);
    rect.setRangeZoomAxes(axis, axis);
};

template <typename Rect>
concept TakesTwoZoomFactors = requires(Rect& rect)
{
    rect.setRangeZoomFactor(1.0, 2.0);
};
}
Q_DECLARE_METATYPE(Edit)

void TestColorMapData::aCopySharesItsCells()
{
    const QCPColorMapData original = sixCells();
    const QCPColorMapData copy = original;
    QVERIFY(isSixCells(copy));
    QCOMPARE(copy.rawData(), original.rawData());
    QCOMPARE(copy.rawAlpha(), original.rawAlpha());

    QCPColorMapData assigned(QCP::GridSize { 1, 1 }, QCP::Extent { QCPRange(), QCPRange() });
    assigned = original;
    QVERIFY(isSixCells(assigned));
    QCOMPARE(assigned.rawData(), original.rawData());
}

void TestColorMapData::anEditOfACopyLeavesTheOriginal_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::newRow("setCell") << Edit([](QCPColorMapData& cells) { cells.setCell(QCP::CellIndex { 1, 1 }, 50); });
    QTest::newRow("setData") << Edit([](QCPColorMapData& cells) { cells.setData(QCP::Data { 1, 1 }, 50); });
    QTest::newRow("fill") << Edit([](QCPColorMapData& cells) { cells.fill(50); });
    QTest::newRow("clear") << Edit([](QCPColorMapData& cells) { cells.clear(); });
    QTest::newRow("setSize") << Edit([](QCPColorMapData& cells) { cells.setSize(QCP::GridSize { 4, 4 }); });
    QTest::newRow("setRange")
        << Edit([](QCPColorMapData& cells) { cells.setRange(QCP::Extent { QCPRange(5, 6), QCPRange(7, 8) }); });
    QTest::newRow("setAlpha") << Edit([](QCPColorMapData& cells) { cells.setAlpha(QCP::CellIndex { 1, 1 }, 7); });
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
    original.setCell(QCP::CellIndex { 0, 0 }, -9);
    original.setAlpha(QCP::CellIndex { 0, 0 }, 3);
    QVERIFY(isSixCells(copy));
    QCOMPARE(original.cell(QCP::CellIndex { 0, 0 }), -9.0);
    QCOMPARE(original.alpha(QCP::CellIndex { 0, 0 }), static_cast<unsigned char>(3));
}

void TestColorMapData::readingDoesNotCopyTheCells()
{
    QCPColorMapData original = sixCells();
    const QCPColorMapData copy = original;
    QCOMPARE(original.cell(QCP::CellIndex { 2, 1 }), 6.0);
    QCOMPARE(original.data(QCP::Data { 2, 1 }), 6.0);
    QCOMPARE(original.alpha(QCP::CellIndex { 2, 1 }), static_cast<unsigned char>(100));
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
    copy.setCell(QCP::CellIndex { 0, 0 }, 50);
    QVERIFY(!plot.isRepaintQueued());
    QCOMPARE(map->data()->cell(QCP::CellIndex { 0, 0 }), 1.0);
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
    map->data()->setCell(QCP::CellIndex { 0, 0 }, 50);
    QVERIFY(plot.isRepaintQueued()); // the assigned cells still belong to the map
}

void TestColorMapData::cellsGivenToTheConstructorAreTheGrid()
{
    const CountMisuses misuses;
    QVector<double> numbers { 1, 2, 3, 4, std::nan(""), 6 };
    const double* const moved = numbers.constData();
    const QCPColorMapData cells(QCP::GridSize { 3, 2 }, QCP::Extent { QCPRange(0, 2), QCPRange(0, 1) }, std::move(numbers));
    QCOMPARE(cells.rawData(), moved);
    QCOMPARE(cells.cell(QCP::CellIndex { 2, 0 }), 3.0);
    QCOMPARE(cells.cell(QCP::CellIndex { 0, 1 }), 4.0);
    QCOMPARE(cells.dataBounds(), QCPRange(1, 6));
    QVERIFY(!cells.rawAlpha());
    QCOMPARE(gMisuses, 0);
}

void TestColorMapData::aWrongNumberOfCellsIsAMisuse()
{
    const CountMisuses misuses;
    const QCPColorMapData cells(QCP::GridSize { 3, 2 }, QCP::Extent { QCPRange(0, 2), QCPRange(0, 1) }, { 1, 2, 3 });
    QCOMPARE(gMisuses, 1);
    QVERIFY(cells.isEmpty());
    QCOMPARE(cells.keySize(), 0);
    QCOMPARE(cells.cell(QCP::CellIndex { 0, 0 }), 0.0);
}

void TestColorMapData::aNegativeSizeIsEmpty()
{
    const CountMisuses misuses;
    QCPColorMapData cells(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
    cells.setSize(QCP::GridSize { -3, -4 });
    QCOMPARE(gMisuses, 1);
    QVERIFY(cells.isEmpty());
    QCOMPARE(cells.keySize(), 0);
}

void TestColorMapData::coordToCellAnswersTheNearestCell()
{
    QCPColorMapData cells(QCP::GridSize { 5, 3 }, QCP::Extent { QCPRange(0, 4), QCPRange(0, 2) });
    QCOMPARE(cells.coordToCell(QCP::Data { 1.4, 0.6 }), (QCP::CellIndex { 1, 1 }));
    QCOMPARE(cells.coordToCell(QCP::Data { -0.4, -0.4 }), (QCP::CellIndex { 0, 0 }));
    QCOMPARE(cells.coordToCell(QCP::Data { -0.6, -0.6 }), (QCP::CellIndex { -1, -1 }));
    QCOMPARE(cells.coordToCell(QCP::Data { 4.4, 2.6 }), (QCP::CellIndex { 4, 3 }));
    cells.fill(7);
    QCOMPARE(cells.data(QCP::Data { -0.6, 0 }), 0.0); // outside: no cell to read
    cells.setData(QCP::Data { -0.6, 0 }, 9);
    QCOMPARE(cells.cell(QCP::CellIndex { 0, 0 }), 7.0);
}

void TestColorMapData::coordToCellAnswersNoCellForNoPlace_data()
{
    QTest::addColumn<QCPRange>("keyRange");
    QTest::addColumn<double>("key");
    QTest::newRow("not a number") << QCPRange(0, 4) << qQNaN();
    QTest::newRow("infinite") << QCPRange(0, 4) << qInf();
    QTest::newRow("minus infinity") << QCPRange(0, 4) << -qInf();
    QTest::newRow("more cells than an integer counts") << QCPRange(0, 4) << 1e300;
    QTest::newRow("empty range") << QCPRange(2, 2) << 2.0;
}

void TestColorMapData::coordToCellAnswersNoCellForNoPlace()
{
    QFETCH(QCPRange, keyRange);
    QFETCH(double, key);
    const QCPColorMapData cells(QCP::GridSize { 5, 3 }, QCP::Extent { keyRange, QCPRange(0, 2) });
    QCOMPARE(cells.coordToCell(QCP::Data { key, 1 }), (QCP::CellIndex { -1, -1 }));
}

void TestColorMapData::theHandleHasEveryCallOfTheCells()
{
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    map->setData(sixCells());
    QCPColorMapDataOps cells = map->data();
    cells.fillAlpha(9);
    QCOMPARE(cells.alpha(QCP::CellIndex { 2, 1 }), static_cast<unsigned char>(9));
    cells.clearAlpha();
    QCOMPARE(cells.alpha(QCP::CellIndex { 2, 1 }), static_cast<unsigned char>(255));

    int keyIndex = -1, valueIndex = -1;
    {
    const QCP::CellIndex qcpCell = cells.coordToCell(QCP::Data { 2, 1 });
    keyIndex = qcpCell.key;
    valueIndex = qcpCell.value;
}
    QCOMPARE(keyIndex, 2);
    QCOMPARE(valueIndex, 1);
    double key = -1, value = -1;
    {
    const QCP::Data qcpCoord = cells.cellToCoord(QCP::CellIndex { 1, 1 });
    key = qcpCoord.x;
    value = qcpCoord.y;
}
    QCOMPARE(key, 1.0);
    QCOMPARE(value, 1.0);
}

void TestColorMapData::theCellsAreNotTheBufferOfTheCaller_data()
{
    QTest::addColumn<bool>("borrowed");
    QTest::newRow("pointer taken before") << false;
    QTest::newRow("borrowed buffer") << true;
}

// A job may read the cells while the caller writes the next frame through its pointer.
void TestColorMapData::theCellsAreNotTheBufferOfTheCaller()
{
    QFETCH(bool, borrowed);
    std::vector<double> buffer { 1, 2 };
    std::vector<unsigned char> alphaBuffer { 10, 20 };
    QVector<double> numbers { 1, 2 };
    QVector<unsigned char> alphas { 10, 20 };
    double* z = borrowed ? buffer.data() : numbers.data();
    unsigned char* alpha = borrowed ? alphaBuffer.data() : alphas.data();
    if (borrowed)
    {
        numbers = QVector<double>(QArrayDataPointer<double>::fromRawData(z, 2));
        alphas = QVector<unsigned char>(QArrayDataPointer<unsigned char>::fromRawData(alpha, 2));
    }
    const QCPColorMapData cells(QCP::GridSize { 2, 1 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) }, numbers, alphas);
    z[1] = -1;
    alpha[1] = 0;
    QCOMPARE(cells.cell(QCP::CellIndex { 1, 0 }), 2.0);
    QCOMPARE(int(cells.alpha(QCP::CellIndex { 1, 0 })), 20);
}

void TestColorMapData::typedCellsAndBins()
{
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::setSize), QCPColorMapData&, int, int>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::setRange), QCPColorMapData&, QCPRange,
                                      QCPRange>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::setCell), QCPColorMapData&, int, int,
                                      double>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::setAlpha), QCPColorMapData&, int, int,
                                      unsigned char>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::setData), QCPColorMapData&, double,
                                      double, double>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::cell), const QCPColorMapData&, int,
                                      int>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::alpha), const QCPColorMapData&, int,
                                      int>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::data), const QCPColorMapData&,
                                      double, double>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::coordToCell),
                                      const QCPColorMapData&, double, double, int*, int*>);
    static_assert(!std::is_invocable_v<decltype(&QCPColorMapData::cellToCoord),
                                      const QCPColorMapData&, int, int, double*, double*>);
    static_assert(std::is_invocable_v<decltype(&QCPColorMapData::setCell), QCPColorMapData&,
                                      QCP::CellIndex, double>);
    static_assert(!std::is_invocable_v<decltype(&QCPHistogram2D::setBins), QCPHistogram2D&, int, int>);
    static_assert(std::is_invocable_v<decltype(&QCPHistogram2D::setBins), QCPHistogram2D&,
                                      QCP::GridSize>);
    static_assert(!TakesAxisPair<QCPAxisRect>);
    static_assert(!TakesTwoZoomFactors<QCPAxisRect>);
    static_assert(requires(QCPAxisRect& rect) { rect.setRangeZoomFactor(Qt::Horizontal, 2.0); });

    QCPColorMapData cells(QCP::GridSize { 3, 2 }, QCP::Extent { QCPRange(0, 2), QCPRange(0, 1) });
    cells.setRange(QCP::Extent { QCPRange(0, 4), QCPRange(0, 3) });
    QCOMPARE(cells.keyRange(), QCPRange(0, 4));
    QCOMPARE(cells.valueRange(), QCPRange(0, 3));
    cells.setSize(QCP::GridSize { 2, 2 });
    cells.setCell(QCP::CellIndex { 1, 0 }, 7.5);
    QCOMPARE(cells.cell(QCP::CellIndex { 1, 0 }), 7.5);
    cells.setAlpha(QCP::CellIndex { 1, 0 }, 9);
    QCOMPARE(cells.alpha(QCP::CellIndex { 1, 0 }), static_cast<unsigned char>(9));
    cells.setData(QCP::Data { 2.0, 1.5 }, 4.25);
    QCOMPARE(cells.data(QCP::Data { 2.0, 1.5 }), 4.25);
    const QCP::CellIndex index = cells.coordToCell(QCP::Data { 3.0, 1.0 });
    QCOMPARE(index.key, 1);
    QCOMPARE(index.value, 0);
    const QCP::Data cellCoord = cells.cellToCoord(QCP::CellIndex { 1, 1 });
    QCOMPARE(cellCoord.x, 4.0);
    QCOMPARE(cellCoord.y, 3.0);

    QCustomPlot plot;
    QCPColorMapDataOps handle = plot.add<QCPColorMap>()->data();
    handle.setSize(QCP::GridSize { 2, 2 });
    handle.setRange(QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
    handle.setCell(QCP::CellIndex { 1, 0 }, 2.0);
    QCOMPARE(handle.cell(QCP::CellIndex { 1, 0 }), 2.0);
    const QCP::Data coord = handle.cellToCoord(QCP::CellIndex { 1, 1 });
    QCOMPARE(coord.x, 1.0);
    QCOMPARE(coord.y, 1.0);
    QCOMPARE(handle.coordToCell(QCP::Data { 1.0, 1.0 }), (QCP::CellIndex { 1, 1 }));

    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    histogram->setBins(QCP::GridSize { 4, 2 });
    QCOMPARE(histogram->keyBins(), 4);
    QCOMPARE(histogram->valueBins(), 2);
}
