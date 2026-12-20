"""QCPPlottable::dataCommitted: new data reaches the model, on the plot's thread."""


def test_data_committed_fires_once_after_set_data(qapp):
    import NeoQCP

    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    fired = []
    graph.dataCommitted.connect(lambda: fired.append(1))
    graph.setData([0.0, 1.0, 2.0], [1.0, 2.0, 3.0])
    qapp.processEvents()
    assert fired == [1]
