// The live plot of the gallery page: one user-guide snippet at a time. The list, the search and the code around
// it are the page's own (gallery.js), which calls the functions bound at the end.
#include "snippets.h"

#include <QApplication>
#include <QTimer>
#include <QVBoxLayout>

#include <emscripten/bind.h>

#include <memory>
#include <string>

std::vector<DocSnippet>& doc_snippets()
{
    static std::vector<DocSnippet> all;
    return all;
}

namespace
{
class Stage : public QWidget
{
public:
    Stage()
    {
        // An empty plot before the first show, so the window composites through QRhi from the
        // start: switching a shown window to QRhi loses the WebGL context. The page asks for the
        // real one once the window has its real size, which some plots (the orbit's 1:1 axes) depend on.
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        newPlot();
    }

    void show_snippet(const std::string& name)
    {
        mName = name;
        newPlot();
        layout()->activate();
        mPlot->setViewport(mPlot->rect()); // its resize event only comes once shown
        for (const auto& snippet : doc_snippets())
            if (mName == snippet.name)
                snippet.draw(mPlot.get());
        // A snippet may have set its own interactions; every plot here can be explored, with
        // pan, wheel zoom and trackpad gestures.
        mPlot->setInteractions(mPlot->interactions() | QCP::iRangeDrag | QCP::iRangeZoom
                               | QCP::iGestures | QCP::iSelectPlottables | QCP::iSelectLegend);
        mPlot->replot();
    }

    void set_dark(bool dark)
    {
        mDark = dark;
        if (!mName.empty())
            show_snippet(mName);
    }

    void reset_view() { mPlot->resetView(); }

private:
    //! The theme comes before the snippet: one that sets its own keeps it.
    void newPlot()
    {
        mPlot = std::make_unique<QCustomPlot>();
        if (mDark)
            mPlot->setTheme(QCPTheme::dark(mPlot.get()));
        layout()->addWidget(mPlot.get());
    }

    std::unique_ptr<QCustomPlot> mPlot;
    std::string mName;
    bool mDark = false;
};

Stage* stage = nullptr;

//! Runs \a action from Qt's event loop: the page calls from outside it.
template <typename Action>
void later(Action action)
{
    if (stage)
        QTimer::singleShot(0, stage, std::move(action));
}
} // namespace

EMSCRIPTEN_BINDINGS(gallery)
{
    emscripten::function("showPlot", +[](std::string name) { later([name] { stage->show_snippet(name); }); });
    emscripten::function("setDark", +[](bool dark) { later([dark] { stage->set_dark(dark); }); });
    emscripten::function("resetView", +[] { later([] { stage->reset_view(); }); });
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    Stage window;
    stage = &window;
    window.setWindowState(Qt::WindowFullScreen);
    window.show();
    const int result = app.exec();
    stage = nullptr;
    return result;
}
