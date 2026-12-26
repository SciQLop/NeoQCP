#ifndef QCP_THEME_H
#define QCP_THEME_H

#include "global.h"
#include "coords.h"
#include "handle.h"
#include <QColor>
#include <QList>
#include <QObject>
#include <chrono>

class QCP_LIB_DECL QCPTheme : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPTheme)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground WRITE setForeground NOTIFY changed)
    Q_PROPERTY(QColor grid READ grid WRITE setGrid NOTIFY changed)
    Q_PROPERTY(QColor subGrid READ subGrid WRITE setSubGrid NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection WRITE setSelection NOTIFY changed)
    Q_PROPERTY(QColor legendBackground READ legendBackground WRITE setLegendBackground NOTIFY changed)
    Q_PROPERTY(QColor legendBorder READ legendBorder WRITE setLegendBorder NOTIFY changed)
    Q_PROPERTY(QColor tooltipBackground READ tooltipBackground WRITE setTooltipBackground NOTIFY changed)
    Q_PROPERTY(QColor tooltipBorder READ tooltipBorder WRITE setTooltipBorder NOTIFY changed)
    Q_PROPERTY(QColor tooltipText READ tooltipText WRITE setTooltipText NOTIFY changed)
    Q_PROPERTY(QCP::PixelLength tooltipCornerRadius READ tooltipCornerRadius WRITE setTooltipCornerRadius NOTIFY changed)
    Q_PROPERTY(QColor crosshairColor READ crosshairColor WRITE setCrosshairColor NOTIFY changed)
    Q_PROPERTY(QList<QColor> colorCycle READ colorCycle WRITE setColorCycle NOTIFY changed)
    Q_PROPERTY(QString busyIndicatorSymbol READ busyIndicatorSymbol WRITE setBusyIndicatorSymbol NOTIFY changed)
    Q_PROPERTY(qreal busyFadeAlpha READ busyFadeAlpha WRITE setBusyFadeAlpha NOTIFY changed)
    Q_PROPERTY(std::chrono::milliseconds busyShowDelay READ busyShowDelay WRITE setBusyShowDelay NOTIFY changed)
    Q_PROPERTY(std::chrono::milliseconds busyHideDelay READ busyHideDelay WRITE setBusyHideDelay NOTIFY changed)

public:
    explicit QCPTheme(QObject* parent = nullptr);

    [[nodiscard]] QColor background() const { return mBackground; }
    [[nodiscard]] QColor foreground() const { return mForeground; }
    [[nodiscard]] QColor grid() const { return mGrid; }
    [[nodiscard]] QColor subGrid() const { return mSubGrid; }
    [[nodiscard]] QColor selection() const { return mSelection; }
    [[nodiscard]] QColor legendBackground() const { return mLegendBackground; }
    [[nodiscard]] QColor legendBorder() const { return mLegendBorder; }
    [[nodiscard]] QColor tooltipBackground() const { return mTooltipBackground; }
    [[nodiscard]] QColor tooltipBorder() const { return mTooltipBorder; }
    [[nodiscard]] QColor tooltipText() const { return mTooltipText; }
    [[nodiscard]] QCP::PixelLength tooltipCornerRadius() const { return QCP::PixelLength { mTooltipCornerRadius }; }
    [[nodiscard]] QColor crosshairColor() const { return mCrosshairColor; }
    //! The colours plottables without one of their own draw in, in the order their areas hand
    //! them out.
    [[nodiscard]] QList<QColor> colorCycle() const { return mColorCycle; }
    [[nodiscard]] QString busyIndicatorSymbol() const { return mBusyIndicatorSymbol; }
    [[nodiscard]] qreal busyFadeAlpha() const { return mBusyFadeAlpha; }
    [[nodiscard]] std::chrono::milliseconds busyShowDelay() const { return mBusyShowDelay; }
    [[nodiscard]] std::chrono::milliseconds busyHideDelay() const { return mBusyHideDelay; }

    void setBackground(const QColor& color);
    void setForeground(const QColor& color);
    void setGrid(const QColor& color);
    void setSubGrid(const QColor& color);
    void setSelection(const QColor& color);
    void setLegendBackground(const QColor& color);
    void setLegendBorder(const QColor& color);
    void setTooltipBackground(const QColor& color);
    void setTooltipBorder(const QColor& color);
    void setTooltipText(const QColor& color);
    void setTooltipCornerRadius(QCP::PixelLength radius);
    void setCrosshairColor(const QColor& color);
    //! Replaces the cycle; an empty one is refused, as a plottable would have no colour to take.
    void setColorCycle(const QList<QColor>& colors);
    void setBusyIndicatorSymbol(const QString& symbol);
    void setBusyFadeAlpha(qreal alpha);
    void setBusyShowDelay(std::chrono::milliseconds delay);
    void setBusyHideDelay(std::chrono::milliseconds delay);

    //! The ten colours a theme starts with: matplotlib's tab10, the cycle 2.x handed out.
    [[nodiscard]] static QList<QColor> defaultColorCycle();

    //! A light theme, owned by \a parent: black on white, the classic QCustomPlot look.
    [[nodiscard]] static QCPHandle<QCPTheme> light(QObject* parent);
    //! A dark theme, owned by \a parent: light grey on #1e1e1e.
    [[nodiscard]] static QCPHandle<QCPTheme> dark(QObject* parent);
    //! A theme with the light defaults, owned by \a owner: the same as \ref light.
    [[nodiscard]] static QCPHandle<QCPTheme> create(QObject* owner);

signals:
    void changed();

private:
    QColor mBackground;
    QColor mForeground;
    QColor mGrid;
    QColor mSubGrid;
    QColor mSelection;
    QColor mLegendBackground;
    QColor mLegendBorder;
    QColor mTooltipBackground { 0xee, 0xf2, 0xf7, 220 };
    QColor mTooltipBorder { 0, 0, 0, 150 };
    QColor mTooltipText { Qt::black };
    qreal mTooltipCornerRadius = 4;
    QColor mCrosshairColor { 128, 128, 128, 180 };
    QList<QColor> mColorCycle;
    QString mBusyIndicatorSymbol = QStringLiteral("⟳");
    qreal mBusyFadeAlpha = 0.3;
    std::chrono::milliseconds mBusyShowDelay { 500 };
    std::chrono::milliseconds mBusyHideDelay { 500 };
};

#endif // QCP_THEME_H
