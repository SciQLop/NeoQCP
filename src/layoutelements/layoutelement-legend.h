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

#ifndef QCP_LAYOUTELEMENT_LEGEND_H
#define QCP_LAYOUTELEMENT_LEGEND_H

#include <optional>
#include "../handle-fwd.h"
#include "../coords.h"
#include "../global.h"
#include <QPointer>
#include "../layer.h"
#include "../layout.h"
#include "../painting/draw-context.h"
#include "../plottables/plottable.h"
#include "layoutelement-textelement.h"

class QCPPainter;
class QCustomPlot;
class QCPPlottable;
class QCPLegend;
class QCPBubbles;

class QCP_LIB_DECL QCPLegendItem : public QCPLayoutElement
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY textColorChanged)
    Q_PROPERTY(
        QFont selectedFont READ selectedFont WRITE setSelectedFont NOTIFY selectedFontChanged)
    Q_PROPERTY(QColor selectedTextColor READ selectedTextColor WRITE setSelectedTextColor NOTIFY
                   selectedTextColorChanged)
    Q_PROPERTY(
        QCP::SelectionType selectable READ selectable WRITE setSelectable NOTIFY selectableChanged)
    Q_PROPERTY(bool selected READ selected WRITE setSelected NOTIFY selectionChanged)
    /// \endcond

public:
    explicit QCPLegendItem(QCPLegend* parent);

    // getters:
    [[nodiscard]] QCPLegendOps<QCPLegend> parentLegend() const;

    [[nodiscard]] QFont font() const { return mFont; }

    [[nodiscard]] QColor textColor() const { return mTextColor; }

    [[nodiscard]] QFont selectedFont() const { return mSelectedFont; }

    [[nodiscard]] QColor selectedTextColor() const { return mSelectedTextColor; }

    [[nodiscard]] QCP::SelectionType selectable() const { return mSelectable ? QCP::stWhole : QCP::stNone; }

    [[nodiscard]] bool selected() const { return mSelected; }

    // setters:
    void setFont(const QFont& font);
    void setTextColor(const QColor& color);
    void setSelectedFont(const QFont& font);
    void setSelectedTextColor(const QColor& color);
    Q_SLOT void setSelectable(QCP::SelectionType selectable);
    Q_SLOT void setSelected(bool selected);

    // reimplemented virtual methods:
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;

signals:
    void selectionChanged();
    void selectableChanged();
    void fontChanged(const QFont& font);
    void textColorChanged(const QColor& textColor);
    void selectedFontChanged(const QFont& selectedFont);
    void selectedTextColorChanged(const QColor& selectedTextColor);

protected:
    // property members:
    QFont mFont;
    QColor mTextColor;
    QFont mSelectedFont;
    QColor mSelectedTextColor;
    bool mSelectable, mSelected;

    //! The busy symbol is part of this item, but the plottable's own layer is not the
    //! legend's: repaint the legend layer when the symbol shows or hides. This only marks
    //! the layer dirty; the replot that paints it (and re-lays out the wider legend) is the
    //! one QCPPlottable::onDebounceTimeout queues right after visuallyBusyChanged.
    void repaintWhenBusyChanges(QCPPlottable* plottable);
    //! A row about \a subject has nothing left to show once it is gone: it leaves its legend.
    void leaveLegendWhenDestroyed(QObject* subject);

    //! The legend this row sits in, read from its layout: null in another layout, or in none.
    [[nodiscard]] QCPLegend* legend() const;
    //! Outside a legend a row has no icon: it draws and measures as text only.
    [[nodiscard]] QSize legendIconSize() const;
    [[nodiscard]] int legendIconTextPadding() const;
    //! The icon border for the selection state; no pen outside a legend.
    [[nodiscard]] QPen legendIconBorderPen() const;
    //! Selectable as a row: the row allows it and its legend selects items. Never outside a legend.
    [[nodiscard]] bool selectableAsItem() const;

    //! The object this row stands for, null for a row about none (a title, a caller's own row).
    //! The legend asks before taking a row: one standing for an object on its way out would outlive
    //! it, and is refused quietly. Not part of the surface: only the legend and the row itself ask.
    [[nodiscard]] virtual QCPTeardown* representedRaw() const { return nullptr; }

    //! Whether what the row stands for is shown, and to hide or show it: the part of it at \a pos.
    [[nodiscard]] virtual bool isShown() const;
    virtual void toggleAt(const QPointF& pos);

    // reimplemented virtual methods:
    [[nodiscard]] virtual QCP::Interaction selectionCategory() const override;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    [[nodiscard]] virtual QRect clipRect() const override;
    virtual void draw(QCPPainter* painter) override = 0;
    // events:
    virtual void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                             bool* selectionStateChanged) override;
    virtual void deselectEvent(bool* selectionStateChanged) override;

