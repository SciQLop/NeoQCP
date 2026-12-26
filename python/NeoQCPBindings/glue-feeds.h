// The feeds of the row plottables, the error bars, the histogram and the intervals, as Python sees them. In C++
// most are names of one template, which shiboken cannot bind: the parser-only branch shows it plain classes.
// bindings.h renames the C++ names for the parser, so that these take their place.
#ifndef NEOQCP_BINDINGS_GLUE_FEEDS_H
#define NEOQCP_BINDINGS_GLUE_FEEDS_H

#include <qcustomplot.h>

#ifdef QCP_SHIBOKEN_GENERATOR
#undef QCPBarsFeed
#undef QCPCurveFeed
#undef QCPFinancialFeed
#undef QCPStatisticalBoxFeed
#undef QCPPolarGraphFeed
#undef QCPPolarBarsFeed
#undef QCPErrorBarsFeed
#undef QCPHistogramFeed
#undef QCPStackedAreasFeed
#undef QCPEventsFeed
#undef QCPBubblesFeed
#undef QCPViolinFeed
#undef QCPVectorFieldFeed
class QCPBarsFeed : public QCPDataFeed {};
class QCPCurveFeed : public QCPDataFeed {};
class QCPFinancialFeed : public QCPDataFeed {};
class QCPStatisticalBoxFeed : public QCPDataFeed {};
class QCPPolarGraphFeed : public QCPDataFeed {};
class QCPPolarBarsFeed : public QCPDataFeed {};
class QCPErrorBarsFeed : public QCPDataFeed {};
class QCPHistogramFeed : public QCPDataFeed {};
class QCPStackedAreasFeed : public QCPDataFeed {};
class QCPEventsFeed : public QCPDataFeed {};
class QCPBubblesFeed : public QCPDataFeed {};
class QCPViolinFeed : public QCPDataFeed {};
class QCPVectorFieldFeed : public QCPDataFeed {};
class QCPGraphPlottable1DFeed : public QCPDataFeed {};
#else
using QCPGraphPlottable1DFeed = QCPRowsFeed<QCPPlottable1D<QCPGraphData>>;
#endif

#endif
