#include "theme.h"

#include "misuse.h"

namespace
{
// The ten colours of matplotlib's tab10: what 2.x cycled for components and columns, now what a
// theme hands out per plottable.
const QList<QColor>& tab10()
{
    static const QList<QColor> colors { QColor(31, 119, 180), QColor(255, 127, 14),
                                       QColor(44, 160, 44), QColor(214, 39, 40),
                                       QColor(148, 103, 189), QColor(140, 86, 75),
                                       QColor(227, 119, 194), QColor(127, 127, 127),
                                       QColor(188, 189, 34), QColor(23, 190, 207) };
    return colors;
}
} // namespace

QList<QColor> QCPTheme::defaultColorCycle()
{
    return tab10();
}

QCPTheme::QCPTheme(QObject* parent)
    : QObject(parent)
    , mBackground(Qt::white)
    , mForeground(Qt::black)
    , mGrid(200, 200, 200)
    , mSubGrid(220, 220, 220)
    , mSelection(Qt::blue)
    , mLegendBackground(Qt::white)
    , mLegendBorder(Qt::black)
    , mColorCycle(defaultColorCycle())
{
}

// A theme owns no plot and no emission queue: its setters deliver at once.
void QCPTheme::setBackground(const QColor& color)
{
    if (mBackground != color) { mBackground = color; emit changed(); }
}

void QCPTheme::setForeground(const QColor& color)
{
    if (mForeground != color) { mForeground = color; emit changed(); }
}

void QCPTheme::setGrid(const QColor& color)
{
    if (mGrid != color) { mGrid = color; emit changed(); }
}

void QCPTheme::setSubGrid(const QColor& color)
{
    if (mSubGrid != color) { mSubGrid = color; emit changed(); }
}

void QCPTheme::setSelection(const QColor& color)
{
    if (mSelection != color) { mSelection = color; emit changed(); }
}

void QCPTheme::setLegendBackground(const QColor& color)
{
    if (mLegendBackground != color) { mLegendBackground = color; emit changed(); }
}

void QCPTheme::setLegendBorder(const QColor& color)
{
    if (mLegendBorder != color) { mLegendBorder = color; emit changed(); }
}

void QCPTheme::setTooltipBackground(const QColor& color)
{
    if (mTooltipBackground != color) { mTooltipBackground = color; emit changed(); }
}

void QCPTheme::setTooltipBorder(const QColor& color)
{
    if (mTooltipBorder != color) { mTooltipBorder = color; emit changed(); }
}

void QCPTheme::setTooltipText(const QColor& color)
{
    if (mTooltipText != color) { mTooltipText = color; emit changed(); }
}

void QCPTheme::setTooltipCornerRadius(QCP::PixelLength radius)
{
    if (!qFuzzyCompare(1.0 + mTooltipCornerRadius, 1.0 + radius.px)) { mTooltipCornerRadius = radius.px; emit changed(); }
}

void QCPTheme::setCrosshairColor(const QColor& color)
{
    if (mCrosshairColor != color) { mCrosshairColor = color; emit changed(); }
}

void QCPTheme::setBusyIndicatorSymbol(const QString& symbol)
{
    if (mBusyIndicatorSymbol != symbol) { mBusyIndicatorSymbol = symbol; emit changed(); }
}

void QCPTheme::setBusyFadeAlpha(qreal alpha)
{
    if (!qFuzzyCompare(1.0 + mBusyFadeAlpha, 1.0 + alpha)) { mBusyFadeAlpha = alpha; emit changed(); }
}

void QCPTheme::setBusyShowDelay(std::chrono::milliseconds delay)
{
    if (mBusyShowDelay != delay) { mBusyShowDelay = delay; emit changed(); }
}

void QCPTheme::setBusyHideDelay(std::chrono::milliseconds delay)
{
    if (mBusyHideDelay != delay) { mBusyHideDelay = delay; emit changed(); }
}

void QCPTheme::setColorCycle(const QList<QColor>& colors)
{
    QCP_CHECK_OR_RETURN(!colors.isEmpty(), "a colour cycle needs at least one colour");
    if (mColorCycle != colors) { mColorCycle = colors; emit changed(); }
}

/*!
  Returns a light theme, black on white, as a handle: \a parent owns it, so the caller names the plot
  it is made for and does not delete it. A null \a parent is one misuse report and no theme.
*/
QCPHandle<QCPTheme> QCPTheme::light(QObject* parent)
{
    QCP_CHECK_OR_RETURN(parent, "a theme needs the object that owns it", { });
    return QCPHandle<QCPTheme>(new QCPTheme(parent));
}

/*!
  Returns a theme with the light defaults, as a handle: \a owner owns it, as \ref light's.
*/
QCPHandle<QCPTheme> QCPTheme::create(QObject* owner)
{
    return light(owner);
}

/*!
  Returns a dark theme, light grey on #1e1e1e, as a handle: \a parent owns it, as \ref light's.
*/
QCPHandle<QCPTheme> QCPTheme::dark(QObject* parent)
{
    QCP_CHECK_OR_RETURN(parent, "a theme needs the object that owns it", { });
    auto* theme = new QCPTheme(parent);
    // Block signals to avoid emitting changed() for each setter during batch init
    theme->blockSignals(true);
    theme->setBackground(QColor("#1e1e1e"));
    theme->setForeground(QColor("#e0e0e0"));
    theme->setGrid(QColor("#3a3a3a"));
    theme->setSubGrid(QColor("#2a2a2a"));
    theme->setSelection(QColor("#4a9eff"));
    theme->setLegendBackground(QColor("#2a2a2a"));
    theme->setLegendBorder(QColor("#555555"));
    theme->setTooltipBackground(QColor(40, 44, 52, 220));
    theme->setTooltipBorder(QColor(200, 200, 200, 150));
    theme->setTooltipText(QColor("#e0e0e0"));
    theme->setCrosshairColor(QColor(200, 200, 200, 180));
    theme->blockSignals(false);
    return QCPHandle<QCPTheme>(theme);
}
