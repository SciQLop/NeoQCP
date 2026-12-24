// Sends rows to a graph through a feed, and reads the window from the X server to see when they show.
//
// Usage: graph_stream <rows> [window] [log] [swap] [now] [columns=N] [batches=N]
//
//   window     the oldest rows leave as new ones come
//   log        a logarithmic key axis
//   swap       the graph uses the deferred data swap
//   now        the stream starts right after setData(), without waiting for the graph's summary
//   columns=N  value columns (1)
//   batches=N  batches of 1000 rows, one every 20 ms (250)
//
// The same stream first goes to a control: a graph that keeps 2000 rows, in the same window. It then
// stays there, still, while the big graph gets its stream. One line of results for each.
// The looks before the first one that shows the line do not count: with `now`, the graph has none yet.
// Each batch needs a pixel row of its own: with more than about 900 batches the delays mean nothing.
// Run it alone on the machine, under Xvfb:
//   QT_QPA_PLATFORM=xcb xvfb-run -s "-screen 0 1280x1024x24" graph_stream 1000000

#include <qcustomplot.h>

#include <QApplication>
#include <QEventLoop>
#include <QThread>
#include <QTimer>
#include <xcb/xcb.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace
{
constexpr int rowsPerBatch = 1000;
constexpr qsizetype controlRows = 2000;
constexpr double batchPeriod = 0.020, lookPeriod = 0.008; // in seconds

struct Options
{
    qsizetype rows = 1'000'000;
    bool window = false, log = false, swap = false, now = false;
    int columns = 1, batches = 250;
};

double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void sleepUntil(double when)
{
    if (const double wait = when - now(); wait > 0)
        QThread::usleep(static_cast<unsigned long>(wait * 1e6));
}

void runEventsFor(double seconds)
{
    for (const double start = now(); now() - start < seconds;)
        QApplication::processEvents(QEventLoop::AllEvents, 5);
}

// The rows before the stream stay between -1 and 1, and batch k (1, 2, ...) reaches 2 + k: the highest
// pixel of a line tells the newest batch on screen.
double levelOf(int batch) { return 2.0 + batch; }
double oldValue(qsizetype row) { return std::sin(double(row) * 0.0137) * std::cos(double(row) * 1.7); }

// The rows of a graph: \a first come from setData(), the stream's follow. \a kept is 0 when all stay.
struct Rows
{
    qsizetype first, kept;
    int columns;
    double keyStep;
    [[nodiscard]] double keyOf(qsizetype row) const { return double(row + 1) * keyStep; }
};

struct Batch
{
    QVector<double> keys, values;
};

Batch makeBatch(const Rows& rows, int batch)
{
    const qsizetype firstRow = rows.first + qsizetype(batch - 1) * rowsPerBatch;
    Batch made { QVector<double>(rowsPerBatch), QVector<double>(rowsPerBatch) };
    for (int i = 0; i < rowsPerBatch; ++i)
    {
        made.keys[i] = rows.keyOf(firstRow + i);
        made.values[i] = i >= 400 && i < 600 ? levelOf(batch) : oldValue(firstRow + i);
    }
    return made;
}

void setOldRows(QCPGraph& graph, const Rows& rows)
{
    std::vector<double> keys(rows.first), values(rows.first);
    for (qsizetype i = 0; i < rows.first; ++i)
    {
        keys[i] = rows.keyOf(i);
        values[i] = oldValue(i);
    }
    graph.setData(std::move(keys), std::vector<std::vector<double>>(rows.columns, values), true);
}

// Sends the batches at their pace, and returns when each was sent (from index 1).
std::vector<double> sendBatches(const QCPGraphFeed& feed, const Rows& rows, int batches)
{
    std::vector<double> sent(batches + 1);
    const double start = now();
    for (int k = 1; k <= batches; ++k)
    {
        const Batch batch = makeBatch(rows, k);
        sleepUntil(start + k * batchPeriod);
        sent[k] = now();
        feed.addData(batch.keys, std::vector<QVector<double>>(rows.columns, batch.values), true);
        if (rows.kept > 0)
            feed.removeDataBefore(rows.keyOf(rows.first + qsizetype(k) * rowsPerBatch - rows.kept));
    }
    return sent;
}

struct Pixel
{
    int red, blue;
};
using IsInk = bool (*)(Pixel);
// Also the ink of a line that is spread over two pixels.
bool isControlInk(Pixel p) { return p.red - p.blue > 100; }
bool isGraphInk(Pixel p) { return p.blue - p.red > 100; }

struct Look
{
    double at;
    int newestBatch;   // 0: only old rows
    double inkedWidth; // the share of the pixel columns that show the line. 0: no line at all
};

// Reads the window on a connection of its own, so the GUI thread is not disturbed.
class Looker : public QThread
{
public:
    Looker(QCustomPlot& plot, IsInk isInk) : mWindow(xcb_window_t(plot.winId())), mIsInk(isInk)
    {
        const auto ax = plot.axisRect();
        const QCPRange shown = ax->xAxis()->range();
        mLeft = int(ax->xAxis()->coordToPixel(shown.lower)) + 2;
        mWidth = int(ax->xAxis()->coordToPixel(shown.upper)) + 1 - mLeft;
        mHeight = plot.height();
        mYOfZero = ax->yAxis()->coordToPixel(0);
        mPixelsPerUnit = mYOfZero - ax->yAxis()->coordToPixel(1);
    }

    // The looks taken until now. The thread ends.
    std::vector<Look> finish()
    {
        mStop = true;
        wait();
        return std::move(mLooks);
    }

protected:
    void run() override
    {
        xcb_connection_t* connection = xcb_connect(nullptr, nullptr);
        for (double next = now(); !mStop; next = std::max(next + lookPeriod, now()))
        {
            sleepUntil(next);
            const auto request = xcb_get_image(connection, XCB_IMAGE_FORMAT_Z_PIXMAP, mWindow, mLeft, 0,
                                               mWidth, mHeight, ~0u);
            const std::unique_ptr<xcb_get_image_reply_t, decltype(&std::free)> image(
                xcb_get_image_reply(connection, request, nullptr), &std::free);
            if (image)
                mLooks.push_back(lookAt(reinterpret_cast<const quint32*>(xcb_get_image_data(image.get())), now()));
        }
        xcb_disconnect(connection);
    }

private:
    Look lookAt(const quint32* pixels, double at) const
    {
        int top = mHeight;
        std::vector<char> inked(mWidth, 0);
        for (int y = 0; y < mHeight; ++y)
            for (int x = 0; x < mWidth; ++x)
            {
                const quint32 p = pixels[y * mWidth + x];
                if (!mIsInk({ int((p >> 16) & 255), int(p & 255) }))
                    continue;
                top = std::min(top, y);
                inked[x] = 1;
            }
        const double level = (mYOfZero - (top + 0.5)) / mPixelsPerUnit;
        return { at, std::max(0, int(std::lround(level - levelOf(0)))),
                 double(std::ranges::count(inked, 1)) / mWidth };
    }

    xcb_window_t mWindow;
    IsInk mIsInk;
    int mLeft, mWidth, mHeight;
    double mYOfZero, mPixelsPerUnit;
    std::vector<Look> mLooks;
    std::atomic<bool> mStop { false };
};

// The time between two turns of the event loop: a tick of 1 ms that comes late tells of a pause.
class PauseMeter
{
public:
    PauseMeter()
    {
        mTick.setTimerType(Qt::PreciseTimer);
        QObject::connect(&mTick, &QTimer::timeout, &mTick,
                         [this]
                         {
                             const double at = now();
                             mPauses.push_back({ at, at - mLast });
                             mLast = at;
                         });
        mTick.start(1);
    }

    [[nodiscard]] double longestSince(double start) const
    {
        double longest = 0;
        for (const auto& [end, seconds] : mPauses)
            if (end >= start)
                longest = std::max(longest, seconds);
        return longest;
    }

private:
    struct Pause
    {
        double end, seconds;
    };
    QTimer mTick;
    double mLast = now();
    std::vector<Pause> mPauses;
};

// Counts how often the rows moved to another buffer. A front removal moves the first row only.
class BufferWatch
{
public:
    explicit BufferWatch(QCPGraph* graph)
    {
        QObject::connect(graph, &QCPGraph::dataCommitted, &mContext, [this, graph] { look(*graph); });
    }
    [[nodiscard]] int moves() const { return std::max(0, mSeen - 1); }

private:
    void look(const QCPGraph& graph)
    {
        const auto rows = graph.dataSource();
        if (rows->size() == 0 || !rows->rawKeyData())
            return;
        const auto rowOne = quintptr(rows->rawKeyData()) - quintptr(rows->keyAt(0)) * sizeof(double);
        if (rowOne != mRowOne)
            ++mSeen;
        mRowOne = rowOne;
    }

    QObject mContext;
    quintptr mRowOne = 0;
    int mSeen = 0;
};

struct Measured
{
    std::vector<double> sent; // from index 1
    std::vector<Look> looks;
    double longestPause = 0;
};

// Runs one stream while the event loop runs. \a prepare is called on the GUI thread just before.
Measured measure(QCustomPlot& plot, QCPGraph& graph, IsInk isInk, const Rows& rows, int batches,
                 const std::function<void()>& prepare)
{
    Measured result;
    Looker looker(plot, isInk);
    looker.start();
    prepare();
    PauseMeter pauses;
    const QCPGraphFeed feed = graph.feed();
    const std::unique_ptr<QThread> worker(
        QThread::create([&] { result.sent = sendBatches(feed, rows, batches); }));
    QEventLoop loop; // not the application's: its quit() closes the window
    QObject::connect(worker.get(), &QThread::finished, &loop,
                     [&] { QTimer::singleShot(1000, &loop, &QEventLoop::quit); });
    worker->start();
    loop.exec();
    worker->wait();
    result.looks = looker.finish();
    result.longestPause = pauses.longestSince(result.sent[1]);
    return result;
}

// From the sending of each batch to the first look that shows it. Infinite when none does.
std::vector<double> delaysOf(const Measured& m)
{
    std::vector<double> delays;
    auto look = m.looks.begin();
    for (std::size_t k = 1; k < m.sent.size(); ++k)
    {
        look = std::find_if(look, m.looks.end(), [&](const Look& l) { return l.newestBatch >= int(k); });
        delays.push_back(look == m.looks.end() ? qInf() : look->at - m.sent[k]);
    }
    return delays;
}

void report(const char* what, const Measured& m)
{
    std::vector<double> delays = delaysOf(m);
    // The batches sent before the first one shows wait behind it, when the feed waits for room.
    const auto behind = std::ranges::count_if(m.sent.begin() + 1, m.sent.end(),
                                              [shown = m.sent[1] + delays.front()](double t) { return t <= shown; });
    const auto others = delays.begin() + behind;
    const double worstFirst = *std::max_element(delays.begin(), others);
    const double worstOther = others == delays.end() ? 0 : *std::max_element(others, delays.end());
    const auto late = std::ranges::count_if(delays, [](double d) { return d > 0.1; });
    const auto misread = std::ranges::count_if(delays, [](double d) { return d < 0; });
    std::ranges::sort(delays);

    const auto firstLine = std::ranges::find_if(m.looks, [](const Look& l) { return l.inkedWidth > 0; });
    const std::span<const Look> looks(firstLine, m.looks.end());
    const auto blank = std::ranges::count_if(looks, [](const Look& l) { return l.inkedWidth == 0; });
    double narrowest = 1;
    for (const Look& l : looks)
        narrowest = std::min(narrowest, l.inkedWidth);

    std::printf("  %-7s looks %4zu, without a line %td, narrowest line %5.1f %% | delay median %5.1f,"
                " worst of the first %td %6.1f, of the others %6.1f ms, over 100 ms: %td | longest pause %6.1f ms | misread %td\n",
                what, looks.size(), blank, 100 * narrowest, 1e3 * delays[delays.size() / 2],
                behind, 1e3 * worstFirst, 1e3 * worstOther, late, 1e3 * m.longestPause, misread);
}

// Whether the window is up with a GPU context. Without one (QT_QPA_PLATFORM=offscreen) nothing is on screen.
bool showWindow(QCustomPlot& plot, const Options& o)
{
    const auto ax = plot.axisRect();
    if (o.log)
        ax->xAxis()->setScale(QCPScale::log());
    const double lastKey = double(o.rows + qsizetype(o.batches) * rowsPerBatch);
    ax->xAxis()->setRange(1, 1.05 * lastKey); // some room, or the last batch is in the last pixel
    ax->yAxis()->setRange(-2, levelOf(o.batches) + 4);
    plot.resize(1100, 1000);
    plot.show();
    runEventsFor(1);
    return plot.rhi() != nullptr;
}

int stream(const Options& o)
{
    QCustomPlot plot;
    auto control = plot.add<QCPGraph>();
    control->setPen(QPen(QColor(255, 0, 0), 1));
    auto graph = plot.add<QCPGraph>();
    graph->setDeferredDataSwap(o.swap);
    if (!showWindow(plot, o))
        return std::fprintf(stderr, "no GPU context: run it on an X server, with QT_QPA_PLATFORM=xcb\n"), 1;

    const qsizetype streamed = qsizetype(o.batches) * rowsPerBatch;
    // The control's rows are few: their keys are far apart, so that its stream crosses the same view.
    const Rows few { controlRows, controlRows, 1, double(o.rows + streamed) / double(controlRows + streamed) };
    const Rows many { o.rows, o.window ? o.rows : 0, o.columns, 1 };

    const Measured controlStream = measure(plot, *control, isControlInk, few, o.batches,
                                           [&]
                                           {
                                               setOldRows(*control, few);
                                               runEventsFor(0.5);
                                           });
    setOldRows(*control, few);

    const BufferWatch buffers(graph.get());
    const auto fillGraph = [&]
    {
        // A swap needs data on screen to wait beside.
        if (o.now && o.swap)
        {
            setOldRows(*graph, { controlRows, 0, o.columns, 1 });
            runEventsFor(0.5);
        }
        setOldRows(*graph, many);
        for (int c = 0; c < o.columns; ++c)
            graph->setComponentPen(c, QPen(QColor(0, 0, 255), 1));
        if (o.now)
            return;
        while (graph->busy())
            runEventsFor(0.02);
        runEventsFor(1);
    };
    const Measured graphStream = measure(plot, *graph, isGraphInk, many, o.batches, fillGraph);

    std::printf("rows %lld columns %d batches %d%s%s%s%s, rows moved to a new buffer: %d times, rows at the end %lld\n",
                static_cast<long long>(o.rows), o.columns, o.batches, o.window ? " window" : "",
                o.log ? " log" : "", o.swap ? " swap" : "", o.now ? " now" : "", buffers.moves(),
                static_cast<long long>(graph->dataCount()));
    report("control", controlStream);
    report("graph", graphStream);
    return 0;
}

Options optionsFrom(int argc, char** argv)
{
    Options o;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "window")
            o.window = true;
        else if (a == "log")
            o.log = true;
        else if (a == "swap")
            o.swap = true;
        else if (a == "now")
            o.now = true;
        else if (a.starts_with("columns="))
            o.columns = std::stoi(a.substr(8));
        else if (a.starts_with("batches="))
            o.batches = std::stoi(a.substr(8));
        else
            o.rows = std::stoll(a);
    }
    return o;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    return stream(optionsFrom(argc, argv));
}
