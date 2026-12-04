#include "KeyMap.h"

#include <QHash>
#include <QKeyEvent>

namespace KeyMap {

static const QHash<int, quint32> &specialKeys()
{
    static const QHash<int, quint32> map{
        {Qt::Key_Escape, 0xff1b}, {Qt::Key_Tab, 0xff09}, {Qt::Key_Backtab, 0xff09},
        {Qt::Key_Backspace, 0xff08}, {Qt::Key_Return, 0xff0d}, {Qt::Key_Enter, 0xff8d},
        {Qt::Key_Insert, 0xff63}, {Qt::Key_Delete, 0xffff}, {Qt::Key_Pause, 0xff13},
        {Qt::Key_Print, 0xff61}, {Qt::Key_SysReq, 0xff15}, {Qt::Key_Clear, 0xff0b},
        {Qt::Key_Home, 0xff50}, {Qt::Key_End, 0xff57}, {Qt::Key_Left, 0xff51},
        {Qt::Key_Up, 0xff52}, {Qt::Key_Right, 0xff53}, {Qt::Key_Down, 0xff54},
        {Qt::Key_PageUp, 0xff55}, {Qt::Key_PageDown, 0xff56},
        {Qt::Key_Shift, 0xffe1}, {Qt::Key_Control, 0xffe3}, {Qt::Key_Meta, 0xffeb},
        {Qt::Key_Alt, 0xffe9}, {Qt::Key_AltGr, 0xfe03}, {Qt::Key_CapsLock, 0xffe5},
        {Qt::Key_NumLock, 0xff7f}, {Qt::Key_ScrollLock, 0xff14},
        {Qt::Key_Super_L, 0xffeb}, {Qt::Key_Super_R, 0xffec}, {Qt::Key_Menu, 0xff67},
        {Qt::Key_Help, 0xff6a}, {Qt::Key_Space, 0x0020},
    };
    return map;
}

quint32 keysymFor(const QKeyEvent *event)
{
    const int key = event->key();

    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
        return 0xffbe + quint32(key - Qt::Key_F1);

    // Keypad digits and operators
    if (event->modifiers() & Qt::KeypadModifier) {
        if (key >= Qt::Key_0 && key <= Qt::Key_9) return 0xffb0 + quint32(key - Qt::Key_0);
        switch (key) {
        case Qt::Key_Asterisk: return 0xffaa;
        case Qt::Key_Plus: return 0xffab;
        case Qt::Key_Minus: return 0xffad;
        case Qt::Key_Period: return 0xffae;
        case Qt::Key_Slash: return 0xffaf;
        case Qt::Key_Equal: return 0xffbd;
        case Qt::Key_Enter: return 0xff8d;
        default: break;
        }
    }

    const auto it = specialKeys().constFind(key);
    if (it != specialKeys().cend()) return it.value();

    // Printable characters: prefer the produced text so keyboard layouts work.
    const QString text = event->text();
    if (!text.isEmpty() && text.at(0).isPrint()) {
        const char32_t cp = text.toUcs4().value(0);
        if (cp >= 0x20 && cp <= 0xff) return cp;
        if (cp > 0xff) return 0x01000000 + cp;
    }

    // With Ctrl/Cmd held, text() is empty or a control character: fall back
    // to the key code, lower-cased like X does.
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return (event->modifiers() & Qt::ShiftModifier) ? quint32(key) : quint32(key - Qt::Key_A + 'a');
    if (key >= 0x20 && key <= 0xff)
        return quint32(key);
    return 0;
}

} // namespace KeyMap

#include <winpr/input.h>

quint32 KeyMap::pcScancode(quint32 nativeScanCode, quint32 nativeVirtualKey)
{
#if defined(Q_OS_MACOS)
    Q_UNUSED(nativeScanCode)
    const DWORD vk = GetVirtualKeyCodeFromKeycode(nativeVirtualKey, WINPR_KEYCODE_TYPE_APPLE);
    return GetVirtualScanCodeFromVirtualKeyCode(vk, WINPR_KBD_TYPE_IBM_ENHANCED);
#elif defined(Q_OS_WIN)
    Q_UNUSED(nativeVirtualKey)
    return nativeScanCode; // already a scancode, with 0x100 for extended keys
#else
    Q_UNUSED(nativeVirtualKey)
    const DWORD vk = GetVirtualKeyCodeFromKeycode(nativeScanCode, WINPR_KEYCODE_TYPE_XKB);
    return GetVirtualScanCodeFromVirtualKeyCode(vk, WINPR_KBD_TYPE_IBM_ENHANCED);
#endif
}
