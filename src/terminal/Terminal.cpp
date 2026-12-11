#include "Terminal.h"


#include <QFontMetricsF>
#include <QImage>
#include <QtMath>
#include <QPainter>
#include <QPainterPath>

namespace {

// Phosphor's terminal colours: dark graphite with a green tint, and an ANSI
// palette that stays readable on it.
constexpr QRgb kDefaultFg = 0xFFD5DEDA;
constexpr QRgb kDefaultBg = 0xFF0B0F10;
constexpr QRgb kCursor = 0xFF2BD3A2;
constexpr QRgb kPalette[16] = {
    0xFF1B2224, 0xFFF0605A, 0xFF3FD08A, 0xFFE5C15A, 0xFF5AA8F0, 0xFFC98BE8, 0xFF3FC9C9, 0xFFC8D2CE,
    0xFF56625F, 0xFFFF8A80, 0xFF6BEBA8, 0xFFF5D97E, 0xFF86C3FF, 0xFFE0AEF7, 0xFF74E6E6, 0xFFF2F6F4,
};

VTermColor rgbColor(QRgb c)
{
    VTermColor v;
    vterm_color_rgb(&v, qRed(c), qGreen(c), qBlue(c));
    return v;
}

VTermModifier vmod(int mods)
{
    int m = VTERM_MOD_NONE;
    if (mods & Terminal::Shift) m |= VTERM_MOD_SHIFT;
    if (mods & Terminal::Alt) m |= VTERM_MOD_ALT;
    if (mods & Terminal::Ctrl) m |= VTERM_MOD_CTRL;
    return VTermModifier(m);
}

bool isWordChar(char32_t c)
{
    if (c == 0 || c == ' ' || c == '\t') return false;
    if (c > 0x7F) return true;
    return QChar::isLetterOrNumber(c) || c == '_' || c == '-' || c == '.' || c == '/' || c == '~'
        || c == ':' || c == '@' || c == '+' || c == '%' || c == '=';
}

// Box-drawing and block characters are drawn by hand so lines join up
// across cells whatever the font and line height.
bool drawSpecial(QPainter *p, char32_t c, const QRectF &r, const QColor &color)
{
    if (c < 0x2500 || c > 0x259F) return false;
    const qreal cx = r.center().x(), cy = r.center().y();
    const qreal light = qMax<qreal>(1.0, r.width() / 8.0);
    const qreal heavy = light * 2;

    // Blocks and shades
    switch (c) {
    case 0x2588: p->fillRect(r, color); return true;                                        // █
    case 0x2580: p->fillRect(QRectF(r.left(), r.top(), r.width(), r.height() / 2), color); return true; // ▀
    case 0x2584: p->fillRect(QRectF(r.left(), cy, r.width(), r.height() / 2), color); return true;      // ▄
    case 0x258C: p->fillRect(QRectF(r.left(), r.top(), r.width() / 2, r.height()), color); return true; // ▌
    case 0x2590: p->fillRect(QRectF(cx, r.top(), r.width() / 2, r.height()), color); return true;       // ▐
    case 0x2591: case 0x2592: case 0x2593: {                                                  // ░▒▓
        QColor shade = color;
        shade.setAlphaF(c == 0x2591 ? 0.25 : c == 0x2592 ? 0.5 : 0.75);
        p->fillRect(r, shade);
        return true;
    }
    default: break;
    }

    // Lines: arms up, right, down, left; 1 light, 2 heavy, 3 double
    struct Arms { quint8 u, r, d, l; };
    Arms a{0, 0, 0, 0};
    switch (c) {
    case 0x2500: a = {0, 1, 0, 1}; break; case 0x2501: a = {0, 2, 0, 2}; break;
    case 0x2502: a = {1, 0, 1, 0}; break; case 0x2503: a = {2, 0, 2, 0}; break;
    case 0x250C: case 0x256D: a = {0, 1, 1, 0}; break; case 0x250F: a = {0, 2, 2, 0}; break;
    case 0x2510: case 0x256E: a = {0, 0, 1, 1}; break; case 0x2513: a = {0, 0, 2, 2}; break;
    case 0x2514: case 0x2570: a = {1, 1, 0, 0}; break; case 0x2517: a = {2, 2, 0, 0}; break;
    case 0x2518: case 0x256F: a = {1, 0, 0, 1}; break; case 0x251B: a = {2, 0, 0, 2}; break;
    case 0x251C: a = {1, 1, 1, 0}; break; case 0x2523: a = {2, 2, 2, 0}; break;
    case 0x2524: a = {1, 0, 1, 1}; break; case 0x252B: a = {2, 0, 2, 2}; break;
    case 0x252C: a = {0, 1, 1, 1}; break; case 0x2533: a = {0, 2, 2, 2}; break;
    case 0x2534: a = {1, 1, 0, 1}; break; case 0x253B: a = {2, 2, 0, 2}; break;
    case 0x253C: a = {1, 1, 1, 1}; break; case 0x254B: a = {2, 2, 2, 2}; break;
    case 0x2550: a = {0, 3, 0, 3}; break; case 0x2551: a = {3, 0, 3, 0}; break;
    case 0x2554: a = {0, 3, 3, 0}; break; case 0x2557: a = {0, 0, 3, 3}; break;
    case 0x255A: a = {3, 3, 0, 0}; break; case 0x255D: a = {3, 0, 0, 3}; break;
    case 0x2560: a = {3, 3, 3, 0}; break; case 0x2563: a = {3, 0, 3, 3}; break;
    case 0x2566: a = {0, 3, 3, 3}; break; case 0x2569: a = {3, 3, 0, 3}; break;
    case 0x256C: a = {3, 3, 3, 3}; break;
    case 0x2574: a = {0, 0, 0, 1}; break; case 0x2575: a = {1, 0, 0, 0}; break;
    case 0x2576: a = {0, 1, 0, 0}; break; case 0x2577: a = {0, 0, 1, 0}; break;
    default: return false;
    }

    auto hBar = [&](qreal x0, qreal x1, qreal y, qreal w) { p->fillRect(QRectF(x0, y - w / 2, x1 - x0, w), color); };
    auto vBar = [&](qreal y0, qreal y1, qreal x, qreal w) { p->fillRect(QRectF(x - w / 2, y0, w, y1 - y0), color); };
    const qreal gap = light * 1.5; // distance between the two strokes of a double line
    auto horizontal = [&](quint8 kind, qreal x0, qreal x1) {
        if (!kind) return;
        if (kind == 3) { hBar(x0, x1, cy - gap, light); hBar(x0, x1, cy + gap, light); }
        else hBar(x0, x1, cy, kind == 2 ? heavy : light);
    };
    auto vertical = [&](quint8 kind, qreal y0, qreal y1) {
        if (!kind) return;
        if (kind == 3) { vBar(y0, y1, cx - gap, light); vBar(y0, y1, cx + gap, light); }
        else vBar(y0, y1, cx, kind == 2 ? heavy : light);
    };
    const qreal over = (a.u == 3 || a.d == 3 || a.l == 3 || a.r == 3) ? gap + light / 2 : heavy / 2;
    horizontal(a.l, r.left(), cx + (a.r ? 0 : over));
    horizontal(a.r, cx - (a.l ? 0 : over), r.right());
    vertical(a.u, r.top(), cy + (a.d ? 0 : over));
    vertical(a.d, cy - (a.u ? 0 : over), r.bottom());
    return true;
}

} // namespace

