#include "RemoteView.h"

#include <QNativeGestureEvent>
#include "KeyMap.h"

#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QMimeData>
#include <QDropEvent>
#include <QUrl>
#include <QPixmap>
#include <QQuickWindow>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>

namespace {
QStringList localFiles(const QMimeData *data)
{
    QStringList paths;
    if (!data->hasUrls()) return paths;
    for (const QUrl &u : data->urls())
        if (u.isLocalFile()) paths << u.toLocalFile();
    return paths;
}
} // namespace

RemoteView::RemoteView(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setFlag(ItemIsFocusScope, true);
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setClip(true);
    setFlag(ItemAcceptsDrops, true);
}

void RemoteView::setThumbnail(bool on)
{
    if (on == m_thumbnail) return;
    m_thumbnail = on;
    if (on) {
        setAcceptedMouseButtons(Qt::NoButton);
        setAcceptHoverEvents(false);
        setFlag(ItemAcceptsDrops, false);
        setActiveFocusOnTab(false);
        m_thumbTimer = new QTimer(this);
        m_thumbTimer->setSingleShot(true);
        m_thumbTimer->setInterval(250);
        connect(m_thumbTimer, &QTimer::timeout, this, [this] { m_frameDirty = true; update(); });
    }
    // Set after the session (QML may do it in that order): hook it up again.
    if (Session *s = m_session) {
        disconnect(s, nullptr, this, nullptr);
        m_session = nullptr;
        setSession(s);
    }
    m_frameDirty = true;
    emit thumbnailChanged();
    emit layoutChanged();
    update();
}

void RemoteView::setSession(Session *s)
{
    if (s == m_session) return;
    if (m_session) disconnect(m_session, nullptr, this, nullptr);
    m_session = s;
    if (m_session && m_thumbnail) {
        // Just the picture: no cursor, clipboard or window size to look after.
        connect(m_session, &Session::frameUpdated, this, [this] { if (!m_thumbTimer->isActive()) m_thumbTimer->start(); });
        connect(m_session, &Session::frameSizeChanged, this, [this] { m_frameDirty = true; emit layoutChanged(); update(); });
    } else if (m_session) {
        connect(m_session, &Session::frameUpdated, this, [this] { m_frameDirty = true; update(); });
        connect(m_session, &Session::frameSizeChanged, this, [this] { m_frameDirty = true; emit layoutChanged(); update(); });
        connect(m_session, &Session::optionsChanged, this, [this] { emit layoutChanged(); update(); });
        connect(m_session, &Session::cursorChanged, this, [this](const QImage &img, int hx, int hy) {
            if (img.isNull()) setCursor(Qt::ArrowCursor); // the system default
            else setCursor(QCursor(QPixmap::fromImage(img), hx, hy));
        });
        connect(m_session, &Session::remoteClipboard, this, [](const QString &text) {
            QGuiApplication::clipboard()->setText(text);
        });
        connect(m_session, &Session::remoteClipboardImage, this, [](const QImage &image) {
            QGuiApplication::clipboard()->setImage(image);
        });
        connect(m_session, &Session::remoteClipboardFiles, this, [](const QStringList &paths) {
            QList<QUrl> urls;
            for (const QString &p : paths) urls << QUrl::fromLocalFile(p);
            auto *data = new QMimeData;
            data->setUrls(urls);
            QGuiApplication::clipboard()->setMimeData(data);
        });
    }
    m_frameDirty = true;
    m_lastViewport = QSize();
    reportViewport();
    emit sessionChanged();
    emit layoutChanged();
    update();
}

qreal RemoteView::contentWidth() const
{
    return m_session ? m_session->frameWidth() : 0;
}

qreal RemoteView::contentHeight() const
{
    return m_session ? m_session->frameHeight() : 0;
}

qreal RemoteView::zoomedWidth() const
{
    return m_session ? m_session->frameWidth() * qMax<qreal>(m_session->zoom(), 0) / m_session->pixelRatio() : 0;
}

qreal RemoteView::zoomedHeight() const
{
    return m_session ? m_session->frameHeight() * qMax<qreal>(m_session->zoom(), 0) / m_session->pixelRatio() : 0;
}