private:
    Q_DISABLE_COPY_MOVE(QCPLegendItem)

    void followTheme(const QCPTheme& theme) override;
    //! Takes the legend's text colours, those the user gave this row apart.
    void followLegend(const QCPLegend& legend);

    friend class QCPLegend;
    friend class QCPPlottable;
};

class QCP_LIB_DECL QCPPlottableLegendItem : public QCPLegendItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPlottableLegendItem)

public:
    QCPPlottableLegendItem(QCPLegend* parent, QCPPlottable* plottable);

    // getters:
    [[nodiscard]] qcp::HandleFor<QCPPlottable> plottable();

protected:
    // property members:
    QPointer<QCPPlottable> mPlottable;

    // reimplemented virtual methods:
    [[nodiscard]] QCPTeardown* representedRaw() const override { return mPlottable.data(); }
    virtual void draw(QCPPainter* painter) override;
    [[nodiscard]] virtual QSize minimumOuterSizeHint() const override;

    // non-virtual methods:
    [[nodiscard]] QColor getTextColor() const;
    [[nodiscard]] QFont getFont() const;

private:
    // Raw, for the walks over every row (no handle per row).
    [[nodiscard]] QCPPlottable* plottableRaw() const { return mPlottable.data(); }

    friend class QCPLegend;
    friend class QCPPlottable;
};

class QCPTextElement;

