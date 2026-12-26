#pragma once
#include "../global.h"
#include "../handle-fwd.h"
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QStringList>
#include <QVector>
#include <optional>
#include <vector>

struct QCPLaneBand
{
    double top;
    double bottom;
};

//! Lane geometry shared by every QCPIntervals of one axis rect. Lanes keep a stable
//! index (what interval data refers to) and a separate display order.
class QCP_LIB_DECL QCPLaneLayout : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPLaneLayout)
public:
    // The handle add<QCPLaneLayout>() returns: the plain object handle, as for any QObject with no
    // setters of its own (see QCPObjectOps).
    template <typename T>
    using OpsFor = QCPObjectOps<T>;

    enum class Placement { Strip, Lanes };
    Q_ENUM(Placement)

    explicit QCPLaneLayout(QObject* parent = nullptr) : QObject(parent) {}

    //! Holds \c changed back until the outermost batch ends, then emits it once. A call that
    //! re-packs lanes and goes on with its own state opens one, so a slot on \c changed (which
    //! may delete that caller) only runs once the caller is done.
    class QCP_LIB_DECL Batch
    {
    public:
        explicit Batch(QCPLaneLayout* layout);
        ~Batch();
        Batch(const Batch&) = delete;
        Batch& operator=(const Batch&) = delete;

    private:
        QPointer<QCPLaneLayout> mLayout;
    };

    int laneIndex(const QString& name);
    //! laneIndex for each name, with a single \c changed for all the new ones.
    QVector<int> laneIndices(const QStringList& names);
    [[nodiscard]] QStringList laneNames() const { return mNames; }
    void setDisplayOrder(const QStringList& names);
    [[nodiscard]] QStringList displayOrder() const;
    [[nodiscard]] const std::vector<int>& displayLanes() const { return mOrder; }
    void renameLane(const QString& from, const QString& to);

    [[nodiscard]] bool laneVisible(int lane) const { return displayPosition(lane) >= 0; }
    [[nodiscard]] int visibleLaneCount() const { return static_cast<int>(mOrder.size()); }
    [[nodiscard]] int laneHeight() const { return mLaneHeight; }
    void setLaneHeight(int px);
    [[nodiscard]] Placement placement() const { return mPlacement; }
    void setPlacement(Placement placement);

    //! Pixel height of one lane: \ref laneHeight on a strip, an equal share of the axis rect
    //! in a lanes plot, whose y axis (and so its lane names) spans the whole rect.
    [[nodiscard]] double lanePixelHeight(const QRect& axisRect) const;
    [[nodiscard]] std::optional<QCPLaneBand> laneBand(int lane, const QRect& axisRect) const;
    [[nodiscard]] int laneAt(double y, const QRect& axisRect) const;
    [[nodiscard]] int totalHeight() const { return static_cast<int>(totalRows() * mLaneHeight); }

    //! How many rows each lane needs for \a owner (stacked overlaps); a lane is as tall as the
    //! most any owner asks, and at least one row.
    void setLaneRows(const QObject* owner, std::vector<qsizetype> rowsPerLane);
    void removeLaneRows(const QObject* owner);
    [[nodiscard]] qsizetype laneRows(int lane) const;
    [[nodiscard]] qsizetype totalRows() const;
    //! Row coordinate (0 = top) of the middle of \a lane, for labelling it on an axis.
    [[nodiscard]] double laneCentreRow(int lane) const;
    [[nodiscard]] int positionOf(int lane) const { return displayPosition(lane); }
    [[nodiscard]] quint64 generation() const { return mGeneration; }

Q_SIGNALS:
    void changed();

private:
    [[nodiscard]] int displayPosition(int lane) const;
    void notify();
    void flush();

    QStringList mNames;
    std::vector<int> mOrder; // lane indices, top to bottom
    int mLaneHeight = 14;
    Placement mPlacement = Placement::Strip;
    quint64 mGeneration = 0;
    int mBatchDepth = 0;
    bool mPending = false;
    std::vector<std::pair<const QObject*, std::vector<qsizetype>>> mLaneRows;

    [[nodiscard]] qsizetype rowsBefore(int position) const;
};