qreal RemoteView::shownScale() const
{
    if (!m_session || m_session->frameWidth() <= 0) return 1;
    if (!m_session->scaleToFit() && !m_thumbnail) return m_session->zoom() / m_session->pixelRatio();
    return qMin(width() / m_session->frameWidth(), height() / m_session->frameHeight());
}

QRectF RemoteView::targetRect() const
{
    if (!m_session || m_session->frameWidth() <= 0) return {};
    const qreal fw = m_session->frameWidth(), fh = m_session->frameHeight();
    const qreal s = shownScale();
    const qreal w = fw * s, h = fh * s;
    // Centred while smaller than the view; the QML Flickable scrolls us when larger.
    return QRectF(qMax<qreal>(0, (width() - w) / 2), qMax<qreal>(0, (height() - h) / 2), w, h);
}

QSGNode *RemoteView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (!m_session || m_session->frameWidth() <= 0) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    if (m_frameDirty || !node->texture()) {
        QSGTexture *tex = nullptr;
        QImage thumb;
        const qreal dpr = window()->effectiveDevicePixelRatio();
        const QSize px = (targetRect().size() * dpr).toSize().expandedTo(QSize(1, 1));
        {
            QMutexLocker lock(&m_session->frameMutex());
            const QImage &frame = m_session->frameImage();
            if (!frame.isNull() && m_thumbnail) {
                // Under the lock only a quick step down to three times the
                // map's size (the session waits for the lock to draw the next
                // frame); the smooth part is done after it, below. A large
                // screen (5K, several monitors) doesn't hold the session up.
                const QSize mid = (px * 3).boundedTo(frame.size());
                thumb = mid.width() * 1.2 < frame.width()
                            ? frame.scaled(mid, Qt::KeepAspectRatio, Qt::FastTransformation)
                            : frame.copy();
            } else if (!frame.isNull()) {
                tex = window()->createTextureFromImage(frame);
            }
        }
        if (!thumb.isNull()) {
            // Smoothly, so text and edges don't shimmer the way a large
            // picture drawn very small does.
            tex = window()->createTextureFromImage(thumb.scaled(px, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
        if (tex) node->setTexture(tex);
        m_frameDirty = false;
    }
    if (!node->texture()) {
        delete node;
        return nullptr;
    }
    // Sharp pixels when each remote pixel covers a whole number of screen
    // pixels (100% and 200% on a Retina screen, say), smooth otherwise.
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const qreal perPixel = shownScale() * dpr;
    const bool whole = !m_thumbnail && perPixel >= 1 && qAbs(perPixel - qRound(perPixel)) < 0.01;
    node->setFiltering(whole ? QSGTexture::Nearest : QSGTexture::Linear);
    node->setRect(targetRect());
    return node;
}

QPoint RemoteView::toRemote(const QPointF &p) const
{
    const QRectF r = targetRect();
    if (r.isEmpty() || !m_session) return {};
    const qreal x = (p.x() - r.x()) * m_session->frameWidth() / r.width();
    const qreal y = (p.y() - r.y()) * m_session->frameHeight() / r.height();
    return QPoint(qBound(0, int(x), m_session->frameWidth() - 1),
                  qBound(0, int(y), m_session->frameHeight() - 1));
}

int RemoteView::buttonMask(Qt::MouseButtons b) const
{
    int m = 0;
    if (b & Qt::LeftButton) m |= 1;
    if (b & Qt::MiddleButton) m |= 2;
    if (b & Qt::RightButton) m |= 4;
    return m;
}

void RemoteView::setHeld(Qt::MouseButtons b)
{
    const bool held = b != Qt::NoButton;
    if (held == m_held) return;
    m_held = held;
    emit buttonsHeldChanged();
}

void RemoteView::sendPointer(const QPointF &pos)
{
    if (!m_session) return;
    m_lastPos = pos;
    emit pointerMoved(pos);
    const QPoint rp = toRemote(pos);
    m_session->pointerEvent(rp.x(), rp.y(), m_buttons);
}

void RemoteView::mousePressEvent(QMouseEvent *e)
{
    if (m_clickToActivate) {
        m_swallowClick = true;
        forceActiveFocus(Qt::MouseFocusReason);
        e->accept();
        return;
    }
    forceActiveFocus(Qt::MouseFocusReason);
    m_buttons = buttonMask(e->buttons());
    setHeld(e->buttons());
    sendPointer(e->position());
    e->accept();
}

void RemoteView::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_swallowClick) {
        if (!e->buttons()) m_swallowClick = false;
        e->accept();
        return;
    }
    m_buttons = buttonMask(e->buttons());
    setHeld(e->buttons());
    sendPointer(e->position());
    e->accept();
}

