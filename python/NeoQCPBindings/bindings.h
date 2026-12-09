// The shiboken input header: the slice's whole world through the umbrella header.
// NeoQCP's headers do not reference BINDINGS_H, so nothing needs predefining here.
#ifndef NEOQCP_BINDINGS_H
#define NEOQCP_BINDINGS_H

#include <qcustomplot.h>

// The owned-object conversions (glue.h) every wrapper uses: parts cross to Python through them.
#include "glue.h"

// The numeric column reads (glue-buffers.h, glue-columns.h, glue-colormap.h) and the argument readers
// (glue-positions.h, glue-arguments.h, glue-intervals.h) for the plot data calls; after qcustomplot.h, which they use.
#include "glue-buffers.h"
#include "glue-columns.h"
#include "glue-colormap.h"
#include "glue-positions.h"
#include "glue-arguments.h"
#include "glue-intervals.h"

// The axis glue (glue-axes.h): tickers shared with Python and the callables of a linked axis.
#include "glue-axes.h"

// QCustomPlot overrides render/initialize/executeRenderPass with QRhiCommandBuffer
// pointers, but core.h only forward-declares QRhiCommandBuffer. shiboken needs the
// real class definition in the code model to bind those methods. Pulling the QRhi
// interface in here does not change any NeoQCP header: the QRhi types stay
// private (opaque) in PySide's own typesystem, so no extra bindings are generated
// for them. <rhi/qrhi.h> is how core.cpp itself includes it (resolved through the
// versioned QtGui include dir, like every other Qt header in this build).
#include <rhi/qrhi.h>

#endif
