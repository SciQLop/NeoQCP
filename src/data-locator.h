#ifndef QCP_DATA_LOCATOR_H
#define QCP_DATA_LOCATOR_H

#include "global.h"
#include "handle-fwd.h"
#include "handle.h"
#include <QVector>
#include <limits>

class QCPPlottable;

class QCP_LIB_DECL QCPDataLocator
{
public:
    QCPDataLocator() = default;

    //! Holds \a plottable as the one locate() walks; a null handle leaves the locator empty. A dead
    //! handle is refused as misuse, and the held one stays.
    void setPlottable(const QCPHandle<QCPPlottable>& plottable);
    [[nodiscard]] bool locate(const QPointF& pixelPos);
    //! Looks \a plottable up at \a key (and \a value, for a colour map). The locator then
    //! holds \a plottable, as it does after locate(). A dead handle is refused as misuse, and
    //! finds nothing.
    [[nodiscard]] bool locateAtKey(const QCPHandle<QCPPlottable>& plottable, double key,
                     double value = std::numeric_limits<double>::quiet_NaN());

    [[nodiscard]] bool isValid() const { return mValid; }

    [[nodiscard]] double key() const { return mKey; }

    [[nodiscard]] double value() const { return mValue; }

    [[nodiscard]] double data() const { return mData; }

    [[nodiscard]] qsizetype dataIndex() const { return mDataIndex; }

    [[nodiscard]] const QVector<double>& componentValues() const { return mComponentValues; }

    //! Out of line: a handle of the forward-declared QCPPlottable needs its complete type.
    [[nodiscard]] QCPPlottableOps<QCPPlottable> plottable() const;
    [[nodiscard]] QCPPlottableOps<QCPPlottable> hitPlottable() const;

private:
    QCPHandle<QCPPlottable> mPlottable;
    QCPHandle<QCPPlottable> mHitPlottable;
    bool mValid = false;
    double mKey = 0;
    double mValue = 0;
    double mData = std::numeric_limits<double>::quiet_NaN();
    qsizetype mDataIndex = -1;
    QVector<double> mComponentValues;

    bool locateCurve(const QPointF& pixelPos);
    bool locateColorMap(const QPointF& pixelPos);
    bool locateColorMap2(const QPointF& pixelPos);
    bool locateHistogram2D(const QPointF& pixelPos);
    bool locateGraph(const QPointF& pixelPos);

    bool locateGraphAtKey(double key);
    bool locateColorMap2AtKey(double key, double value);
    bool locateColorMapAtKey(double key, double value);
    bool locateHistogram2DAtKey(double key, double value);
};

#endif // QCP_DATA_LOCATOR_H