Terminal::Terminal(QObject *parent)
    : QObject(parent)
    , m_defaultFg(kDefaultFg)
    , m_defaultBg(kDefaultBg)
{
    m_vt = vterm_new(m_rows, m_cols);
    vterm_set_utf8(m_vt, 1);
    vterm_output_set_callback(m_vt, &Terminal::cbOutput, this);

    m_screen = vterm_obtain_screen(m_vt);
    static const VTermScreenCallbacks callbacks = {
        &Terminal::cbDamage, nullptr, &Terminal::cbMoveCursor, &Terminal::cbSetTermProp,
        &Terminal::cbBell, nullptr, &Terminal::cbPushLine, &Terminal::cbPopLine, &Terminal::cbClear,
    };
    vterm_screen_set_callbacks(m_screen, &callbacks, this);
    vterm_screen_set_damage_merge(m_screen, VTERM_DAMAGE_SCROLL);
    vterm_screen_enable_altscreen(m_screen, 1);
    vterm_screen_enable_reflow(m_screen, true);

    VTermState *state = vterm_obtain_state(m_vt);
    const VTermColor fg = rgbColor(m_defaultFg), bg = rgbColor(m_defaultBg);
    vterm_state_set_default_colors(state, &fg, &bg);
    for (int i = 0; i < 16; ++i) {
        const VTermColor c = rgbColor(kPalette[i]);
        vterm_state_set_palette_color(state, i, &c);
    }
    vterm_state_set_bold_highbright(state, 1);
    vterm_screen_reset(m_screen, 1);
}

