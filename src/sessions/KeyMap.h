#pragma once

#include <QtGlobal>

class QKeyEvent;

// Converts Qt key events to X11 keysyms, which VNC (and later RDP via
// FreeRDP's keysym helpers) understands.
namespace KeyMap {
quint32 keysymFor(const QKeyEvent *event);
}
