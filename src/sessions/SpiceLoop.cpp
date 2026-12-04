#include "SpiceLoop.h"

#include <QAbstractEventDispatcher>
#include <QCoreApplication>
#include <QSemaphore>
#include <QThread>

#pragma push_macro("signals")
#undef signals
#include <glib.h>
#pragma pop_macro("signals")

#include <mutex>

namespace SpiceLoop {
namespace {

std::once_flag s_started;

void ensureRunning()
{
    std::call_once(s_started, [] {
        // Qt on Linux iterates GLib's default context on the UI thread already.
        if (auto *d = QAbstractEventDispatcher::instance(QCoreApplication::instance()->thread()))
            if (d->inherits("QEventDispatcherGlib")) return;
        QSemaphore ready;
        QThread *t = QThread::create([&ready] {
            GMainContext *ctx = g_main_context_default();
            g_main_context_acquire(ctx);
            GMainLoop *loop = g_main_loop_new(ctx, FALSE);
            ready.release();
            g_main_loop_run(loop); // for the rest of the program
        });
        t->setObjectName(QStringLiteral("SPICE"));
        t->start();
        ready.acquire();
    });
}

gboolean call(gpointer data)
{
    auto *fn = static_cast<std::function<void()> *>(data);
    (*fn)();
    return G_SOURCE_REMOVE;
}

void destroy(gpointer data) { delete static_cast<std::function<void()> *>(data); }

} // namespace

void run(std::function<void()> fn)
{
    ensureRunning();
    g_main_context_invoke_full(nullptr, G_PRIORITY_DEFAULT, call, new std::function<void()>(std::move(fn)), destroy);
}

void runAndWait(std::function<void()> fn)
{
    ensureRunning();
    GMainContext *ctx = g_main_context_default();
    if (g_main_context_is_owner(ctx)) {
        fn();
        return;
    }
    QSemaphore done;
    run([&] {
        fn();
        done.release();
    });
    done.acquire();
}

} // namespace SpiceLoop
