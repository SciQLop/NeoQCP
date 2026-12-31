#include <QtTest/QtTest>
#include <QtWidgets/qtestsupport_widgets.h>
#include "qcustomplot.h"
#include "painting/paintbuffer-pixmap.h"
#include "painting/rhi-utils.h"

class TestPaintBuffer : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void contentDirty_newBufferIsDirty();
    void contentDirty_resetAfterReplot();
    void contentDirty_setOnResize();
    void contentDirty_setOnInvalidation();
    void contentDirty_markDirtyLayer();
    void contentDirty_fallbackMarksAllDirty();
    void contentDirty_incrementalReplotSkipsCleanBuffers();
    void contentDirty_incrementalReplotPreservesContent();
    void replotAndExport_smokeTest();
    void replotOnFirstShow_tabWidget();
    void rhi_reallocatedTextureRequiresUpload();
    void rhi_imageBytesMatchTextureChannelOrder();
    void outputClip_coversTheOutputAtFractionalRatios();

    void skipRepaint_multiGraphPanOnly();
    void skipRepaint_disabledWithItems();
    void skipRepaint_disabledOnInvalidation();
    void skipRepaint_bufferNotReuploadedOnPan();

    void setVisible_dirtiesLayerBuffer();
    void bufferedLayerAddedLate_leavesNoStaleAxisLabels();
    void setVisible_noOpWhenUnchanged();
    void axisDelete_dirtiesPlottableLayer();
    void axisDelete_dirtiesItemLayer();

    void colormap_panDirtiesLayerBuffer();
    void colormap_panDirtiesLayerBufferLogY();
    void colormap_stallOffsetOnPan();
    void anEmptyMapsLayerCostsNoBuffer();
    void aReassignedBufferKeepsNoStalePixels();
    void aGrownPlotShowsItsItemsWholeOnTheFirstFrame();
    void aPannedLayerIsClippedToItsAxisRect();
    void colormap_stallOffsetOnLogYPan();
    void colormap_stallOffsetNullOnZoom();
    void colormap_drawSkipsNonOverlappingStaleResample();
    void alignedLinesFillTheSamePixelsAsTheStroker();

private:
    QCustomPlot* mPlot;
};
