#pragma once

#include <QByteArray>
#include <QImage>
#include <QRect>

namespace masiauto {

class ScreenCapturer {
public:
    ScreenCapturer();
    ~ScreenCapturer();

    static int screenCount();
    static QRect screenGeometry(int screenIndex = -1);
    static QRect virtualDesktopGeometry();

    QImage captureScreen(int screenIndex = -1) const;
    QImage captureRegion(const QRect& region, int screenIndex = -1) const;

    QByteArray captureAsCompressed(const char* format = "JPEG",
                                   int quality = 75,
                                   int screenIndex = -1) const;

    QByteArray captureRegionAsCompressed(const QRect& region,
                                         const char* format = "JPEG",
                                         int quality = 75,
                                         int screenIndex = -1) const;
};

} // namespace masiauto