Terminal::~Terminal()
{
    vterm_free(m_vt);
}

void Terminal::resize(int rows, int cols)
{
    rows = qBound(2, rows, 500);
    cols = qBound(10, cols, 1000);
    if (rows == m_rows && cols == m_cols) return;
    m_rows = rows;
    m_cols = cols;
    vterm_set_size(m_vt, rows, cols);
    emit sizeChanged();
    emit changed();
}

void Terminal::feed(const QByteArray &data)
{
    if (data.isEmpty()) return;
    vterm_input_write(m_vt, data.constData(), size_t(data.size()));
    emit received(data);
    emit changed();
}

// ---- input ----

void Terminal::sendKey(int key, int mods)
{
    VTermKey k = VTERM_KEY_NONE;
    switch (key) {
    case Enter: k = VTERM_KEY_ENTER; break;
    case Tab: k = VTERM_KEY_TAB; break;
    case Backspace: k = VTERM_KEY_BACKSPACE; break;
    case Escape: k = VTERM_KEY_ESCAPE; break;
    case Up: k = VTERM_KEY_UP; break;
    case Down: k = VTERM_KEY_DOWN; break;
    case Left: k = VTERM_KEY_LEFT; break;
    case Right: k = VTERM_KEY_RIGHT; break;
    case Insert: k = VTERM_KEY_INS; break;
    case Delete: k = VTERM_KEY_DEL; break;
    case Home: k = VTERM_KEY_HOME; break;
    case End: k = VTERM_KEY_END; break;
    case PageUp: k = VTERM_KEY_PAGEUP; break;
    case PageDown: k = VTERM_KEY_PAGEDOWN; break;
    default:
        if (key >= F1 && key < F1 + 12) k = VTermKey(VTERM_KEY_FUNCTION(key - F1 + 1));
        break;
    }
    if (k == VTERM_KEY_NONE) return;
    setScroll(0);
    vterm_keyboard_key(m_vt, k, vmod(mods));
}

void Terminal::sendChar(char32_t c, int mods)
{
    setScroll(0);
    vterm_keyboard_unichar(m_vt, c, vmod(mods));
}

void Terminal::sendText(const QString &text)
{
    setScroll(0);
    for (char32_t c : text.toUcs4())
        vterm_keyboard_unichar(m_vt, c, VTERM_MOD_NONE);
}

void Terminal::paste(const QString &text)
{
    if (text.isEmpty()) return;
    setScroll(0);
    QString t = text;
    t.replace(QLatin1String("\r\n"), QLatin1String("\r")).replace(QLatin1Char('\n'), QLatin1Char('\r'));
    // Bracketed paste (if the shell asked for it) is added by libvterm.
    vterm_keyboard_start_paste(m_vt);
    emit output(t.toUtf8());
    vterm_keyboard_end_paste(m_vt);
}

void Terminal::mouseMove(int row, int col, int mods)
{
    vterm_mouse_move(m_vt, row, col, vmod(mods));
}

