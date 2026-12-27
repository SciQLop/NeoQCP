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

#ifndef QCP_LABELPAINTER_H
#define QCP_LABELPAINTER_H

#include "../global.h"
#include "../vector2d.h"
#include <QPolygonF>

class QCPPainter;
class QCustomPlot;

class QCPLabelPainterPrivate
{
    Q_GADGET

public:
    /*!
      TODO
    */
    enum AnchorMode
    {
        amRectangular ///<
        ,
        amSkewedUpright ///<
        ,
        amSkewedRotated ///<
    };
    Q_ENUM(AnchorMode)

    /*!
      TODO
    */
    enum AnchorReferenceType
    {
        artNormal ///<
        ,
        artTangent ///<
    };
    Q_ENUM(AnchorReferenceType)

    /*!
      TODO
    */
    enum AnchorSide
    {
        asLeft ///<
        ,
        asRight ///<
        ,
        asTop ///<
        ,
        asBottom ///<
        ,
        asTopLeft,
        asTopRight,
        asBottomRight,
        asBottomLeft
    };
    Q_ENUM(AnchorSide)

    explicit QCPLabelPainterPrivate(QCustomPlot* parentPlot);
    virtual ~QCPLabelPainterPrivate();

    // setters:
    void setAnchorSide(AnchorSide side);
    void setAnchorMode(AnchorMode mode);
    void setAnchorReference(const QPointF& pixelPoint);
    void setAnchorReferenceType(AnchorReferenceType type);
    void setFont(const QFont& font);
    void setColor(const QColor& color);
    void setPadding(int padding);
    void setRotation(double rotation);
    void setSubstituteExponent(bool enabled);
    void setMultiplicationSymbol(QChar symbol);
    void setAbbreviateDecimalPowers(bool enabled);
    void setCacheSize(int labelCount);

    // getters:
    [[nodiscard]] AnchorMode anchorMode() const { return mAnchorMode; }

    [[nodiscard]] AnchorSide anchorSide() const { return mAnchorSide; }

    [[nodiscard]] QPointF anchorReference() const { return mAnchorReference; }

    [[nodiscard]] AnchorReferenceType anchorReferenceType() const { return mAnchorReferenceType; }

    [[nodiscard]] QFont font() const { return mFont; }

    [[nodiscard]] QColor color() const { return mColor; }

    [[nodiscard]] int padding() const { return mPadding; }

    [[nodiscard]] double rotation() const { return mRotation; }

    [[nodiscard]] bool substituteExponent() const { return mSubstituteExponent; }

    [[nodiscard]] QChar multiplicationSymbol() const { return mMultiplicationSymbol; }

    [[nodiscard]] bool abbreviateDecimalPowers() const { return mAbbreviateDecimalPowers; }

    [[nodiscard]] int cacheSize() const;

    // virtual int size() const;

    // non-property methods:
    //! Draws one label at \a tickPos and returns the rect it covers, in pixels.
    [[nodiscard]] QPolygonF drawTickLabel(QCPPainter* painter, const QPointF& tickPos,
                                          const QString& text);
    void clearCache();
    //! The plot whose pixel ratio and hints this painter reads: a taken area brings it to another
    //! one, and the cached labels were measured for the old one.
    void setParentPlot(QCustomPlot* parentPlot);

    // constants that may be used with setMultiplicationSymbol:
    static const QChar SymbolDot;
    static const QChar SymbolCross;

protected:
    struct CachedLabel
    {
        QPoint offset;
        QPixmap pixmap;
        QPolygonF shape; // in the label anchor's coordinates
    };

    struct LabelData
    {
        AnchorSide side;
        double rotation; // angle in degrees
        QTransform transform; // the transform about the label anchor which is at (0, 0). Does not
                              // contain final absolute x/y positioning on the plot/axis
        QString basePart, expPart, suffixPart;
        QRect baseBounds, expBounds, suffixBounds;
        QRect totalBounds; // is in a coordinate system where label top left is at (0, 0)
        QRect rotatedTotalBounds; // is in a coordinate system where the label anchor is at (0, 0)
        QFont baseFont, expFont;
        QColor color;
    };

    // property members:
    AnchorMode mAnchorMode;
    AnchorSide mAnchorSide;
    QPointF mAnchorReference;
    AnchorReferenceType mAnchorReferenceType;
    QFont mFont;
    QColor mColor;
    int mPadding;
    double mRotation; // this is the rotation applied uniformly to all labels, not the heterogeneous
                      // rotation in amCircularRotated mode
    bool mSubstituteExponent;
    QChar mMultiplicationSymbol;
    bool mAbbreviateDecimalPowers;
    // non-property members:
    QCustomPlot* mParentPlot;
    QByteArray mLabelParameterHash; // to determine whether mLabelCache needs to be cleared due to
                                    // changed parameters
    QCache<QString, CachedLabel> mLabelCache;
    QRect mAxisSelectionBox, mTickLabelsSelectionBox, mLabelSelectionBox;
    int mLetterCapHeight, mLetterDescent;
    QFont mCachedMetricsFont;
    QFontMetrics mCachedFontMetrics {QFont()};

    // introduced virtual methods:
    [[nodiscard]] virtual QPolygonF drawLabelMaybeCached(QCPPainter* painter, const QFont& font,
                                      const QColor& color, const QPointF& pos, AnchorSide side,
                                      double rotation, const QString& text);
    void dropStaleLabels();
    [[nodiscard]] virtual QByteArray generateLabelParameterHash()
        const; // TODO: get rid of this in favor of invalidation flag upon setters?

    // non-virtual methods:
    QPointF getAnchorPos(const QPointF& tickPos);
    void drawText(QCPPainter* painter, const QPointF& pos, const LabelData& labelData) const;
    [[nodiscard]] LabelData getTickLabelData(const QFont& font, const QColor& color, double rotation,
                               AnchorSide side, const QString& text);
    [[nodiscard]] const QFontMetrics& fontMetricsFor(const QFont& font);
    void applyAnchorTransform(LabelData& labelData) const;
    // void getMaxTickLabelSize(const QFont &font, const QString &text, QSize *tickLabelsSize)
    // const;
    [[nodiscard]] CachedLabel* createCachedLabel(const LabelData& labelData) const;
    [[nodiscard]] QByteArray cacheKey(const QString& text, const QColor& color, double rotation,
                        AnchorSide side) const;
    [[nodiscard]] AnchorSide skewedAnchorSide(const QPointF& tickPos, double sideExpandHorz,
                                double sideExpandVert) const;
    [[nodiscard]] AnchorSide rotationCorrectedSide(AnchorSide side, double rotation) const;
    void analyzeFontMetrics();
};


#endif // QCP_LABELPAINTER_H
