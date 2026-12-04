#pragma once

#include <QtGlobal>

class QKeyEvent;

// Converts Qt key events to X11 keysyms, which VNC (and later RDP via
// FreeRDP's keysym helpers) understands.
namespace KeyMap {
quint32 keysymFor(const QKeyEvent *event);
// The physical key as a PC XT (set 1) scancode, 0x100 added for keys with
// the 0xE0 prefix; 0 when unknown. RDP and SPICE send keys this way, and the
// remote keyboard layout decides which character they make.
quint32 pcScancode(quint32 nativeScanCode, quint32 nativeVirtualKey);
}
