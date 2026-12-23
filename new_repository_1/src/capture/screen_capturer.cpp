#include "masiauto/capture/screen_capturer.hpp"

#include <QBuffer>
#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>

namespace masiauto {

ScreenCapturer::ScreenCapturer() = default;
ScreenCapturer::~ScreenCapturer() = default;

namespace {

QScreen* resolveScreen(int screenIndex)
{
    const QList<QScreen*> screens = QGuiApplication::screens();
    if (screenIndex >= 0 && screenIndex < screens.size()) {
        return screens.at(screenIndex);
    }
    return QGuiApplication::primaryScreen();
}

} // namespace

int ScreenCapturer::screenCount()
{
    return QGuiApplication::screens().size();
}

QRect ScreenCapturer::screenGeometry(int screenIndex)
{
    QScreen* screen = resolveScreen(screenIndex);
    return screen ? screen->geometry() : QRect();
}

QRect ScreenCapturer::virtualDesktopGeometry()
{
    QScreen* primary = QGuiApplication::primaryScreen();
    return primary ? primary->virtualGeometry() : QRect();
}

QImage ScreenCapturer::captureScreen(int screenIndex) const
{
    QScreen* targetScreen = resolveScreen(screenIndex);
    if (!targetScreen) {
        return QImage();
    }
    // WId = 0 captures the entire desktop on that screen (works in Qt 5.12 & Qt 6)
    const QPixmap pixmap = targetScreen->grabWindow(0);
    return pixmap.toImage();
}

QImage ScreenCapturer::captureRegion(const QRect& region, int screenIndex) const
{
    if (!region.isValid() || region.isEmpty()) {
        return QImage();
    }
    QScreen* targetScreen = resolveScreen(screenIndex);
    if (!targetScreen) {
        return QImage();
    }
    const QPixmap pixmap = targetScreen->grabWindow(0, region.x(), region.y(), region.width(), region.height());
    return pixmap.toImage();
}

QByteArray ScreenCapturer::captureAsCompressed(const char* format, int quality, int screenIndex) const
{
    const QImage img = captureScreen(screenIndex);
    if (img.isNull()) {
        return QByteArray();
    }
    QByteArray byteArray;
    QBuffer buffer(&byteArray);
    buffer.open(QIODevice::WriteOnly);
    if (!img.save(&buffer, format, quality)) {
        return QByteArray();
    }
    return byteArray;
}

QByteArray ScreenCapturer::captureRegionAsCompressed(const QRect& region,
                                                     const char* format,
                                                     int quality,
                                                     int screenIndex) const
{
    const QImage img = captureRegion(region, screenIndex);
    if (img.isNull()) {
        return QByteArray();
    }
    QByteArray byteArray;
    QBuffer buffer(&byteArray);
    buffer.open(QIODevice::WriteOnly);
    if (!img.save(&buffer, format, quality)) {
        return QByteArray();
    }
    return byteArray;
}

} // namespace masiauto
