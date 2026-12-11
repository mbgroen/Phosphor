#include "TerminalView.h"

#include "sessions/SshSession.h"

#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QPainter>
#include <QtMath>

TerminalView::TerminalView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setFlag(ItemIsFocusScope, true);
    setFlag(ItemAcceptsInputMethod, true);
    setAcceptedMouseButtons(Qt::AllButtons);
    setCursor(Qt::IBeamCursor);
    setOpaquePainting(true);
    setAntialiasing(false);
    m_blink.setInterval(530);
    connect(&m_blink, &QTimer::timeout, this, [this] { m_blinkOn = !m_blinkOn; update(); });
    updateStyle();
}

void TerminalView::attach(Terminal *term)
{
    if (m_term) disconnect(m_term, nullptr, this, nullptr);
    m_term = term;
    if (m_term) {
        connect(m_term, &Terminal::changed, this, [this] { update(); emit selectionChanged(); });
        connect(m_term, &Terminal::scrollChanged, this, &TerminalView::scrollChanged);
        if (m_playback)
            connect(m_term, &Terminal::sizeChanged, this, [this] { update(); emit gridChanged(); });
    }
}

QObject *TerminalView::playback() const
{
    return m_playback ? m_term.data() : nullptr;
}

void TerminalView::setPlayback(QObject *terminal)
{
    auto *term = qobject_cast<Terminal *>(terminal);
    if (m_playback && term == m_term) return;
    m_session = nullptr;
    m_playback = term != nullptr;
    attach(term);
    emit sessionChanged();
    emit scrollChanged();
    emit gridChanged();
    update();
}

void TerminalView::setSession(Session *s)
{
    if (s == m_session) return;
    m_session = s;
    m_playback = false;
    attach(s ? s->terminal() : nullptr);
    if (m_session) {
        const QVariantMap ssh = m_session->connection().value("ssh").toMap();
        if (ssh.value("fontSize").toInt() > 0) setFontSize(ssh.value("fontSize").toInt());
        setOptionAsMeta(ssh.value("optionAsMeta").toBool());
    }
    updateGrid();
    emit sessionChanged();
    emit scrollChanged();
    update();
}

void TerminalView::setFontSize(int size)
{
    size = qBound(8, size, 40);
    if (size == m_fontSize) return;
    m_fontSize = size;
    updateStyle();
    updateGrid();
    emit fontSizeChanged();
    update();
}

void TerminalView::setOptionAsMeta(bool on)
{
    if (on == m_optionAsMeta) return;
    m_optionAsMeta = on;
    emit optionsChanged();
}

void TerminalView::setScroll(int lines)
{
    if (m_term) m_term->setScroll(lines);
}

void TerminalView::updateStyle()
{
    m_style = Terminal::makeStyle(Terminal::monoFont(m_fontSize));
}

void TerminalView::updateGrid()
{
    if (!m_term || width() <= 0 || height() <= 0) return;
    if (m_playback) { // shown at the size it has, scaled to fit
        emit gridChanged();
        update();
        return;
    }
    const int cols = qMax(10, int((width() - 2 * kPadding) / m_style.cellWidth));
    const int rows = qMax(2, int((height() - 2 * kPadding) / m_style.cellHeight));
    if (m_session) m_session->setTerminalSize(rows, cols);
    else
        m_term->resize(rows, cols);
    emit gridChanged();
}

void TerminalView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) updateGrid();
}

void TerminalView::paint(QPainter *p)
{
    const QColor bg = m_term ? m_term->background() : QColor(0x0B, 0x0F, 0x10);
    p->fillRect(QRectF(0, 0, width(), height()), bg);
    if (!m_term) return;
    p->setRenderHint(QPainter::TextAntialiasing, true);
    p->translate(kPadding, kPadding);
    const qreal scale = viewScale();
    if (scale < 1) {
        p->setRenderHint(QPainter::SmoothPixmapTransform, true);
        p->scale(scale, scale);
    }
    Terminal::Style style = m_style;
    style.focused = hasActiveFocus();
    style.cursorOn = m_blinkOn || !hasActiveFocus();
    m_term->paint(p, style);
}

qreal TerminalView::viewScale() const
{
    if (!m_playback || !m_term) return 1;
    const qreal w = m_term->cols() * m_style.cellWidth, h = m_term->rows() * m_style.cellHeight;
    if (w <= 0 || h <= 0) return 1;
    return qMin<qreal>(1, qMin((width() - 2 * kPadding) / w, (height() - 2 * kPadding) / h));
}

