#pragma once

#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QObject>
#include <QPoint>
#include <QVector>
#include <deque>

#include <vterm.h>

class QPainter;

// A terminal screen: libvterm parses what the remote side sends and keeps
// the screen; we add scrollback, selection and drawing. Lives on the UI
// thread; bytes for the remote side come out of output().
class Terminal : public QObject
{
    Q_OBJECT
public:
    struct Cell {
        char32_t ch = 0;     // 0 = empty
        QRgb fg = 0, bg = 0;
        quint8 width = 1;    // 2 for wide (CJK, emoji), 0 for the right half of one
        bool bold = false, italic = false, underline = false, strike = false, inverse = false;
        bool defaultBg = true;
    };
    using Line = QVector<Cell>;

    explicit Terminal(QObject *parent = nullptr);
    ~Terminal() override;

    int rows() const { return m_rows; }
    int cols() const { return m_cols; }
    void resize(int rows, int cols);

    // From the remote side.
    void feed(const QByteArray &data);

    // Keyboard and mouse, turned into bytes for the remote side.
    enum Mod { NoMod = 0, Shift = 1, Alt = 2, Ctrl = 4 };
    enum Key { Enter = 1, Tab, Backspace, Escape, Up, Down, Left, Right, Insert, Delete, Home, End,
               PageUp, PageDown, F1 = 100 /* F1..F12 = 100..111 */ };
    void sendKey(int key, int mods);
    void sendChar(char32_t c, int mods);
    void sendText(const QString &text);
    void paste(const QString &text);
    // Mouse reporting, when the remote program asked for it (vim, htop, tmux).
    bool mouseReporting() const { return m_mouseMode != 0; }
    void mouseMove(int row, int col, int mods);
    void mouseButton(int button, bool pressed, int row, int col, int mods);

    bool altScreen() const { return m_altScreen; }
    bool cursorVisible() const { return m_cursorVisible; }
    QPoint cursor() const { return m_cursor; } // x = col, y = row
    int cursorShape() const { return m_cursorShape; } // 1 block, 2 underline, 3 bar
    QString title() const { return m_title; }

    // Scrollback. scroll = lines scrolled back from the bottom (0 = live).
    int scrollbackLines() const { return int(m_scrollback.size()); }
    int scroll() const { return m_scroll; }
    void setScroll(int lines);
    void clearScrollback();

    // Selection in "absolute" line numbers that survive scrolling.
    void startSelection(int viewRow, int col, bool words);
    void extendSelection(int viewRow, int col);
    void clearSelection();
    bool hasSelection() const { return m_selStart != m_selEnd; }
    QString selectedText() const;
    // A row of the live screen as plain text (for a recording's first picture).
    QString screenRowText(int row) const;
    void selectAll();

    // Drawing, shared by the view and the sidebar thumbnail.
    struct Style {
        QFont font;
        qreal cellWidth = 8, cellHeight = 16, ascent = 12;
        bool focused = true;
        bool cursorOn = true;
    };
    static Style makeStyle(const QFont &font);
    void paint(QPainter *p, const Style &style) const;
    // The platform's monospaced font (Menlo, Consolas, DejaVu Sans Mono).
    static QFont monoFont(int pixelSize);
    // A small picture of the screen, for the sidebar and the connection card.
    QImage snapshot() const;
    QColor background() const { return QColor::fromRgb(m_defaultBg); }

signals:
    void output(const QByteArray &bytes);
    // What the remote side sent, as it arrived, and a change of size
    // (for recording a session).
    void received(const QByteArray &bytes);
    void sizeChanged();
    void changed();
    void titleChanged();
    void bell();
    void scrollChanged();

private:
    static int cbDamage(VTermRect rect, void *user);
    static int cbMoveCursor(VTermPos pos, VTermPos oldpos, int visible, void *user);
    static int cbSetTermProp(VTermProp prop, VTermValue *val, void *user);
    static int cbBell(void *user);
    static int cbPushLine(int cols, const VTermScreenCell *cells, void *user);
    static int cbPopLine(int cols, VTermScreenCell *cells, void *user);
    static int cbClear(void *user);
    static void cbOutput(const char *s, size_t len, void *user);

    Cell convert(const VTermScreenCell &c) const;
    Cell cellAt(qint64 absLine, int col) const;
    qint64 absLineForView(int viewRow) const { return m_pushed - m_scroll + viewRow; }
    bool isSelected(qint64 line, int col) const;
    void wordBounds(qint64 line, int col, int *from, int *to) const;

    VTerm *m_vt = nullptr;
    VTermScreen *m_screen = nullptr;
    int m_rows = 24, m_cols = 80;
    QPoint m_cursor;
    bool m_cursorVisible = true;
    int m_cursorShape = 1;
    bool m_altScreen = false;
    int m_mouseMode = 0;
    QString m_title;
    QByteArray m_titleBuf;
    QRgb m_defaultFg, m_defaultBg;

    std::deque<Line> m_scrollback;
    qint64 m_pushed = 0; // lines ever pushed into scrollback (absolute line of screen row 0)
    int m_scroll = 0;
    static constexpr int kMaxScrollback = 10000;

    // selection, as (absolute line, col); start may be after end
    QPair<qint64, int> m_selStart{0, 0}, m_selEnd{0, 0};
    QPair<qint64, int> m_selAnchorFrom{0, 0}, m_selAnchorTo{0, 0};
    bool m_selWords = false;
};
