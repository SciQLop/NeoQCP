/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                           **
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
**  along with this program.  If not, see <http://www.gnu.org/licenses/>. **
**                                                                        **
****************************************************************************/
#ifndef QCP_ITEM_AXIS_TAG_H
#define QCP_ITEM_AXIS_TAG_H

#include "../axis/axis.h"
#include "../coords.h"
#include "../global.h"
#include "../painting/text-cache.h"
#include "item.h"
#include <optional>

class QCPAxisRect;
class QCPPainter;
class QCustomPlot;

/*!
  \brief An arrow-shaped label on an axis, following a value of that axis.

  Make one with QCPAxis::addTag(): it points at \a value on the axis, sits outside the axis rect
  over the tick labels, and hides while the value is outside the axis range or cannot be placed on
  a log axis. Without a text it shows the value the way the axis labels it.
*/
class QCP_LIB_DECL QCPItemAxisTag : public QCPItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemAxisTag)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(
        QColor selectedColor READ selectedColor WRITE setSelectedColor NOTIFY selectedColorChanged)
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(QPen selectedPen READ selectedPen WRITE setSelectedPen NOTIFY selectedPenChanged)
    Q_PROPERTY(QBrush brush READ brush WRITE setBrush NOTIFY brushChanged)
    Q_PROPERTY(
        QBrush selectedBrush READ selectedBrush WRITE setSelectedBrush NOTIFY selectedBrushChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(
        QFont selectedFont READ selectedFont WRITE setSelectedFont NOTIFY selectedFontChanged)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY valueChanged)
    /// \endcond

public:
    QCPItemAxisTag();

    // getters:
    [[nodiscard]] QColor color() const;
    [[nodiscard]] QColor selectedColor() const;
    [[nodiscard]] QPen pen() const { return mPen; }
    [[nodiscard]] QPen selectedPen() const { return mSelectedPen; }
    [[nodiscard]] QBrush brush() const;
    [[nodiscard]] QBrush selectedBrush() const;
    [[nodiscard]] QFont font() const { return mFont; }
    [[nodiscard]] QFont selectedFont() const { return mSelectedFont; }
    [[nodiscard]] QString text() const { return mText; }
    [[nodiscard]] double value() const { return mValue; }
    [[nodiscard]] QCP::NumberFormat format() const
    {
        return mFormat.value_or(QCP::NumberFormat { });
    }
    [[nodiscard]] QCPHandle<QCPAxis> axis() const;

    // setters:
    void setColor(const QColor& color);
    void setSelectedColor(const QColor& color);
    void setPen(const QPen& pen);
    void setSelectedPen(const QPen& pen);
    void setBrush(const QBrush& brush);
    void setSelectedBrush(const QBrush& brush);
    void setFont(const QFont& font);
    void setSelectedFont(const QFont& font);
    void setText(const QString& text);
    void setValue(double value);
    void setFormat(const QCP::NumberFormat& format);

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;
    [[nodiscard]] quint64 dependencyRevision() const override;

    const QCPItemPositionOps position;

signals:
    void colorChanged(const QColor& color);
    void selectedColorChanged(const QColor& selectedColor);
    void penChanged(const QPen& pen);
    void selectedPenChanged(const QPen& selectedPen);
    void brushChanged(const QBrush& brush);
    void selectedBrushChanged(const QBrush& selectedBrush);
    void fontChanged(const QFont& font);
    void selectedFontChanged(const QFont& selectedFont);
    void textChanged(const QString& text);
    void valueChanged(double value);
    void formatChanged();

protected:
    // property members:
    std::optional<QColor> mColor, mSelectedColor;
    QPen mPen, mSelectedPen;
    std::optional<QBrush> mBrush, mSelectedBrush;
    QFont mFont, mSelectedFont;
    QString mText;
    double mValue = 0.0;
    std::optional<QCP::NumberFormat> mFormat;

    QCPHandle<QCPAxis> mAxis;
    QList<QMetaObject::Connection> mLinks;
    bool mRemoved = false;

    // recording geometry, so a pan does not measure the tag again
    mutable qcp::TextGlyphCache mGlyphs;
    mutable double mRecordedSpan = -1.0;
    mutable bool mRecordedVisible = false;

    // reimplemented virtual methods:
    void didLeavePlot() override;

    // non-virtual methods:
    void detachAxis();
    void bindToAxis(QCPAxis* axis, QCPAxisRect* rect);
    void applyValueToPosition();
    void removeFromPlot();
    [[nodiscard]] QCPAxis* targetAxis() const;
    [[nodiscard]] QString labelFor(const QCPAxis& axis, const QLocale& locale) const;
    [[nodiscard]] QCP::AnchorOffset anchoredAt(QCP::PixelOffset offset) const;
    [[nodiscard]] bool axisShowsValue(const QCPAxis& axis) const;

    friend class QCPAxis; // addTag() binds the axis and the item it makes
    friend class TestAxisTag; // reads the recording count and commands
};
#endif // QCP_ITEM_AXIS_TAG_H