QPoint TerminalView::cellAt(const QPointF &pos) const
{
    if (!m_term) return {};
    const qreal s = qMax<qreal>(viewScale(), 0.05);
    const int col = qBound(0, int(qFloor((pos.x() - kPadding) / s / m_style.cellWidth + 0.5)), m_term->cols());
    const int row = qBound(0, int((pos.y() - kPadding) / s / m_style.cellHeight), m_term->rows() - 1);
    return QPoint(col, row);
}

void TerminalView::resetBlink()
{
    m_blinkOn = true;
    if (hasActiveFocus()) m_blink.start();
}

// ---- clipboard ----

void TerminalView::copy()
{
    if (m_term && m_term->hasSelection())
        QGuiApplication::clipboard()->setText(m_term->selectedText());
}

void TerminalView::paste()
{
    if (m_term && m_session && !m_session->viewOnly())
        m_term->paste(QGuiApplication::clipboard()->text());
}

void TerminalView::selectAll()
{
    if (m_term) m_term->selectAll();
}

void TerminalView::clearScrollback()
{
    if (m_term) m_term->clearScrollback();
}

// ---- keyboard ----

int TerminalView::termMods(Qt::KeyboardModifiers m) const
{
    int mods = 0;
    if (m & Qt::ShiftModifier) mods |= Terminal::Shift;
    if (m & Qt::ControlModifier) mods |= Terminal::Ctrl; // the Control key, also on macOS
#ifdef Q_OS_MACOS
    if ((m & Qt::AltModifier) && m_optionAsMeta) mods |= Terminal::Alt;
#else
    if (m & Qt::AltModifier) mods |= Terminal::Alt;
#endif
    return mods;
}

bool TerminalView::event(QEvent *e)
{
    // Let the terminal have Ctrl-keys (Ctrl+K, Ctrl+N…) instead of the app's
    // shortcuts; the app keeps Command (macOS) or Ctrl+Shift (elsewhere).
    if (e->type() == QEvent::ShortcutOverride && !m_playback) {
        auto *ke = static_cast<QKeyEvent *>(e);
#ifdef Q_OS_MACOS
        const bool appShortcut = ke->modifiers() & Qt::MetaModifier;
#else
        const bool appShortcut = (ke->modifiers() & Qt::ControlModifier) && (ke->modifiers() & Qt::ShiftModifier);
#endif
        if (!appShortcut) { e->accept(); return true; }
    }
    return QQuickPaintedItem::event(e);
}