void Terminal::mouseButton(int button, bool pressed, int row, int col, int mods)
{
    vterm_mouse_move(m_vt, row, col, vmod(mods));
    vterm_mouse_button(m_vt, button, pressed, vmod(mods));
}

// ---- scrollback ----

void Terminal::setScroll(int lines)
{
    lines = qBound(0, lines, int(m_scrollback.size()));
    if (lines == m_scroll) return;
    m_scroll = lines;
    emit scrollChanged();
    emit changed();
}

void Terminal::clearScrollback()
{
    m_scrollback.clear();
    m_scroll = 0;
    emit scrollChanged();
    emit changed();
}

// ---- libvterm callbacks ----

void Terminal::cbOutput(const char *s, size_t len, void *user)
{
    emit static_cast<Terminal *>(user)->output(QByteArray(s, qsizetype(len)));
}

int Terminal::cbDamage(VTermRect, void *)
{
    return 1; // we redraw on every feed()
}

int Terminal::cbMoveCursor(VTermPos pos, VTermPos, int visible, void *user)
{
    auto *t = static_cast<Terminal *>(user);
    t->m_cursor = QPoint(pos.col, pos.row);
    t->m_cursorVisible = visible;
    return 1;
}

int Terminal::cbSetTermProp(VTermProp prop, VTermValue *val, void *user)
{
    auto *t = static_cast<Terminal *>(user);
    switch (prop) {
    case VTERM_PROP_CURSORVISIBLE: t->m_cursorVisible = val->boolean; break;
    case VTERM_PROP_CURSORSHAPE: t->m_cursorShape = val->number; break;
    case VTERM_PROP_ALTSCREEN:
        t->m_altScreen = val->boolean;
        t->setScroll(0);
        break;
    case VTERM_PROP_MOUSE: t->m_mouseMode = val->number; break;
    case VTERM_PROP_TITLE:
        if (val->string.initial) t->m_titleBuf.clear();
        t->m_titleBuf.append(val->string.str, qsizetype(val->string.len));
        if (val->string.final) {
            t->m_title = QString::fromUtf8(t->m_titleBuf);
            emit t->titleChanged();
        }
        break;
    default: break;
    }
    return 1;
}

int Terminal::cbBell(void *user)
{
    emit static_cast<Terminal *>(user)->bell();
    return 1;
}

int Terminal::cbPushLine(int cols, const VTermScreenCell *cells, void *user)
{
    auto *t = static_cast<Terminal *>(user);
    Line line(cols);
    for (int i = 0; i < cols; ++i) line[i] = t->convert(cells[i]);
    // Drop trailing blanks so resizing doesn't keep a ragged edge.
    while (!line.isEmpty() && line.last().ch == 0 && line.last().defaultBg) line.removeLast();
    t->m_scrollback.push_back(std::move(line));
    if (int(t->m_scrollback.size()) > kMaxScrollback) t->m_scrollback.pop_front();
    ++t->m_pushed;
    if (t->m_scroll > 0) // keep what the user is reading in place
        t->m_scroll = qMin(t->m_scroll + 1, int(t->m_scrollback.size()));
    emit t->scrollChanged();
    return 1;
}

int Terminal::cbPopLine(int cols, VTermScreenCell *cells, void *user)
{
    auto *t = static_cast<Terminal *>(user);
    if (t->m_scrollback.empty()) return 0;
    const Line line = std::move(t->m_scrollback.back());
    t->m_scrollback.pop_back();
    --t->m_pushed;
    t->m_scroll = qMin(t->m_scroll, int(t->m_scrollback.size()));
    for (int i = 0; i < cols; ++i) {
        VTermScreenCell &c = cells[i];
        c = VTermScreenCell{};
        const Cell src = i < line.size() ? line.at(i) : Cell{};
        c.chars[0] = src.width == 0 && i > 0 ? uint32_t(-1) : uint32_t(src.ch);
        c.width = char(src.width ? src.width : 1);
        c.attrs.bold = src.bold;
        c.attrs.italic = src.italic;
        c.attrs.underline = src.underline;
        c.attrs.strike = src.strike;
        c.attrs.reverse = src.inverse;
        c.fg = rgbColor(i < line.size() ? src.fg : t->m_defaultFg);
        c.bg = rgbColor(i < line.size() ? src.bg : t->m_defaultBg);
        if (i >= line.size() || src.fg == t->m_defaultFg) c.fg.type |= VTERM_COLOR_DEFAULT_FG;
        if (src.defaultBg) c.bg.type |= VTERM_COLOR_DEFAULT_BG;
    }
    emit t->scrollChanged();
    return 1;
}

