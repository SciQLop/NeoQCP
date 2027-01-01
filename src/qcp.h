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

#ifndef QCP_H
#define QCP_H

#include "axis/axis-base.h"
#include "axis/axis.h"
#include "axis/labelrenderer.h"
#if NEOQCP_WITH_LATEX
#  include "axis/latexlabelrenderer.h"
#endif
#include "axis/axisticker.h"
#include "axis/axistickercategory.h"
#include "axis/axistickerdatetime.h"
#include "axis/axistickerfixed.h"
#include "axis/axistickerlog.h"
#include "axis/axistickerpi.h"
#include "axis/axistickersymlog.h"
#include "axis/axistickertext.h"
#include "axis/range.h"
#include "axis/scale.h"
#include "colorgradient.h"
#include "coords.h"
#include "coords-custom.h"
#include "coordinate-system.h"
#include "coordinate-system-polar.h"
#include "theme.h"
#include "misuse.h"
#include "handle.h"
#include "handle-ops.h"
#include "signal-delivery.h"
#include "core.h"
#include "global.h"
#include "items/connector.h"
#include "items/item-mouse-event.h"
#include "items/item.h"
#include "items/item-annotation.h"
#include "items/item-axis-tag.h"
#include "items/item-bracket.h"
#include "items/item-curve.h"
#include "items/item-ellipse.h"
#include "items/item-line.h"
#include "items/item-pixmap.h"
#include "items/item-rect.h"
#include "items/item-straightline.h"
#include "items/item-text.h"
#include "items/item-richtext.h"
#include "items/item-tracer.h"
#include "items/item-rspan.h"
#include "items/item-span.h"
#include "items/item-crosshair.h"
#include "items/item-zoom-indicator.h"
#include "layer.h"
#include "overlay.h"
#include "alignment-group.h"
#include "layout.h"
#include "layoutelements/area.h"
#include "layoutelements/axisrect-grid.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "layoutelements/layoutelement-colorscale.h"
#include "layoutelements/layoutelement-legend.h"
#include "layoutelements/layoutelement-legend-group.h"
#include "layoutelements/layoutelement-legend-intervals.h"
#include "layoutelements/layoutelement-textelement.h"
#include "lineending.h"
#include "painting/paintbuffer.h"
#include "painting/painter.h"
#include "plottables/plottable.h"
#include "plottables/plottable1d.h"
#include "plottables/plottable-bars.h"
#include "plottables/plottable-bubbles.h"
#include "plottables/plottable-colormap.h"
#include "plottables/plottable-colormapped.h"
#include "plottables/plottable-contoured.h"
#include "plottables/plottable-curve.h"
#include "plottables/plottable-errorbar.h"
#include "plottables/plottable-fillbetween.h"
#include "plottables/plottable-events.h"
#include "plottables/plottable-financial.h"
#include "plottables/graph-data.h"
#include "plottables/plottable-graph.h"
#include "plottables/plottable-hexbin.h"
#include "plottables/plottable-trianglemap.h"
#include "plottables/lane-layout.h"
#include "plottables/plottable-intervals.h"
#include "plottables/plottable-group.h"
#include "plottables/plottable-waterfall.h"
#include "plottables/plottable-stackedareas.h"
#include "plottables/plottable-statisticalbox.h"
#include "plottables/plottable-polarbars.h"
#include "plottables/plottable-polarcolormap.h"
#include "plottables/plottable-streamlines.h"
#include "plottables/plottable-vectorfield.h"
#include "plottables/plottable-violin.h"
#include "datasource/datasource-2d.h"
#include "datasource/soa-datasource-2d.h"
#include "datasource/data-feed.h"
#include "datasource/keeper.h"
#include "datasource/datasource.h"
#include "datasource/datasource-ops.h"
#include "datasource/held-rows.h"
#include "datasource/rows.h"
#include "datasource/rows-feed.h"
#include "datasource/growable-datasource.h"
#include "datasource/soa-datasource.h"
#include "datasource/algorithms-2d.h"
#include "datasource/resample.h"
#include "plottables/plottable-histogram2d.h"
#include "plottables/plottable-histogram.h"
#include "construct.h"
#include "layoutelements/axisrect-shortcuts.h"
#include "polar/angularaxis.h"
#include "polar/polar-area.h"
#include "polar/polargraph.h"
#include "polar/polargrid.h"
#include "polar/radialaxis.h"
#include "scatterstyle.h"
#include "selection.h"
#include "selectionrect.h"
#include "data-locator.h"
#include "vector2d.h"

#endif // QCP_H
