#pragma once

#include <QHash>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

#include "sessions/Session.h"

class QSGTexture;

// Draws a Session's framebuffer and forwards mouse, wheel and keyboard input.
// Scales to fit (keeping aspect ratio) or shows it at the session's zoom.
class RemoteView : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(Session *session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY layoutChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY layoutChanged)
    // The remote screen's size in points at the session's zoom (not fit).
    Q_PROPERTY(qreal zoomedWidth READ zoomedWidth NOTIFY layoutChanged)
    Q_PROPERTY(qreal zoomedHeight READ zoomedHeight NOTIFY layoutChanged)
    // The scale the picture is shown at right now (also when fitting).
    Q_PROPERTY(qreal shownScale READ shownScale NOTIFY layoutChanged)
    // Files from Finder are being dragged over the view (and it would take them).
    Q_PROPERTY(bool dropping READ dropping NOTIFY droppingChanged)
    // Side by side, the pane you're not working in: a click only makes it
    // the active one and doesn't reach the remote computer.
    Q_PROPERTY(bool clickToActivate MEMBER m_clickToActivate NOTIFY clickToActivateChanged)
    // A mouse button is held down over the view (dragging on the remote
    // screen), so the window shouldn't slide underneath.
    Q_PROPERTY(bool buttonsHeld READ buttonsHeld NOTIFY buttonsHeldChanged)
    // The pointer is over the view (it gets the hover events, so a
    // HoverHandler on an item around it doesn't hear of them).
    Q_PROPERTY(bool pointerInside READ pointerInside NOTIFY pointerInsideChanged)
    // A small picture of the session only (the overview map): always
    // fitted, takes no input, redrawn a few times a second at most.
    Q_PROPERTY(bool thumbnail READ thumbnail WRITE setThumbnail NOTIFY thumbnailChanged)

public:
    explicit RemoteView(QQuickItem *parent = nullptr);

    Session *session() const { return m_session; }
    void setSession(Session *s);

    qreal contentWidth() const;
    qreal contentHeight() const;
    qreal zoomedWidth() const;
    qreal zoomedHeight() const;
    qreal shownScale() const;
    bool dropping() const { return m_dropping; }
    bool buttonsHeld() const { return m_held; }
    bool pointerInside() const { return m_inside; }
    bool thumbnail() const { return m_thumbnail; }
    void setThumbnail(bool on);

signals:
    void sessionChanged();
    void layoutChanged();
    void droppingChanged();
    void clickToActivateChanged();
    void buttonsHeldChanged();
    void pointerInsideChanged();
    void thumbnailChanged();
    // Smart zoom on the trackpad (a two-finger double tap) at `pos`.
    void smartZoomed(QPointF pos);
    // A pinch on the trackpad: zoom by `factor` around `pos` (our coordinates).
    void pinched(qreal factor, QPointF pos);
    // The pointer moved over the view (our coordinates), for edge scrolling.
    void pointerMoved(QPointF pos);

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseUngrabEvent() override;
    void hoverMoveEvent(QHoverEvent *e) override;
    void hoverEnterEvent(QHoverEvent *e) override;
    void hoverLeaveEvent(QHoverEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    bool event(QEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    QRectF targetRect() const;
    QPoint toRemote(const QPointF &p) const;
    void sendPointer(const QPointF &pos);
    int buttonMask(Qt::MouseButtons b) const;
    void setHeld(Qt::MouseButtons b);
    bool m_held = false;
    bool m_inside = false;
    bool m_thumbnail = false;
    QTimer *m_thumbTimer = nullptr; // limits how often a thumbnail redraws
    void setInside(bool inside);
    void releaseAllKeys();

    QPointer<Session> m_session;
    bool m_frameDirty = true;
    int m_buttons = 0;
    bool m_clickToActivate = false;
    bool m_swallowClick = false; // the activating click, until its release
    QPointF m_lastPos;
    struct PressedKey { quint32 keysym; quint32 scan; quint32 vk; QString text; };
    QHash<int, PressedKey> m_pressed; // native code → what we sent, so key-up matches key-down
    QSize m_lastViewport;
    void reportViewport();
    QPointF m_wheelAccum;
    bool m_dropping = false;
};
