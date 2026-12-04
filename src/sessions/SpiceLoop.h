#pragma once

#include <functional>

// spice-glib does all its work on GLib's default main context: its signals
// arrive there and its functions must be called there.
//
// On Linux Qt's own event loop is GLib's, so that context already runs on
// the UI thread. On macOS and Windows nothing runs it, so the first SPICE
// session starts one thread that does, shared by every SPICE session.
// Either way, call spice-glib only through run() / runAndWait().
namespace SpiceLoop {

// Runs `fn` on the SPICE thread: at once when already there, else soon.
void run(std::function<void()> fn);
// Same, and waits until it has run.
void runAndWait(std::function<void()> fn);

} // namespace SpiceLoop
