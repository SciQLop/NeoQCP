#ifndef QCP_HANDLE_FWD_H
#define QCP_HANDLE_FWD_H

// The one declaration of every fluent ops class template, with its default argument: this is the
// only place the default appears, so a header can name a handle type without completing it and
// without closing an include cycle. A definition repeats the template head without the default
// (see handle-ops.h for the two bases, the family headers for the rest).

template <typename T, typename Self = void>
class QCPObjectOps;
template <typename T, typename Self = void>
class QCPLayerableOps;

template <typename T, typename Self = void>
class QCPAxisOps;
template <typename T, typename Self = void>
class QCPAxisRectOps;
template <typename T, typename Self = void>
class QCPBarsGroupOps;
template <typename T, typename Self = void>
class QCPBarsOps;
template <typename T, typename Self = void>
class QCPBubblesOps;
template <typename T, typename Self = void>
class QCPColorMapOps;
template <typename T, typename Self = void>
class QCPColorScaleOps;
template <typename T, typename Self = void>
class QCPCurveOps;
template <typename T, typename Self = void>
class QCPErrorBarsOps;
template <typename T, typename Self = void>
class QCPEventsOps;
template <typename T, typename Self = void>
class QCPFinancialOps;
template <typename T, typename Self = void>
class QCPGraphOps;
template <typename T, typename Self = void>
class QCPGridOps;
template <typename T, typename Self = void>
class QCPHistogram2DOps;
template <typename T, typename Self = void>
class QCPHistogramOps;
template <typename T, typename Self = void>
class QCPIntervalsOps;
template <typename T, typename Self = void>
class QCPItemBracketOps;
template <typename T, typename Self = void>
class QCPItemCurveOps;
template <typename T, typename Self = void>
class QCPItemEllipseOps;
template <typename T, typename Self = void>
class QCPItemLineOps;
template <typename T, typename Self = void>
class QCPItemOps;
template <typename T, typename Self = void>
class QCPItemPixmapOps;
template <typename T, typename Self = void>
class QCPItemRectOps;
template <typename T, typename Self = void>
class QCPItemRichTextOps;
template <typename T, typename Self = void>
class QCPItemRSpanOps;
template <typename T, typename Self = void>
class QCPItemSpanOps;
template <typename T, typename Self = void>
class QCPItemStraightLineOps;
template <typename T, typename Self = void>
class QCPItemTextOps;
template <typename T, typename Self = void>
class QCPItemTracerOps;
template <typename T, typename Self = void>
class QCPLegendOps;
template <typename T, typename Self = void>
class QCPPlottableGroupOps;
template <typename T, typename Self = void>
class QCPPlottableOps;
template <typename T, typename Self = void>
class QCPPolarAreaOps;
template <typename T, typename Self = void>
class QCPPolarAxisAngularOps;
template <typename T, typename Self = void>
class QCPPolarAxisRadialOps;
template <typename T, typename Self = void>
class QCPPolarGraphOps;
template <typename T, typename Self = void>
class QCPHexbinOps;
template <typename T, typename Self = void>
class QCPTriangleMapOps;
template <typename T, typename Self = void>
class QCPPolarBarsOps;
template <typename T, typename Self = void>
class QCPPolarColorMapOps;
template <typename T, typename Self = void>
class QCPPolarGridOps;
template <typename T, typename Self = void>
class QCPStackedAreasOps;
template <typename T, typename Self = void>
class QCPStatisticalBoxOps;
template <typename T, typename Self = void>
class QCPStreamlinesOps;
template <typename T, typename Self = void>
class QCPTextElementOps;
template <typename T, typename Self = void>
class QCPVectorFieldOps;
template <typename T, typename Self = void>
class QCPViolinOps;
template <typename T, typename Self = void>
class QCPWaterfallGraphOps;

#endif // QCP_HANDLE_FWD_H