void TerminalView::keyPressEvent(QKeyEvent *e)
{
    // A played-back screen only takes the app's own shortcuts (copy, text
    // size); other keys go on to the player (space, arrows).
    if (!m_term || (!m_session && !m_playback)) { e->ignore(); return; }
    const Qt::KeyboardModifiers m = e->modifiers();
    const int key = e->key();

#ifdef Q_OS_MACOS
    const bool command = m & Qt::MetaModifier; // Command, with AA_MacDontSwapCtrlAndMeta
#else
    const bool command = (m & Qt::ControlModifier) && (m & Qt::ShiftModifier);
#endif
    if (command) {
        switch (key) {
        case Qt::Key_C: copy(); break;
        case Qt::Key_V: paste(); break;
        case Qt::Key_A: selectAll(); break;
        case Qt::Key_Plus: case Qt::Key_Equal: setFontSize(m_fontSize + 1); break;
        case Qt::Key_Minus: case Qt::Key_Underscore: setFontSize(m_fontSize - 1); break;
        case Qt::Key_0: case Qt::Key_ParenRight: {
            const int saved = m_session ? m_session->connection().value("ssh").toMap().value("fontSize").toInt() : 0;
            setFontSize(saved > 0 ? saved : 13);
            break;
        }
        case Qt::Key_Up: m_term->setScroll(m_term->scroll() + 1); break;
        case Qt::Key_Down: m_term->setScroll(m_term->scroll() - 1); break;
        case Qt::Key_PageUp: m_term->setScroll(m_term->scroll() + m_term->rows() - 1); break;
        case Qt::Key_PageDown: m_term->setScroll(m_term->scroll() - m_term->rows() + 1); break;
        case Qt::Key_Home: m_term->setScroll(m_term->scrollbackLines()); break;
        case Qt::Key_End: m_term->setScroll(0); break;
        default: e->ignore(); return;
        }
        e->accept();
        return;
    }
    if (!m_session) { e->ignore(); return; }
    if (m_session->viewOnly() || m_session->statusValue() != Session::Status::Connected) { e->accept(); return; }

    // Shift+PageUp/Down scroll back, like most terminals.
    if ((m & Qt::ShiftModifier) && !m_term->altScreen() && (key == Qt::Key_PageUp || key == Qt::Key_PageDown)) {
        const int page = m_term->rows() - 1;
        m_term->setScroll(m_term->scroll() + (key == Qt::Key_PageUp ? page : -page));
        e->accept();
        return;
    }

    resetBlink();
    m_term->clearSelection();
    const int mods = termMods(m);
    int special = 0;
    switch (key) {
    case Qt::Key_Return: case Qt::Key_Enter: special = Terminal::Enter; break;
    case Qt::Key_Tab: special = Terminal::Tab; break;
    case Qt::Key_Backtab: m_term->sendKey(Terminal::Tab, mods | Terminal::Shift); e->accept(); return;
    case Qt::Key_Backspace: special = Terminal::Backspace; break;
    case Qt::Key_Escape: special = Terminal::Escape; break;
    case Qt::Key_Up: special = Terminal::Up; break;
    case Qt::Key_Down: special = Terminal::Down; break;
    case Qt::Key_Left: special = Terminal::Left; break;
    case Qt::Key_Right: special = Terminal::Right; break;
    case Qt::Key_Insert: special = Terminal::Insert; break;
    case Qt::Key_Delete: special = Terminal::Delete; break;
    case Qt::Key_Home: special = Terminal::Home; break;
    case Qt::Key_End: special = Terminal::End; break;
    case Qt::Key_PageUp: special = Terminal::PageUp; break;
    case Qt::Key_PageDown: special = Terminal::PageDown; break;
    default:
        if (key >= Qt::Key_F1 && key <= Qt::Key_F12) special = Terminal::F1 + (key - Qt::Key_F1);
        break;
    }
    if (special) {
        m_term->sendKey(special, mods);
        e->accept();
        return;
    }

    // Control combinations: use the key, not the text (which may already be a control code).
    if (m & Qt::ControlModifier) {
        char32_t c = 0;
        if (key >= Qt::Key_A && key <= Qt::Key_Z) c = char32_t('a' + (key - Qt::Key_A));
        else if (key == Qt::Key_Space || key == Qt::Key_At || key == Qt::Key_2) c = ' ';
        else if (key == Qt::Key_BracketLeft || key == Qt::Key_3) c = '[';
        else if (key == Qt::Key_Backslash || key == Qt::Key_4) c = '\\';
        else if (key == Qt::Key_BracketRight || key == Qt::Key_5) c = ']';
        else if (key == Qt::Key_AsciiCircum || key == Qt::Key_6) c = '^';
        else if (key == Qt::Key_Underscore || key == Qt::Key_Minus || key == Qt::Key_7) c = '_';
        else if (key == Qt::Key_Slash) c = '_';
        if (c) {
            m_term->sendChar(c, mods & ~Terminal::Shift);
            e->accept();
            return;
        }
    }

    // Option as Meta: send ESC + the plain key instead of the special character.
    if ((mods & Terminal::Alt) && key >= 0x20 && key < 0x7F) {
        char32_t c = char32_t(key);
        if (c >= 'A' && c <= 'Z' && !(m & Qt::ShiftModifier)) c = c - 'A' + 'a';
        m_term->sendChar(c, Terminal::Alt);
        e->accept();
        return;
    }

    const QString text = e->text();
    if (!text.isEmpty()) {
        for (char32_t c : text.toUcs4())
            if (c >= 0x20 && c != 0x7F) m_term->sendChar(c, 0);
        e->accept();
        return;
    }
    e->ignore();
}

void TerminalView::inputMethodEvent(QInputMethodEvent *e)
{
    // Dead keys and input methods (é, ñ, CJK) arrive here.
    if (m_term && m_session && !m_session->viewOnly() && !e->commitString().isEmpty())
        m_term->sendText(e->commitString());
    e->accept();
}

QVariant TerminalView::inputMethodQuery(Qt::InputMethodQuery query) const
{
    switch (query) {
    case Qt::ImEnabled: return true;
    case Qt::ImHints: return int(Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    case Qt::ImCursorRectangle: {
        if (!m_term) return QRectF();
        const QPoint c = m_term->cursor();
        return QRectF(kPadding + c.x() * m_style.cellWidth, kPadding + c.y() * m_style.cellHeight,
                      m_style.cellWidth, m_style.cellHeight);
    }
    case Qt::ImFont: return m_style.font;
    default: return QQuickPaintedItem::inputMethodQuery(query);
    }
}

// ---- mouse ----

static int termButton(Qt::MouseButton b)
{
    switch (b) {
    case Qt::LeftButton: return 1;
    case Qt::MiddleButton: return 2;
    case Qt::RightButton: return 3;
    default: return 0;
    }
}

void TerminalView::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    if (!m_term) return;
    const QPoint cell = cellAt(e->position());
    const bool menuClick = e->button() == Qt::RightButton
#if defined(Q_OS_MACOS)
        || (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier)) // Control-click (AA_MacDontSwapCtrlAndMeta)