void RemoteView::mouseMoveEvent(QMouseEvent *e)
{
    if (m_swallowClick) return;
    m_buttons = buttonMask(e->buttons());
    sendPointer(e->position());
}

void RemoteView::mouseUngrabEvent()
{
    // The press went somewhere else (a menu opened, the window lost focus):
    // no button is held as far as the view is concerned any more.
    setHeld(Qt::NoButton);
}

void RemoteView::setInside(bool inside)
{
    if (inside == m_inside) return;
    m_inside = inside;
    emit pointerInsideChanged();
}

void RemoteView::hoverEnterEvent(QHoverEvent *e)
{
    setInside(true);
    sendPointer(e->position());
}

void RemoteView::hoverLeaveEvent(QHoverEvent *e)
{
    Q_UNUSED(e)
    setInside(false);
}

void RemoteView::hoverMoveEvent(QHoverEvent *e)
{
    setInside(true);
    sendPointer(e->position());
}

void RemoteView::wheelEvent(QWheelEvent *e)
{
    if (!m_session) return;
    // Trackpads send many small deltas; one VNC wheel "click" per 120 units.
    QPointF d = e->pixelDelta().isNull() ? QPointF(e->angleDelta()) : QPointF(e->pixelDelta()) * 4;
    m_wheelAccum += d;
    const QPoint rp = toRemote(e->position());
    auto click = [&](int bit) {
        m_session->pointerEvent(rp.x(), rp.y(), m_buttons | bit);
        m_session->pointerEvent(rp.x(), rp.y(), m_buttons);
    };
    while (m_wheelAccum.y() >= 120) { click(8); m_wheelAccum.ry() -= 120; }
    while (m_wheelAccum.y() <= -120) { click(16); m_wheelAccum.ry() += 120; }
    while (m_wheelAccum.x() >= 120) { click(32); m_wheelAccum.rx() -= 120; }
    while (m_wheelAccum.x() <= -120) { click(64); m_wheelAccum.rx() += 120; }
    e->accept();
}

static int keyId(QKeyEvent *e)
{
    if (e->nativeScanCode()) return int(e->nativeScanCode());
    if (e->nativeVirtualKey()) return int(e->nativeVirtualKey()) | 0x10000;
    return e->key() | 0x20000;
}

void RemoteView::keyPressEvent(QKeyEvent *e)
{
    if (!m_session) return;
    const quint32 ks = KeyMap::keysymFor(e);
    if (ks == 0 && e->nativeVirtualKey() == 0 && e->nativeScanCode() == 0) return;
    const PressedKey k{ks, e->nativeScanCode(), e->nativeVirtualKey(), e->text()};
    m_pressed.insert(keyId(e), k);
    m_session->keyEventEx(k.keysym, k.scan, k.vk, k.text, true);
    e->accept();
}

void RemoteView::keyReleaseEvent(QKeyEvent *e)
{
    if (!m_session) return;
    const int id = keyId(e);
    const PressedKey k = m_pressed.contains(id)
        ? m_pressed.take(id)
        : PressedKey{KeyMap::keysymFor(e), e->nativeScanCode(), e->nativeVirtualKey(), e->text()};
    m_session->keyEventEx(k.keysym, k.scan, k.vk, k.text, false);
    e->accept();
}

