#pragma once
#include "layer.h"
#include <QPointer>

class QCPItem;
class QCPAxis;
class QCPAxisRect;
class QCPPainter;

class QCP_LIB_DECL QCPItemCreationState : public QCPLayerable {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemCreationState)
public:
    enum class State { Idle, Drawing };
    Q_ENUM(State)

    explicit QCPItemCreationState(QCustomPlot* plot);

    [[nodiscard]] State state() const { return mState; }

    [[nodiscard]] bool handleMousePress(QMouseEvent* event);
    [[nodiscard]] bool handleMouseMove(QMouseEvent* event);
    [[nodiscard]] bool handleKeyPress(QKeyEvent* event);

    void cancel();

signals:
    void itemCreated(QCPItem* item);
    void itemCanceled();

protected:
    void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    void draw(QCPPainter* painter) override;

private:
    QCustomPlot* mPlot;
    State mState = State::Idle;
    QPointer<QCPItem> mCurrentItem;
    QPointer<QCPAxis> mKeyAxis;
    QPointer<QCPAxis> mValueAxis;
    double mAnchorKey = 0;
    double mAnchorValue = 0;

    void applyPositioner(double key, double value);
    void commitItem();
    void cancelItem();
    void updateItemPosition(const QPointF& pixelPos);
    void drawBadge(QCPPainter* painter, const QRect& axisRectArea);
    static bool rebindPositions(QCPItem* item, QCPAxis* keyAxis,
                                QCPAxis* valueAxis, QCPAxisRect* axisRect);
    [[nodiscard]] QCPAxisRect* axisRectAt(const QPointF& pos) const;
};
