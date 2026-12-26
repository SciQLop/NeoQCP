#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QInputDialog>
#include "qcustomplot.h"

namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow
{
  Q_OBJECT
  
public:
  explicit MainWindow(QWidget *parent = 0);
  ~MainWindow();

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
  void axisLabelDoubleClick(QCPAxis* axis, QCPAxis::SelectablePart part);
  void selectionChanged();
  void addRandomGraph();
  void removeSelectedGraph();
  void removeAllGraphs();
  void contextMenuRequest(QPoint pos);
  void graphClicked(QCPPlottable *plottable, qsizetype dataIndex);
  
private:
  void limitDragToSelectedAxis();
  void limitZoomToSelectedAxis();
  Ui::MainWindow *ui;
};

#endif // MAINWINDOW_H