void RemoteView::focusInEvent(QFocusEvent *e)
{
    QQuickItem::focusInEvent(e);
    // Send our clipboard when the user comes back to the session.
    if (m_session) {
        const QMimeData *data = QGuiApplication::clipboard()->mimeData();
        const QStringList files = data ? localFiles(data) : QStringList();
        // Files copied in Finder (which also offers their names as text).
        if (!files.isEmpty() && m_session->acceptsFiles())
            m_session->sendClipboardFiles(files);
        else if (data && data->hasText() && !data->text().isEmpty())
            m_session->sendClipboardText(data->text());
        else if (data && data->hasImage() && m_session->acceptsClipboardImages())
            m_session->sendClipboardImage(qvariant_cast<QImage>(data->imageData()));
    }
}

void RemoteView::focusOutEvent(QFocusEvent *e)
{
    releaseAllKeys();
    if (m_session) m_session->viewDeactivated();
    QQuickItem::focusOutEvent(e);
}

void RemoteView::releaseAllKeys()
{
    // Avoid "stuck" modifiers on the remote side after Cmd-Tab etc.
    if (m_session)
        for (const PressedKey &k : std::as_const(m_pressed))
            m_session->keyEventEx(k.keysym, k.scan, k.vk, k.text, false);
    m_pressed.clear();
}

void RemoteView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (m_thumbnail) m_frameDirty = true; // scaled to its size
    reportViewport();
    update();
}

void RemoteView::itemChange(ItemChange change, const ItemChangeData &value)
{
    // A thumbnail isn't redrawn while hidden: catch up when it's shown.
    if (change == ItemVisibleHasChanged && value.boolValue && m_thumbnail) {
        m_frameDirty = true;
        update();
    }
    QQuickItem::itemChange(change, value);
}

bool RemoteView::event(QEvent *e)
{
    // Pinch on a trackpad (macOS sends it as a native gesture).
    if (e->type() == QEvent::NativeGesture) {
        auto *g = static_cast<QNativeGestureEvent *>(e);
        if (g->gestureType() == Qt::ZoomNativeGesture) {
            emit pinched(1 + g->value(), g->position());
            return true;
        }
        // macOS recognises the two-finger double tap itself and sends only
        // this, not the taps (a two-finger tap's right-click waits until
        // it's sure there's no second tap), so nothing reaches the remote.
        if (g->gestureType() == Qt::SmartZoomNativeGesture) {
            emit smartZoomed(g->position());
            return true;
        }
    }
    return QQuickItem::event(e);
}

void RemoteView::reportViewport()
{
    if (!m_session || m_thumbnail || width() <= 0 || height() <= 0) return;
    // In fit mode the view is the window area; zoomed in, the Flickable makes
    // us as large as the remote screen, so there's nothing to report. Except
    // once: a session that opens zoomed in still starts at the window's size.
    if (!m_session->scaleToFit() && !m_lastViewport.isEmpty()) return;
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const QSize px(qRound(width() * dpr), qRound(height() * dpr));
    if (px == m_lastViewport) return;
    m_lastViewport = px;
    m_session->setViewportSize(px, dpr);
}

// ---- files dragged onto the session ----

void RemoteView::dragEnterEvent(QDragEnterEvent *e)
{
    if (m_session && m_session->acceptsFiles() && !localFiles(e->mimeData()).isEmpty()) {
        e->setDropAction(Qt::CopyAction);
        e->accept();
        m_dropping = true;
        emit droppingChanged();
    } else {
        e->ignore();
    }
}

void RemoteView::dragMoveEvent(QDragMoveEvent *e)
{
    e->setDropAction(Qt::CopyAction);
    e->accept();
}

void RemoteView::dragLeaveEvent(QDragLeaveEvent *e)
{
    m_dropping = false;
    emit droppingChanged();
    e->accept();
}

void RemoteView::dropEvent(QDropEvent *e)
{
    m_dropping = false;
    emit droppingChanged();
    const QStringList files = localFiles(e->mimeData());
    if (!m_session || files.isEmpty()) { e->ignore(); return; }
    e->setDropAction(Qt::CopyAction);
    e->accept();
    forceActiveFocus(Qt::OtherFocusReason);
    m_session->dropFiles(files);
}
