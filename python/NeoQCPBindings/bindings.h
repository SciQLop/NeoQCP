// The shiboken input header: the slice's whole world through the umbrella header.
// NeoQCP's headers do not reference BINDINGS_H, so nothing needs predefining here.
#ifndef NEOQCP_BINDINGS_H
#define NEOQCP_BINDINGS_H

#ifdef QCP_SHIBOKEN_GENERATOR
// Out of the way of the plain classes of glue-feeds.h.
#define QCPBarsFeed QCPBarsFeedTemplate
#define QCPCurveFeed QCPCurveFeedTemplate
#define QCPFinancialFeed QCPFinancialFeedTemplate
#define QCPStatisticalBoxFeed QCPStatisticalBoxFeedTemplate
#define QCPPolarGraphFeed QCPPolarGraphFeedTemplate
#define QCPPolarBarsFeed QCPPolarBarsFeedTemplate
#define QCPErrorBarsFeed QCPErrorBarsFeedTemplate
#define QCPHistogramFeed QCPHistogramFeedTemplate
#define QCPStackedAreasFeed QCPStackedAreasFeedTemplate
#define QCPEventsFeed QCPEventsFeedTemplate
#define QCPBubblesFeed QCPBubblesFeedTemplate
#define QCPViolinFeed QCPViolinFeedTemplate
#define QCPVectorFieldFeed QCPVectorFieldFeedTemplate
// QtWidgets/QtWidgets, not <QtWidgets>: Homebrew's pkg-config adds -I<libdir>/QtWidgets.framework, where
// <QtWidgets> is the library binary.
#include <QtWidgets/QtWidgets>
// QCPPlottable1D is its own base for the parser (plottable1d.h), without the 1D interface: its subclasses then
// override nothing.
#define override
#endif
#include <qcustomplot.h>

// The owned-object conversions (glue.h) every wrapper uses: parts cross to Python through them.
#include "glue.h"

// The data glue (glue-data.h): column reads, sources, positions and keyword arguments; after qcustomplot.h, which they use.
#include "glue-data.h"
// The binding-side QCPGraphPlottable1D subclass (add-functions cannot attach to a typedef-type).
#include "glue-plottables.h"
// The feeds that are names of a template in C++, as classes for shiboken.
#include "glue-feeds.h"
#include "glue-draw.h"

// The axis glue (glue-axes.h): tickers shared with Python and the callables of a linked axis.
#include "glue-axes.h"

// The custom mapping glue (glue-mapping.h): numpy views and shared Python mappings for transforms.
#include "glue-mapping.h"

// The coordinate-system glue (glue-systems.h): systems made in Python and rectangles that create them.
#include "glue-systems.h"

// The ticker glue (glue-tickers.h): validated Python ticker hook results and frame fallbacks.
#include "glue-tickers.h"

// The label-renderer glue (glue-renderer.h): painter lifetime and the default renderer.
#include "glue-renderer.h"

// QCustomPlot overrides render/initialize/executeRenderPass with QRhiCommandBuffer
// pointers, but core.h only forward-declares QRhiCommandBuffer. shiboken needs the
// real class definition in the code model to bind those methods. Pulling the QRhi
// interface in here does not change any NeoQCP header: the QRhi types stay
// private (opaque) in PySide's own typesystem, so no extra bindings are generated
// for them. <rhi/qrhi.h> is how core.cpp itself includes it (resolved through the
// versioned QtGui include dir, like every other Qt header in this build).
#include <rhi/qrhi.h>

#endif
