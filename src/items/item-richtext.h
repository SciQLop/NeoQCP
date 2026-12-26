#ifndef QCP_ITEM_RICHTEXT_H
#define QCP_ITEM_RICHTEXT_H

#include "../handle-fwd.h"
#include "../coords.h"
#include "item-text.h"
#include <QTextDocument>

class QCPPainter;

class QCP_LIB_DECL QCPItemRichText : public QCPItemText
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemRichText)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(
        QCP::PixelLength cornerRadius READ cornerRadius WRITE setCornerRadius NOTIFY cornerRadiusChanged)
    /// \endcond
    Q_PROPERTY(QString html READ html WRITE setHtml NOTIFY htmlChanged)

public:
    template <typename T>
    using OpsFor = QCPItemRichTextOps<T>;

    QCPItemRichText();
    virtual ~QCPItemRichText() override;

    [[nodiscard]] QString html() const { return mHtml; }
    void setHtml(const QString& html);
    void clearHtml();

    [[nodiscard]] QCP::PixelLength cornerRadius() const { return QCP::PixelLength { mCornerRadius }; }

    void setCornerRadius(QCP::PixelLength radius);

    [[nodiscard]] QSizeF contentSize() const { return mBoundingRect.size().grownBy(mPadding); }

signals:
    void htmlChanged(const QString& html);
    void cornerRadiusChanged(QCP::PixelLength cornerRadius);

protected:
    void draw(QCPDrawContext& context) const override;
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;
    [[nodiscard]] QPolygonF anchorPolygon() const override;

private:
    void drawHtml(QCPPainter& painter) const;
    QRectF computeDrawRect(const QPointF& pos) const;

    QString mHtml;
    mutable QTextDocument mDoc;
    mutable QRectF mBoundingRect;
    bool mUseHtml = false;
    double mCornerRadius = 0;
};

// The fluent handle of a QCPItemRichText; see QCPItemOps for the subclass contract.
template <typename T, typename Self>
class QCPItemRichTextOps : public QCPItemTextOps<T, qcp::OpsRet<Self, QCPItemRichTextOps<T>>>
{
    // A rich text item is a text item: it keeps the text setters and the position.
    using Base = QCPItemTextOps<T, qcp::OpsRet<Self, QCPItemRichTextOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setHtml(const QString& html)
    {
        return this->apply([&](T& o) { o.setHtml(html); });
    }
};

#endif // QCP_ITEM_RICHTEXT_H
