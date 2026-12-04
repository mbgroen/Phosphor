// Draws the picture behind the icons in Phosphor's macOS disk image: a soft
// green "phosphor screen" with an arrow from the app to the Applications
// folder.
//   render_dmg_background <out-dir>
// Writes dmg-background.png (660x400, the Finder window) and
// dmg-background@2x.png (1320x800, for Retina screens). The icon positions
// must match packaging/macos/dmg_settings.py. Nothing important sits in the
// bottom 60 px: Finder's path and status bars cover it when they're on.
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <cstdio>

namespace {

constexpr int kWidth = 660;
constexpr int kHeight = 400;
constexpr QPointF kAppIcon(170, 215);  // centres of the two icons
constexpr QPointF kAppsIcon(490, 215);

const QColor kTop("#F4FBF8");
const QColor kBottom("#D6F1E6");
const QColor kAccent("#0E9873");
const QColor kGlow("#2BD3A2");
const QColor kText("#162020");
const QColor kTextSecondary("#5C6B67");

QImage draw(double scale)
{
    QImage img(int(kWidth * scale), int(kHeight * scale), QImage::Format_RGB32);
    img.setDevicePixelRatio(1);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.scale(scale, scale);

    // Mint, lighter at the top.
    QLinearGradient bg(0, 0, 0, kHeight);
    bg.setColorAt(0, kTop);
    bg.setColorAt(1, kBottom);
    p.fillRect(QRectF(0, 0, kWidth, kHeight), bg);

    // A soft glow behind each icon.
    for (const QPointF &c : {kAppIcon, kAppsIcon}) {
        QRadialGradient glow(c, 120);
        QColor g = kGlow;
        g.setAlphaF(0.22);
        glow.setColorAt(0, g);
        g.setAlphaF(0);
        glow.setColorAt(1, g);
        p.fillRect(QRectF(0, 0, kWidth, kHeight), glow);
    }

    // Faint scan lines, like a phosphor screen.
    QColor line = kAccent;
    line.setAlphaF(0.035);
    for (double y = 0; y < kHeight; y += 3) p.fillRect(QRectF(0, y, kWidth, 1), line);

    // Heading.
    QFont font; // the system font
    font.setPixelSize(20);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    p.setPen(kText);
    p.drawText(QRectF(0, 34, kWidth, 30), Qt::AlignCenter, QStringLiteral("Drag Phosphor to Applications"));
    font.setPixelSize(13);
    font.setWeight(QFont::Normal);
    p.setFont(font);
    p.setPen(kTextSecondary);
    p.drawText(QRectF(0, 66, kWidth, 22), Qt::AlignCenter,
               QStringLiteral("The first time, right-click Phosphor in Applications and choose Open."));

    // Arrow between the icons, in three fading dashes and a head.
    const double y = kAppIcon.y() - 8; // a little above the icons' centres, clear of their labels
    const double x0 = kAppIcon.x() + 88, x1 = kAppsIcon.x() - 88;
    QPen pen(kAccent, 7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const double dash = (x1 - x0 - 24) / 3.0;
    for (int i = 0; i < 3; ++i) {
        QColor c = kAccent;
        c.setAlphaF(0.35 + 0.25 * i);
        pen.setColor(c);
        p.setPen(pen);
        const double a = x0 + i * (dash + 4);
        p.drawLine(QPointF(a, y), QPointF(a + dash - 10, y));
    }
    pen.setColor(kAccent);
    p.setPen(pen);
    QPainterPath head;
    head.moveTo(x1 - 16, y - 14);
    head.lineTo(x1, y);
    head.lineTo(x1 - 16, y + 14);
    p.drawPath(head);

    p.end();
    return img;
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    if (argc < 2) {
        std::fprintf(stderr, "usage: render_dmg_background <out-dir>\n");
        return 2;
    }
    const QDir out(QString::fromLocal8Bit(argv[1]));
    if (!draw(1).save(out.filePath(QStringLiteral("dmg-background.png")))
        || !draw(2).save(out.filePath(QStringLiteral("dmg-background@2x.png"))))
        return 1;
    return 0;
}