int Terminal::cbClear(void *user)
{
    static_cast<Terminal *>(user)->clearScrollback();
    return 1;
}

// ---- cells ----

Terminal::Cell Terminal::convert(const VTermScreenCell &c) const
{
    Cell out;
    out.ch = c.chars[0] == uint32_t(-1) ? 0 : c.chars[0];
    out.width = c.chars[0] == uint32_t(-1) ? 0 : quint8(qMax(1, int(c.width)));
    out.bold = c.attrs.bold;
    out.italic = c.attrs.italic;
    out.underline = c.attrs.underline != 0;
    out.strike = c.attrs.strike;
    out.inverse = c.attrs.reverse;
    out.defaultBg = VTERM_COLOR_IS_DEFAULT_BG(&c.bg);
    VTermColor fg = c.fg, bg = c.bg;
    vterm_screen_convert_color_to_rgb(m_screen, &fg);
    vterm_screen_convert_color_to_rgb(m_screen, &bg);
    out.fg = qRgb(fg.rgb.red, fg.rgb.green, fg.rgb.blue);
    out.bg = qRgb(bg.rgb.red, bg.rgb.green, bg.rgb.blue);
    if (c.attrs.conceal) out.fg = out.bg;
    return out;
}

Terminal::Cell Terminal::cellAt(qint64 absLine, int col) const
{
    if (absLine >= m_pushed) {
        const int row = int(absLine - m_pushed);
        if (row >= m_rows || col >= m_cols) return Cell{0, m_defaultFg, m_defaultBg};
        VTermScreenCell c;
        vterm_screen_get_cell(m_screen, VTermPos{row, col}, &c);
        return convert(c);
    }
    const qint64 first = m_pushed - qint64(m_scrollback.size());
    if (absLine < first) return Cell{0, m_defaultFg, m_defaultBg};
    const Line &line = m_scrollback.at(size_t(absLine - first));
    if (col < line.size()) return line.at(col);
    return Cell{0, m_defaultFg, m_defaultBg};
}

// ---- selection ----

void Terminal::startSelection(int viewRow, int col, bool words)
{
    const qint64 line = absLineForView(viewRow);
    m_selWords = words;
    if (words) {
        int from, to;
        wordBounds(line, col, &from, &to);
        m_selAnchorFrom = {line, from};
        m_selAnchorTo = {line, to};
        m_selStart = m_selAnchorFrom;
        m_selEnd = m_selAnchorTo;
    } else {
        m_selAnchorFrom = m_selAnchorTo = m_selStart = m_selEnd = {line, col};
    }
    emit changed();
}

void Terminal::extendSelection(int viewRow, int col)
{
    const qint64 line = absLineForView(viewRow);
    col = qBound(0, col, m_cols);
    if (m_selWords) {
        int from, to;
        wordBounds(line, qMin(col, m_cols - 1), &from, &to);
        const QPair<qint64, int> here{line, from}, hereEnd{line, to};
        if (here < m_selAnchorFrom) { m_selStart = here; m_selEnd = m_selAnchorTo; }
        else { m_selStart = m_selAnchorFrom; m_selEnd = qMax(hereEnd, m_selAnchorTo); }
    } else {
        m_selStart = m_selAnchorFrom;
        m_selEnd = {line, col};
    }
    emit changed();
}