#endif
        ;
    // Programs like vim, htop and tmux can ask for the mouse; Shift selects anyway.
    if (m_term->mouseReporting() && !(e->modifiers() & Qt::ShiftModifier) && m_session && !m_session->viewOnly()) {
        m_mouseButton = termButton(e->button());
        if (m_mouseButton)
            m_term->mouseButton(m_mouseButton, true, cell.y(), qMin(cell.x(), m_term->cols() - 1), termMods(e->modifiers()));
        e->accept();
        return;
    }
    if (menuClick) { emit contextMenuRequested(e->position().x(), e->position().y()); e->accept(); return; }
    if (e->button() == Qt::MiddleButton) { paste(); e->accept(); return; }
    if (e->button() != Qt::LeftButton) { e->ignore(); return; }
    m_selecting = true;
    m_term->startSelection(cell.y(), cell.x(), false);
    e->accept();
}

void TerminalView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (!m_term || e->button() != Qt::LeftButton || (m_term->mouseReporting() && !(e->modifiers() & Qt::ShiftModifier))) {
        mousePressEvent(e);
        return;
    }
    const QPointF p = e->position();
    const int col = qBound(0, int((p.x() - kPadding) / qMax<qreal>(viewScale(), 0.05) / m_style.cellWidth), m_term->cols() - 1);
    m_selecting = true;
    m_term->startSelection(cellAt(p).y(), col, true);
    e->accept();
}

void TerminalView::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_term) return;
    const QPoint cell = cellAt(e->position());
    if (m_mouseButton) {
        m_term->mouseMove(cell.y(), qMin(cell.x(), m_term->cols() - 1), termMods(e->modifiers()));
        return;
    }
    if (!m_selecting) return;
    // Dragging past the top or bottom scrolls.
    if (e->position().y() < 0) m_term->setScroll(m_term->scroll() + 1);
    else if (e->position().y() > height()) m_term->setScroll(m_term->scroll() - 1);
    m_term->extendSelection(cell.y(), cell.x());
}

void TerminalView::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_term) return;
    if (m_mouseButton) {
        const QPoint cell = cellAt(e->position());
        m_term->mouseButton(m_mouseButton, false, cell.y(), qMin(cell.x(), m_term->cols() - 1), termMods(e->modifiers()));
        m_mouseButton = 0;
        return;
    }
    m_selecting = false;
#ifdef Q_OS_LINUX
    if (m_term->hasSelection())
        QGuiApplication::clipboard()->setText(m_term->selectedText(), QClipboard::Selection);
#endif
}

void TerminalView::wheelEvent(QWheelEvent *e)
{
    if (!m_term) return;
    const qreal dy = e->pixelDelta().isNull() ? e->angleDelta().y() / 120.0 * 3 * m_style.cellHeight
                                             : e->pixelDelta().y();
    m_wheelAccum += dy;
    const int lines = int(m_wheelAccum / m_style.cellHeight);
    if (lines == 0) { e->accept(); return; }
    m_wheelAccum -= lines * m_style.cellHeight;

    const bool canSend = m_session && !m_session->viewOnly() && m_session->statusValue() == Session::Status::Connected;
    if (m_term->mouseReporting() && canSend) {
        const QPoint cell = cellAt(e->position());
        const int button = lines > 0 ? 4 : 5;
        for (int i = 0; i < qAbs(lines); ++i) {
            m_term->mouseButton(button, true, cell.y(), qMin(cell.x(), m_term->cols() - 1), 0);
            m_term->mouseButton(button, false, cell.y(), qMin(cell.x(), m_term->cols() - 1), 0);
        }
    } else if (m_term->altScreen() && canSend) {
        // Full-screen programs without mouse support (less, man): arrow keys.
        for (int i = 0; i < qAbs(lines); ++i)
            m_term->sendKey(lines > 0 ? Terminal::Up : Terminal::Down, 0);
    } else {
        m_term->setScroll(m_term->scroll() + lines);
    }
    e->accept();
}

void TerminalView::focusInEvent(QFocusEvent *e)
{
    QQuickPaintedItem::focusInEvent(e);
    resetBlink();
    update();
}

void TerminalView::focusOutEvent(QFocusEvent *e)
{
    QQuickPaintedItem::focusOutEvent(e);
    m_blink.stop();
    m_blinkOn = true;
    update();
}