class QCP_LIB_DECL QCPLegend : public QCPLayoutGrid
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QPen borderPen READ borderPen WRITE setBorderPen NOTIFY borderPenChanged)
    Q_PROPERTY(QBrush brush READ brush WRITE setBrush NOTIFY brushChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY textColorChanged)
    Q_PROPERTY(QSize iconSize READ iconSize WRITE setIconSize NOTIFY iconSizeChanged)
    Q_PROPERTY(QCP::PixelLength iconTextPadding READ iconTextPadding WRITE setIconTextPadding NOTIFY
                   iconTextPaddingChanged)
    Q_PROPERTY(
        QPen iconBorderPen READ iconBorderPen WRITE setIconBorderPen NOTIFY iconBorderPenChanged)
    Q_PROPERTY(SelectableParts selectableParts READ selectableParts WRITE setSelectableParts NOTIFY
                   selectableChanged)
    Q_PROPERTY(SelectableParts selectedParts READ selectedParts WRITE setSelectedParts NOTIFY
                   selectionChanged)
    Q_PROPERTY(QPen selectedBorderPen READ selectedBorderPen WRITE setSelectedBorderPen NOTIFY
                   selectedBorderPenChanged)
    Q_PROPERTY(QPen selectedIconBorderPen READ selectedIconBorderPen WRITE setSelectedIconBorderPen
                   NOTIFY selectedIconBorderPenChanged)
    Q_PROPERTY(
        QBrush selectedBrush READ selectedBrush WRITE setSelectedBrush NOTIFY selectedBrushChanged)
    Q_PROPERTY(
        QFont selectedFont READ selectedFont WRITE setSelectedFont NOTIFY selectedFontChanged)
    Q_PROPERTY(QColor selectedTextColor READ selectedTextColor WRITE setSelectedTextColor NOTIFY
                   selectedTextColorChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(Placement placement READ placement WRITE setPlacement NOTIFY placementChanged)
    Q_PROPERTY(bool draggable READ draggable WRITE setDraggable NOTIFY draggableChanged)
    Q_PROPERTY(bool togglesPlottables READ togglesPlottables WRITE setTogglesPlottables NOTIFY
                   togglesPlottablesChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPLegendOps<T>;

    /*!
      Defines the selectable parts of a legend

      \see setSelectedParts, setSelectableParts
    */
    enum SelectablePart
    {
        spNone = 0x000 ///< <tt>0x000</tt> None
        ,
        spLegendBox = 0x001 ///< <tt>0x001</tt> The legend box (frame)
        ,
        spItems = 0x002 ///< <tt>0x002</tt> Legend items individually (see \ref selectedItems)
    };
    Q_ENUM(SelectablePart)
    Q_DECLARE_FLAGS(SelectableParts, SelectablePart)
    Q_FLAG(SelectableParts)

    //! Who decides where the legend is in its axis rect.
    enum class Placement
    {
        Fixed ///< The caller, with \ref QCPLayoutInset::setInsetAlignment
        ,
        Best ///< The side or corner where it covers the least of the data, chosen on each replot but not while the
             ///< mouse drags something. It stays where it is as long as no other place covers less.
    };
    Q_ENUM(Placement)

    explicit QCPLegend();
    virtual ~QCPLegend() override;

    // getters:
    [[nodiscard]] QPen borderPen() const { return mBorderPen; }

    [[nodiscard]] QBrush brush() const { return mBrush; }

    [[nodiscard]] QFont font() const { return mFont; }

    [[nodiscard]] QColor textColor() const { return mTextColor; }

    [[nodiscard]] QSize iconSize() const { return mIconSize; }

    [[nodiscard]] QCP::PixelLength iconTextPadding() const { return QCP::PixelLength { double(mIconTextPadding) }; }

    [[nodiscard]] QPen iconBorderPen() const { return mIconBorderPen; }

    [[nodiscard]] SelectableParts selectableParts() const { return mSelectableParts; }

    [[nodiscard]] SelectableParts selectedParts() const;

    [[nodiscard]] bool selected() const { return selectedParts() != spNone; }

    [[nodiscard]] QCP::SelectionType selectable() const
    {
        return mSelectableParts != spNone ? QCP::stWhole : QCP::stNone;
    }

    [[nodiscard]] QPen selectedBorderPen() const { return mSelectedBorderPen; }

    [[nodiscard]] QPen selectedIconBorderPen() const { return mSelectedIconBorderPen; }

    [[nodiscard]] QBrush selectedBrush() const { return mSelectedBrush; }

    [[nodiscard]] QFont selectedFont() const { return mSelectedFont; }

    [[nodiscard]] QColor selectedTextColor() const { return mSelectedTextColor; }

    // setters:
    void setBorderPen(const QPen& pen);
    void setBrush(const QBrush& brush);
    void setFont(const QFont& font);
    void setTextColor(const QColor& color);
    void setIconSize(const QSize& size);
    void setIconTextPadding(QCP::PixelLength padding);
    void setIconBorderPen(const QPen& pen);
    Q_SLOT void setSelectableParts(const SelectableParts& selectableParts);
    Q_SLOT void setSelectedParts(const SelectableParts& selectedParts);
    void setSelectedBorderPen(const QPen& pen);
    void setSelectedIconBorderPen(const QPen& pen);
    void setSelectedBrush(const QBrush& brush);
    void setSelectedFont(const QFont& font);
    void setSelectedTextColor(const QColor& color);
    //! A line of text above the items, centred over the legend, as QCPAxisRect::setTitle: it takes
    //! the legend's layer and its visibility. An empty \a title takes no room.
    void setTitle(const QString& title);
    //! The same title, drawn with \a style's font and colour; unset, they are the legend's font at
    //! 1.2 times its size and its text colour. The style is kept until this overload replaces it.
    void setTitle(const QString& title, const QCPTextStyle& style);
    [[nodiscard]] QString title() const;
    //! The element the title draws in, empty while the legend has no title. Writing to its text is
    //! the same as calling \ref setTitle (\ref titleChanged is emitted); its font and colour are
    //! the style \ref setTitle was given.
    [[nodiscard]] qcp::HandleFor<QCPTextElement> titleElement() const;
    [[nodiscard]] QCPTextStyle titleStyle() const { return mTitleStyle; }

    [[nodiscard]] Placement placement() const { return mPlacement; }
    void setPlacement(Placement placement);
    //! The left button drags the legend within its axis rect. To move it ends \ref Placement::Best.
    [[nodiscard]] bool draggable() const { return mDraggable; }
    void setDraggable(bool draggable);
    //! A click on a row hides what it stands for, or shows it again: a plottable, one line of a graph, a group. The
    //! row stays, dimmed.
    [[nodiscard]] bool togglesPlottables() const { return mTogglesPlottables; }
    void setTogglesPlottables(bool toggles);

    // reimplemented virtual methods:
    virtual void updateLayout(UpdatePhase phase) override;
    [[nodiscard]] virtual QSize minimumOuterSizeHint() const override;
    [[nodiscard]] virtual QSize maximumOuterSizeHint() const override;
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;
    [[nodiscard]] Qt::Alignment chosenAlignment(const QRect& area, const QSize& size,
                                                Qt::Alignment current) const override;
    [[nodiscard]] std::optional<Qt::CursorShape> hoverCursor(const QPointF& pos,
                                                             Qt::KeyboardModifiers modifiers) const override;

    // non-virtual methods:
    [[nodiscard]] QCPHandle<QCPLegendItem> item(int index) const;
    [[nodiscard]] QCPHandle<QCPPlottableLegendItem>
    itemWithPlottable(const QCPHandle<QCPPlottable>& plottable) const;
    [[nodiscard]] int itemCount() const;
    [[nodiscard]] bool hasItem(const QCPHandle<QCPLegendItem>& item) const;
    [[nodiscard]] bool hasItemWithPlottable(const QCPHandle<QCPPlottable>& plottable) const;
    QCPHandle<QCPLegendItem> addItem(std::unique_ptr<QCPLegendItem> item);
    //! One row per \a size, a disc drawn by \a bubbles' size mapping and the size as text; rows
    //! already added for these bubbles are replaced, and the rows follow later mapping changes.
    void addSizes(const QCPHandle<QCPBubbles>& bubbles, const QVector<double>& sizes);
    Q_INVOKABLE void removeItem(int index);
    void removeItem(const QCPHandle<QCPLegendItem>& item);
    Q_INVOKABLE void clearItems();
    [[nodiscard]] QList<QCPHandle<QCPLegendItem>> selectedItems() const;

signals:
    void placementChanged(QCPLegend::Placement placement);
    void draggableChanged(bool draggable);
    void togglesPlottablesChanged(bool togglesPlottables);
    void selectionChanged();
    void selectableChanged();
    void borderPenChanged(const QPen& borderPen);
    void brushChanged(const QBrush& brush);
    void fontChanged(const QFont& font);
    void textColorChanged(const QColor& textColor);
    void iconSizeChanged(const QSize& iconSize);
    void iconTextPaddingChanged(QCP::PixelLength iconTextPadding);
    void iconBorderPenChanged(const QPen& iconBorderPen);
    void selectedBorderPenChanged(const QPen& selectedBorderPen);
    void selectedIconBorderPenChanged(const QPen& selectedIconBorderPen);
    void selectedBrushChanged(const QBrush& selectedBrush);
    void selectedFontChanged(const QFont& selectedFont);
    void selectedTextColorChanged(const QColor& selectedTextColor);
    void titleChanged(const QString& title);

protected:
    // property members:
    QPen mBorderPen, mIconBorderPen;
    QBrush mBrush;
    QFont mFont;
    QColor mTextColor;
    QSize mIconSize;
    int mIconTextPadding;
    SelectableParts mSelectedParts, mSelectableParts;
    QPen mSelectedBorderPen, mSelectedIconBorderPen;
    QBrush mSelectedBrush;
    QFont mSelectedFont;
    QColor mSelectedTextColor;

    // reimplemented virtual methods:
    virtual void parentPlotInitialized(QCustomPlot* parentPlot) override;
    virtual void initializeOwnedParts(QCustomPlot* parentPlot) override;
    virtual void leaveThePlot() override;
    //! A legend holds its rows and nothing else: an item of another kind is refused, one misuse.
    [[nodiscard]] virtual bool admitsElement(const QCPLayoutElement* element) const override;
    //! An item leaving can take the last selected one with it: selectedParts may move.
    virtual void elementLeft(QCPLayoutElement* element) override;
    [[nodiscard]] virtual QCP::Interaction selectionCategory() const override;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;
    virtual void layoutChildren() override;
    // events:
    virtual void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                             bool* selectionStateChanged) override;
    virtual void deselectEvent(bool* selectionStateChanged) override;

    // non-virtual methods:
    [[nodiscard]] QPen getBorderPen() const;
    [[nodiscard]] QBrush getBrush() const;

private:
    Q_DISABLE_COPY_MOVE(QCPLegend)

    void followTheme(const QCPTheme& theme) override;
    void writeTextColor(const QColor& color);
    void writeSelectedTextColor(const QColor& color);

    //! Signals selectionChanged when an item's selection, or an item leaving, moved selectedParts.
    void noteItemSelection();
    bool mApplyingSelection = false; // setSelectedParts deselects the items and signals once

    // The rows raw: the legend's own setters and selection passes loop over them.
    [[nodiscard]] QCPLegendItem* itemRaw(int index) const;

    [[nodiscard]] QSize titleSize() const;
    void announceTitle();
    void makeTitle(const QString& text);
    void styleTitle();
    QPointer<QCPTextElement> mTitle;
    QCPTextStyle mTitleStyle;
    QString mPendingTitle; // set before the legend had a plot to make the element in

    friend class QCustomPlot;
    struct Grab
    {
        QPointF offset; // of the mouse from the corner of the legend
        bool moves = false;
    };
    Placement mPlacement = Placement::Fixed;
    bool mDraggable = false;
    bool mTogglesPlottables = false;
    std::optional<Grab> mGrab;

    //! The inset layout it can move in, null in a layout of another kind.
    [[nodiscard]] QCPLayoutInset* insetRaw() const;
    [[nodiscard]] int indexIn(const QCPLayoutInset& inset) const;
    void moveCornerTo(const QPointF& corner);
    void mousePressEvent(QMouseEvent* event, const QVariant& details) override;
    void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos) override;
    void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos) override;

    friend class QCPLegendItem;
    friend class QCPPlottable; // walks the rows raw when a name change marks them
};
Q_DECLARE_OPERATORS_FOR_FLAGS(QCPLegend::SelectableParts)