void Terminal::clearSelection()
{
    if (!hasSelection()) return;
    m_selStart = m_selEnd;
    emit changed();
}

void Terminal::selectAll()
{
    m_selWords = false;
    m_selStart = {m_pushed - qint64(m_scrollback.size()), 0};
    m_selEnd = {m_pushed + m_rows - 1, m_cols};
    emit changed();
}

void Terminal::wordBounds(qint64 line, int col, int *from, int *to) const
{
    const bool word = isWordChar(cellAt(line, col).ch);
    int a = col, b = col;
    if (word) {
        while (a > 0 && isWordChar(cellAt(line, a - 1).ch)) --a;
        while (b < m_cols - 1 && isWordChar(cellAt(line, b + 1).ch)) ++b;
    }
    *from = a;
    *to = b + 1;
}

bool Terminal::isSelected(qint64 line, int col) const
{
    if (!hasSelection()) return false;
    const auto s = qMin(m_selStart, m_selEnd), e = qMax(m_selStart, m_selEnd);
    const QPair<qint64, int> here{line, col};
    return !(here < s) && here < e;
}

QString Terminal::selectedText() const
{
    if (!hasSelection()) return {};
    const auto s = qMin(m_selStart, m_selEnd), e = qMax(m_selStart, m_selEnd);
    QStringList lines;
    for (qint64 line = s.first; line <= e.first; ++line) {
        const int from = line == s.first ? s.second : 0;
        const int to = line == e.first ? e.second : m_cols;
        QString text;
        for (int col = from; col < to && col < m_cols; ++col) {
            const Cell c = cellAt(line, col);
            if (c.width == 0) continue;
            text += c.ch ? QString::fromUcs4(&c.ch, 1) : QStringLiteral(" ");
        }
        while (text.endsWith(QLatin1Char(' '))) text.chop(1);
        lines << text;
    }
    return lines.join(QLatin1Char('\n'));
}

QString Terminal::screenRowText(int row) const
{
    QString text;
    for (int col = 0; col < m_cols; ++col) {
        const Cell c = cellAt(m_pushed + row, col);
        if (c.width == 0) continue;
        text += c.ch ? QString::fromUcs4(&c.ch, 1) : QStringLiteral(" ");
    }
    while (text.endsWith(QLatin1Char(' '))) text.chop(1);
    return text;
}

// ---- drawing ----

Terminal::Style Terminal::makeStyle(const QFont &font)
{
    Style s;
    s.font = font;
    s.font.setKerning(false);
    s.font.setStyleHint(QFont::Monospace);
    s.font.setFixedPitch(true);
    const QFontMetricsF fm(s.font);
    s.cellWidth = fm.horizontalAdvance(QLatin1Char('M'));
    s.cellHeight = qCeil(fm.height() * 1.12);
    s.ascent = fm.ascent() + (s.cellHeight - fm.height()) / 2;
    return s;
}

