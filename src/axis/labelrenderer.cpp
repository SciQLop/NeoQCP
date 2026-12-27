#include "labelrenderer.h"

#include "../painting/painter.h"

#if NEOQCP_WITH_LATEX
#  include "latexlabelrenderer.h"
#endif

#include <QFontMetrics>

namespace
{
class QCPPlainLabelRenderer final : public QCPLabelRenderer
{
public:
    QSize measure(const QFont& font, const QString& text) const override
    {
        return QCP::paintedMetrics(font).boundingRect(0, 0, 0, 0, Qt::TextDontClip, text).size();
    }

    void draw(QCPPainter* painter, const QRect& rect, const QFont& font, const QColor& color,
              const QString& text, int flags) const override
    {
        painter->setFont(font);
        painter->setPen(QPen(color));
        painter->drawText(rect, flags, text);
    }

    QString elide(const QFont& font, const QString& text, int width) const override
    {
        return plainElide(font, text, width);
    }
};

std::shared_ptr<QCPLabelRenderer> builtInDefault()
{
#if NEOQCP_WITH_LATEX
    return QCPLatexLabelRenderer::instance();
#else
    return QCPLabelRenderer::plainRenderer();
#endif
}

// Never destroyed, like the built-in renderers: a plot that outlives main() still finds its default.
std::shared_ptr<QCPLabelRenderer>& installedDefault()
{
    static auto& installed = *new std::shared_ptr<QCPLabelRenderer>(builtInDefault());
    return installed;
}
}

std::shared_ptr<QCPLabelRenderer> QCPLabelRenderer::plainRenderer()
{
    static const auto& plain = *new std::shared_ptr<QCPLabelRenderer>(new QCPPlainLabelRenderer);
    return plain;
}

std::shared_ptr<QCPLabelRenderer> QCPLabelRenderer::defaultRenderer()
{
    return installedDefault();
}

void QCPLabelRenderer::setDefaultRenderer(std::shared_ptr<QCPLabelRenderer> renderer)
{
    installedDefault() = renderer ? std::move(renderer) : plainRenderer();
}

QSize QCPLabelRenderer::measureWith(const QCPLabelRenderer* renderer, const QFont& font,
                                    const QString& text)
{
    if (renderer)
        return renderer->measure(font, text);
    return QCP::paintedMetrics(font).boundingRect(0, 0, 0, 0, Qt::TextDontClip, text).size();
}

QString QCPLabelRenderer::plainElide(const QFont& font, const QString& text, int width)
{
    // Middle: a label's start names the quantity and its end holds the unit.
    return QCP::paintedMetrics(font).elidedText(text, Qt::ElideMiddle, width);
}

QString QCPLabelRenderer::elideWith(const QCPLabelRenderer* renderer, const QFont& font,
                                    const QString& text, int width)
{
    if (renderer)
        return renderer->elide(font, text, width);
    return plainElide(font, text, width);
}

QRect QCPLabelRenderer::measureRectWith(const QCPLabelRenderer* renderer, const QFont& font,
                                        const QString& text, int flags)
{
    if (!renderer)
        return QCP::paintedMetrics(font).boundingRect(0, 0, 0, 0, flags, text);

    const QSize size = renderer->measure(font, text);
    QRect rect(QPoint(0, 0), size);
    if (flags & Qt::AlignHCenter)
        rect.moveLeft(-size.width() / 2);
    else if (flags & Qt::AlignRight)
        rect.moveLeft(-size.width());
    if (flags & Qt::AlignVCenter)
        rect.moveTop(-size.height() / 2);
    else if (flags & Qt::AlignBottom)
        rect.moveTop(-size.height());
    return rect;
}

void QCPLabelRenderer::drawWith(const QCPLabelRenderer* renderer, QCPPainter* painter,
                                const QRect& rect, const QFont& font, const QColor& color,
                                const QString& text, int flags)
{
    if (renderer)
    {
        renderer->draw(painter, rect, font, color, text, flags);
        return;
    }
    painter->setFont(font);
    painter->setPen(QPen(color));
    painter->drawText(rect, flags, text);
}
