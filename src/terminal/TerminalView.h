#pragma once

#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>

#include "sessions/Session.h"
#include "terminal/Terminal.h"

// Draws an SSH session's terminal and turns keyboard, mouse and clipboard
// into terminal input. Sizes the remote terminal to fit the item.
class TerminalView : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(Session *session READ session WRITE setSession NOTIFY sessionChanged)
    // Instead of a session: a terminal to show as it is, such as a recording
    // being played (CastPlayer). Its size isn't changed to fit; it's scaled
    // down when the view is smaller. Text can be selected and copied.
    Q_PROPERTY(QObject *playback READ playback WRITE setPlayback NOTIFY sessionChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY fontSizeChanged)
    Q_PROPERTY(bool optionAsMeta READ optionAsMeta WRITE setOptionAsMeta NOTIFY optionsChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(int scrollback READ scrollback NOTIFY scrollChanged)
    Q_PROPERTY(int scroll READ scroll WRITE setScroll NOTIFY scrollChanged)
    Q_PROPERTY(int rows READ rows NOTIFY gridChanged)

public:
    explicit TerminalView(QQuickItem *parent = nullptr);

    Session *session() const { return m_session; }
    void setSession(Session *s);
    QObject *playback() const;
    void setPlayback(QObject *terminal);
    int fontSize() const { return m_fontSize; }
    void setFontSize(int size);
    bool optionAsMeta() const { return m_optionAsMeta; }
    void setOptionAsMeta(bool on);
    bool hasSelection() const { return m_term && m_term->hasSelection(); }
    int scrollback() const { return m_term ? m_term->scrollbackLines() : 0; }
    int scroll() const { return m_term ? m_term->scroll() : 0; }
    void setScroll(int lines);
    int rows() const { return m_term ? m_term->rows() : 0; }

    Q_INVOKABLE void copy();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearScrollback();

    void paint(QPainter *painter) override;

signals:
    void sessionChanged();
    void fontSizeChanged();
    void optionsChanged();
    void selectionChanged();
    void scrollChanged();
    void gridChanged();
    // Right-click (or Control-click on a Mac): show the Copy / Paste menu here.
    void contextMenuRequested(qreal x, qreal y);

protected:
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void updateStyle();
    void updateGrid();
    QPoint cellAt(const QPointF &pos) const; // x = col, y = row; col may equal cols
    int termMods(Qt::KeyboardModifiers m) const;
    void resetBlink();
    void attach(Terminal *term);
    qreal viewScale() const; // below 1 when a played-back screen doesn't fit

    QPointer<Session> m_session;
    QPointer<Terminal> m_term;
    bool m_playback = false;
    int m_fontSize = 13;
    bool m_optionAsMeta = false;
    Terminal::Style m_style;
    QTimer m_blink;
    bool m_blinkOn = true;
    bool m_selecting = false;
    int m_mouseButton = 0; // button being reported to the remote program
    qreal m_wheelAccum = 0;
    static constexpr qreal kPadding = 8;
};