void Terminal::paint(QPainter *p, const Style &style) const
{
    const qreal cw = style.cellWidth, ch = style.cellHeight;
    p->fillRect(QRectF(0, 0, m_cols * cw, m_rows * ch), QColor::fromRgb(m_defaultBg));

    QFont fonts[4] = {style.font, style.font, style.font, style.font};
    fonts[1].setBold(true);
    fonts[2].setItalic(true);
    fonts[3].setBold(true);
    fonts[3].setItalic(true);

    const QColor selection = QColor(0x2B, 0xD3, 0xA2, 0x55);
    for (int y = 0; y < m_rows; ++y) {
        const qint64 line = absLineForView(y);
        const qreal top = y * ch;

        // Pass 1: backgrounds (and selection)
        for (int x = 0; x < m_cols; ++x) {
            const Cell c = cellAt(line, x);
            const QRgb bg = c.inverse ? c.fg : c.bg;
            if (bg != m_defaultBg || c.inverse) {
                const int span = c.width == 2 ? 2 : 1;
                p->fillRect(QRectF(x * cw, top, cw * span, ch), QColor::fromRgb(bg));
            }
            if (isSelected(line, x)) p->fillRect(QRectF(x * cw, top, cw, ch), selection);
        }

        // Pass 2: text. Runs of plain ASCII with the same look go in one call.
        int x = 0;
        while (x < m_cols) {
            const Cell c = cellAt(line, x);
            if (c.ch == 0 || c.ch == ' ' || c.width == 0) { ++x; continue; }
            const QColor fg = QColor::fromRgb(c.inverse ? c.bg : c.fg);
            const QRectF cell(x * cw, top, cw * (c.width == 2 ? 2 : 1), ch);
            if (drawSpecial(p, c.ch, cell, fg)) { ++x; continue; }

            QString run = QString::fromUcs4(&c.ch, 1);
            int end = x + (c.width == 2 ? 2 : 1);
            if (c.ch < 0x80) {
                while (end < m_cols) {
                    const Cell n = cellAt(line, end);
                    if (n.ch == 0 || n.ch >= 0x80 || n.fg != c.fg || n.bg != c.bg || n.bold != c.bold
                        || n.italic != c.italic || n.underline != c.underline || n.strike != c.strike
                        || n.inverse != c.inverse)
                        break;
                    run += QChar(char16_t(n.ch));
                    ++end;
                }
            }
            p->setFont(fonts[(c.bold ? 1 : 0) | (c.italic ? 2 : 0)]);
            p->setPen(fg);
            // The cell width is the font's own advance, so a run lands on the grid.
            p->drawText(QPointF(x * cw, top + style.ascent), run);
            if (c.underline)
                p->fillRect(QRectF(x * cw, top + style.ascent + 2, (end - x) * cw, 1), fg);
            if (c.strike)
                p->fillRect(QRectF(x * cw, top + ch / 2, (end - x) * cw, 1), fg);
            x = end;
        }
    }

    // Cursor
    if (m_cursorVisible && m_scroll == 0 && style.cursorOn) {
        const QRectF r(m_cursor.x() * cw, m_cursor.y() * ch, cw, ch);
        const QColor cursor = QColor::fromRgb(kCursor);
        if (!style.focused) {
            p->setPen(QPen(cursor, 1));
            p->setBrush(Qt::NoBrush);
            p->drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
        } else if (m_cursorShape == VTERM_PROP_CURSORSHAPE_UNDERLINE) {
            p->fillRect(QRectF(r.left(), r.bottom() - 2, cw, 2), cursor);
        } else if (m_cursorShape == VTERM_PROP_CURSORSHAPE_BAR_LEFT) {
            p->fillRect(QRectF(r.left(), r.top(), 2, ch), cursor);
        } else {
            p->fillRect(r, cursor);
            const Cell c = cellAt(m_pushed + m_cursor.y(), m_cursor.x());
            if (c.ch && c.ch != ' ') {
                p->setFont(fonts[c.bold ? 1 : 0]);
                p->setPen(QColor::fromRgb(m_defaultBg));
                p->drawText(QPointF(r.left(), r.top() + style.ascent), QString::fromUcs4(&c.ch, 1));
            }
        }
    }
}

QFont Terminal::monoFont(int pixelSize)
{
#if defined(Q_OS_MACOS)
    QFont f(QStringLiteral("Menlo"));
#elif defined(Q_OS_WIN)
    QFont f(QStringLiteral("Consolas"));
#else
    QFont f(QStringLiteral("DejaVu Sans Mono"));
#endif
    f.setPixelSize(pixelSize > 0 ? pixelSize : 13);
    return f;
}

QImage Terminal::snapshot() const
{
    Style style = makeStyle(monoFont(10));
    style.cursorOn = false;
    QImage img(qCeil(cols() * style.cellWidth), qCeil(rows() * style.cellHeight), QImage::Format_RGB32);
    img.fill(background());
    QPainter p(&img);
    p.setRenderHint(QPainter::TextAntialiasing);
    paint(&p, style);
    return img;
}