// The handle of a legend; the plot's default one is wrapped with qcp::makeHandle<QCPLegendOps<QCPLegend>>(plot.legend).
template <typename T, typename Self>
class QCPLegendOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPLegendOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPLegendOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setPlacement(QCPLegend::Placement placement)
    {
        return this->apply([&](T& p) { p.setPlacement(placement); });
    }
    Ret setDraggable(bool draggable)
    {
        return this->apply([&](T& p) { p.setDraggable(draggable); });
    }
    Ret setTogglesPlottables(bool toggles)
    {
        return this->apply([&](T& p) { p.setTogglesPlottables(toggles); });
    }
    Ret setBorderPen(const QPen& pen)
    {
        return this->apply([&](T& p) { p.setBorderPen(pen); });
    }
    Ret setBrush(const QBrush& brush)
    {
        return this->apply([&](T& p) { p.setBrush(brush); });
    }
    Ret setFont(const QFont& font)
    {
        return this->apply([&](T& p) { p.setFont(font); });
    }
    Ret setTextColor(const QColor& color)
    {
        return this->apply([&](T& p) { p.setTextColor(color); });
    }
    Ret setIconSize(const QSize& size)
    {
        return this->apply([&](T& p) { p.setIconSize(size); });
    }
    Ret setIconTextPadding(const QCP::PixelLength& padding)
    {
        return this->apply([&](T& p) { p.setIconTextPadding(padding); });
    }
    Ret setIconBorderPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setIconBorderPen(pen); });
    }
    Ret setSelectableParts(const QCPLegend::SelectableParts& selectableParts)
    {
        return this->apply([&](T& o) { o.setSelectableParts(selectableParts); });
    }
    Ret setSelectedParts(const QCPLegend::SelectableParts& selectedParts)
    {
        return this->apply([&](T& o) { o.setSelectedParts(selectedParts); });
    }
    Ret setSelectedBorderPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setSelectedBorderPen(pen); });
    }
    Ret setSelectedIconBorderPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setSelectedIconBorderPen(pen); });
    }
    Ret setSelectedBrush(const QBrush& brush)
    {
        return this->apply([&](T& o) { o.setSelectedBrush(brush); });
    }
    Ret setSelectedFont(const QFont& font)
    {
        return this->apply([&](T& o) { o.setSelectedFont(font); });
    }
    Ret setSelectedTextColor(const QColor& color)
    {
        return this->apply([&](T& o) { o.setSelectedTextColor(color); });
    }
    Ret setTitle(const QString& title)
    {
        return this->apply([&](T& o) { o.setTitle(title); });
    }
    Ret setTitle(const QString& title, const QCPTextStyle& style)
    {
        return this->apply([&](T& o) { o.setTitle(title, style); });
    }
};

#endif // QCP_LAYOUTELEMENT_LEGEND_H
