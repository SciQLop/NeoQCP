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

#ifndef QCP_LAYOUTELEMENT_TEXTELEMENT_H
#define QCP_LAYOUTELEMENT_TEXTELEMENT_H

#include "../handle-fwd.h"
#include "../global.h"
#include "../layer.h"
#include "../layout.h"

class QCPPainter;
class QCustomPlot;

class QCP_LIB_DECL QCPTextElement : public QCPLayoutElement
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY textColorChanged)
    Q_PROPERTY(
        QFont selectedFont READ selectedFont WRITE setSelectedFont NOTIFY selectedFontChanged)
    Q_PROPERTY(QColor selectedTextColor READ selectedTextColor WRITE setSelectedTextColor NOTIFY
                   selectedTextColorChanged)
    Q_PROPERTY(
        QCP::SelectionType selectable READ selectable WRITE setSelectable NOTIFY selectableChanged)
    Q_PROPERTY(bool selected READ selected WRITE setSelected NOTIFY selectionChanged)
    Q_PROPERTY(int textFlags READ textFlags WRITE setTextFlags NOTIFY textFlagsChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPTextElementOps<T>;

    explicit QCPTextElement(QCustomPlot* parentPlot);
    QCPTextElement(QCustomPlot* parentPlot, const QString& text);
    QCPTextElement(QCustomPlot* parentPlot, const QString& text, double pointSize);
    QCPTextElement(QCustomPlot* parentPlot, const QString& text, const QString& fontFamily,
                   double pointSize);
    QCPTextElement(QCustomPlot* parentPlot, const QString& text, const QFont& font);

    // getters:
    [[nodiscard]] QString text() const { return mText; }

    [[nodiscard]] int textFlags() const { return mTextFlags; }

    [[nodiscard]] QFont font() const { return mFont; }

    [[nodiscard]] QColor textColor() const { return mTextColor; }

    [[nodiscard]] QFont selectedFont() const { return mSelectedFont; }

    [[nodiscard]] QColor selectedTextColor() const { return mSelectedTextColor; }

    [[nodiscard]] QCP::SelectionType selectable() const { return mSelectable ? QCP::stWhole : QCP::stNone; }

    [[nodiscard]] bool selected() const { return mSelected; }

    // setters:
    void setText(const QString& text);
    void setTextFlags(int flags);
    void setFont(const QFont& font);
    void setTextColor(const QColor& color);
    void setSelectedFont(const QFont& font);
    void setSelectedTextColor(const QColor& color);
    Q_SLOT void setSelectable(QCP::SelectionType selectable);
    Q_SLOT void setSelected(bool selected);

    // reimplemented virtual methods:
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;
    virtual void mousePressEvent(QMouseEvent* event, const QVariant& details) override;
    virtual void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void mouseDoubleClickEvent(QMouseEvent* event, const QVariant& details) override;

signals:
    void selectionChanged();
    void selectableChanged();
    void clicked(QMouseEvent* event);
    void doubleClicked(QMouseEvent* event);
    void textChanged(const QString& text);
    void fontChanged(const QFont& font);
    void textColorChanged(const QColor& textColor);
    void selectedFontChanged(const QFont& selectedFont);
    void selectedTextColorChanged(const QColor& selectedTextColor);
    void textFlagsChanged(int textFlags);

protected:
    // An override must call this one, as QCustomPlot::connectNotify says.
    void connectNotify(const QMetaMethod& signal) override;
    // property members:
    QString mText;
    int mTextFlags;
    QFont mFont;
    QColor mTextColor;
    QFont mSelectedFont;
    QColor mSelectedTextColor;
    QRect mTextBoundingRect;
    bool mSelectable, mSelected;

    // reimplemented virtual methods:
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;
    [[nodiscard]] virtual QSize minimumOuterSizeHint() const override;
    [[nodiscard]] virtual QSize maximumOuterSizeHint() const override;
    // events:
    virtual void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                             bool* selectionStateChanged) override;
    virtual void deselectEvent(bool* selectionStateChanged) override;

    // non-virtual methods:
    [[nodiscard]] QFont mainFont() const;
    [[nodiscard]] QColor mainTextColor() const;

private:
    Q_DISABLE_COPY_MOVE(QCPTextElement)

    void followTheme(const QCPTheme& theme) override;
    //! Draws in \a color, unless the user gave the element a colour of its own.
    void followColor(const QColor& color);
    //! The title of a rect or of a legend: its owner says which colour it follows.
    bool mIsATitle = false;

    friend class QCPAxisRect;
    friend class QCPLegend;
};


// The handle of a text element: created in the layout by QCustomPlot::add<QCPTextElement>(row, column, text).
template <typename T, typename Self>
class QCPTextElementOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPTextElementOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPTextElementOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setText(const QString& text)
    {
        return this->apply([&](T& p) { p.setText(text); });
    }
    Ret setTextFlags(int flags)
    {
        return this->apply([&](T& p) { p.setTextFlags(flags); });
    }
    Ret setFont(const QFont& font)
    {
        return this->apply([&](T& p) { p.setFont(font); });
    }
    Ret setTextColor(const QColor& color)
    {
        return this->apply([&](T& p) { p.setTextColor(color); });
    }
    Ret setSelectedFont(const QFont& font)
    {
        return this->apply([&](T& o) { o.setSelectedFont(font); });
    }
    Ret setSelectedTextColor(const QColor& color)
    {
        return this->apply([&](T& o) { o.setSelectedTextColor(color); });
    }
    Ret setSelectable(QCP::SelectionType selectable)
    {
        return this->apply([&](T& o) { o.setSelectable(selectable); });
    }
    Ret setSelected(bool selected)
    {
        return this->apply([&](T& o) { o.setSelected(selected); });
    }
};

#endif // QCP_LAYOUTELEMENT_TEXTELEMENT_H
