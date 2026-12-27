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

#ifndef QCP_SELECTIONRECT_H
#define QCP_SELECTIONRECT_H

#include "axis/range.h"
#include "global.h"
#include "layer.h"

class QCPAxis;

class QCP_LIB_DECL QCPSelectionRect : public QCPLayerable
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPSelectionRect)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(QBrush brush READ brush WRITE setBrush NOTIFY brushChanged)
    /// \endcond

public:
    explicit QCPSelectionRect(QCustomPlot* parentPlot);
    virtual ~QCPSelectionRect() override;

    // getters:
    [[nodiscard]] QRect rect() const { return mRect; }

    [[nodiscard]] QCPRange range(const QCPAxis* axis) const;

    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] QBrush brush() const { return mBrush; }

    [[nodiscard]] bool isActive() const { return mActive; }

    // setters:
    void setPen(const QPen& pen);
    void setBrush(const QBrush& brush);

    // non-property methods:
    Q_SLOT void cancel();

signals:
    void started(QMouseEvent* event);
    void changed(const QRect& rect, QMouseEvent* event);
    void canceled(const QRect& rect, QInputEvent* event);
    void accepted(const QRect& rect, QMouseEvent* event);
    void penChanged(const QPen& pen);
    void brushChanged(const QBrush& brush);

protected:
    // An override must call this one, as QCustomPlot::connectNotify says.
    void connectNotify(const QMetaMethod& signal) override;
    // property members:
    QRect mRect;
    QPen mPen;
    QBrush mBrush;
    // non-property members:
    bool mActive;

    // introduced virtual methods:
    virtual void startSelection(QMouseEvent* event);
    virtual void moveSelection(QMouseEvent* event);
    virtual void endSelection(QMouseEvent* event);
    virtual void keyPressEvent(QKeyEvent* event);
    void cancelWith(QInputEvent* event);

    // reimplemented virtual methods
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;

private:
    void followTheme(const QCPTheme& theme) override;

    friend class QCustomPlot;
};

#endif // QCP_SELECTIONRECT_H
