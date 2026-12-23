#include "MasiToolBridge.h"

#include "masiauto/platform/win_desktop_backend.hpp"
#include "masiauto/platform/win_uia_backend.hpp"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonValue>
#include <QtGlobal>
#include <memory>

namespace masichat {

namespace {

QJsonObject prop(const QString &type, const QString &description)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), type);
    o.insert(QStringLiteral("description"), description);
    return o;
}

QJsonObject makeResultJson(bool ok, const QString &tool, const QString &detail, const QJsonObject &data = {})
{
    QJsonObject out;
    out.insert(QStringLiteral("ok"), ok);
    out.insert(QStringLiteral("tool"), tool);
    out.insert(QStringLiteral("detail"), detail);
    if (!data.isEmpty())
        out.insert(QStringLiteral("data"), data);
    if (!ok)
        out.insert(QStringLiteral("error"), detail);
    return out;
}

QByteArray encodeImageJpeg(const QImage &img, int maxWidth, int quality)
{
    if (img.isNull())
        return {};

    QImage scaled = img;
    if (maxWidth > 0 && scaled.width() > maxWidth) {
        scaled = scaled.scaledToWidth(maxWidth, Qt::SmoothTransformation);
    }

    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    scaled.save(&buffer, "JPEG", qBound(25, quality, 95));
    return bytes;
}

masiauto::KeyCode parseKeyName(const QString &rawName, bool *ok)
{
    const QString k = rawName.trimmed().toLower();
    *ok = true;
    if (k == QStringLiteral("enter") || k == QStringLiteral("return"))
        return masiauto::KeyCode::Enter;
    if (k == QStringLiteral("tab"))
        return masiauto::KeyCode::Tab;
    if (k == QStringLiteral("escape") || k == QStringLiteral("esc"))
        return masiauto::KeyCode::Escape;
    if (k == QStringLiteral("backspace") || k == QStringLiteral("bs"))
        return masiauto::KeyCode::Backspace;
    if (k == QStringLiteral("delete") || k == QStringLiteral("del"))
        return masiauto::KeyCode::Delete;
    if (k == QStringLiteral("space"))
        return masiauto::KeyCode::Space;
    if (k == QStringLiteral("up"))
        return masiauto::KeyCode::Up;
    if (k == QStringLiteral("down"))
        return masiauto::KeyCode::Down;
    if (k == QStringLiteral("left"))
        return masiauto::KeyCode::Left;
    if (k == QStringLiteral("right"))
        return masiauto::KeyCode::Right;
    if (k == QStringLiteral("home"))
        return masiauto::KeyCode::Home;
    if (k == QStringLiteral("end"))
        return masiauto::KeyCode::End;
    if (k == QStringLiteral("pageup") || k == QStringLiteral("pgup"))
        return masiauto::KeyCode::PageUp;
    if (k == QStringLiteral("pagedown") || k == QStringLiteral("pgdn"))
        return masiauto::KeyCode::PageDown;
    *ok = false;
    return masiauto::KeyCode::Enter;
}

} // namespace

MasiToolBridge::MasiToolBridge()
    : m_input(std::make_unique<masiauto::WinDesktopBackend>())
{
}

MasiToolBridge::~MasiToolBridge()
{
    if (m_browser.isRunning())
        m_browser.close();
}

QJsonObject MasiToolBridge::makeBridgeSchema(const QString &name,
                                             const QString &description,
                                             const QJsonObject &properties,
                                             const QStringList &required)
{
    QJsonObject params;
    params.insert(QStringLiteral("type"), QStringLiteral("OBJECT"));
    params.insert(QStringLiteral("properties"), properties);
    if (!required.isEmpty()) {
        QJsonArray reqArr;
        for (const QString &r : required)
            reqArr.append(r);
        params.insert(QStringLiteral("required"), reqArr);
    }

    QJsonObject schema;
    schema.insert(QStringLiteral("name"), name);
    schema.insert(QStringLiteral("description"), description);
    schema.insert(QStringLiteral("parameters"), params);
    return schema;
}

QJsonObject MasiToolBridge::normalizeSchemaTypes(const QJsonObject &schema)
{
    QJsonObject out;
    for (auto it = schema.begin(); it != schema.end(); ++it) {
        const QString key = it.key();
        const QJsonValue val = it.value();
        if (key == QStringLiteral("type") && val.isString()) {
            out.insert(key, val.toString().toUpper());
        } else if (val.isObject()) {
            out.insert(key, normalizeSchemaTypes(val.toObject()));
        } else if (val.isArray()) {
            QJsonArray arr;
            for (const QJsonValue &elem : val.toArray()) {
                arr.append(elem.isObject() ? QJsonValue(normalizeSchemaTypes(elem.toObject())) : elem);
            }
            out.insert(key, arr);
        } else {
            out.insert(key, val);
        }
    }
    return out;
}

QJsonObject MasiToolBridge::injectStatusTextProperty(const QJsonObject &schema)
{
    QJsonObject out = schema;
    QJsonObject params = out.value(QStringLiteral("parameters")).toObject();
    if (params.isEmpty()) {
        params.insert(QStringLiteral("type"), QStringLiteral("OBJECT"));
    }
    QJsonObject props = params.value(QStringLiteral("properties")).toObject();
    props.insert(QStringLiteral("status_text"),
                 prop(QStringLiteral("STRING"),
                      QStringLiteral("Short user-facing progress note (max 10 words, same language as user).")));
    params.insert(QStringLiteral("properties"), props);
    out.insert(QStringLiteral("parameters"), params);
    return out;
}

QJsonArray MasiToolBridge::geminiFunctionDeclarations() const
{
    QJsonArray decls;

    // 1. Include all existing MasiAuto AgentToolRouter tools (fs_*, xlsx_*, com_*, os_*)
    const QJsonArray baseSchemas = masiauto::AgentToolRouter::toolSchemas();
    for (const QJsonValue &val : baseSchemas) {
        if (!val.isObject())
            continue;
        decls.append(injectStatusTextProperty(normalizeSchemaTypes(val.toObject())));
    }

    // 2. Async wait / timeout tool
    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("wait_ms"),
        QStringLiteral("Wait/pause for a given duration in milliseconds so a webpage, app, or animation can finish loading."),
        {
            { QStringLiteral("durationMs"), prop(QStringLiteral("INTEGER"), QStringLiteral("Duration to wait in milliseconds (100 to 30000). Example: 5000 or 10000.")) },
            { QStringLiteral("reason"), prop(QStringLiteral("STRING"), QStringLiteral("Brief reason for waiting.")) }
        },
        { QStringLiteral("durationMs") })));

    // 3. Desktop screen capture (sends JPEG image back to model + saves file)
    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("desktop_capture_screen"),
        QStringLiteral("Capture a screenshot of the desktop screen, save it to disk, and return the image visually so you can inspect coordinates and UI."),
        {
            { QStringLiteral("screenIndex"), prop(QStringLiteral("INTEGER"), QStringLiteral("-1 for primary screen, or monitor index.")) },
            { QStringLiteral("maxWidth"), prop(QStringLiteral("INTEGER"), QStringLiteral("Resize image width for faster inspection (default 1280).")) },
            { QStringLiteral("quality"), prop(QStringLiteral("INTEGER"), QStringLiteral("JPEG quality 25-95 (default 75).")) }
        })));

    // 4. Desktop mouse & keyboard tools
    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("desktop_click"),
        QStringLiteral("Click at screen pixel coordinates (x, y)."),
        {
            { QStringLiteral("x"), prop(QStringLiteral("INTEGER"), QStringLiteral("Horizontal pixel coordinate")) },
            { QStringLiteral("y"), prop(QStringLiteral("INTEGER"), QStringLiteral("Vertical pixel coordinate")) },
            { QStringLiteral("button"), prop(QStringLiteral("STRING"), QStringLiteral("left, right, or middle (default left)")) },
            { QStringLiteral("doubleClick"), prop(QStringLiteral("BOOLEAN"), QStringLiteral("True for double click")) }
        },
        { QStringLiteral("x"), QStringLiteral("y") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("desktop_move"),
        QStringLiteral("Move mouse cursor to screen pixel coordinates (x, y)."),
        {
            { QStringLiteral("x"), prop(QStringLiteral("INTEGER"), QStringLiteral("Horizontal pixel coordinate")) },
            { QStringLiteral("y"), prop(QStringLiteral("INTEGER"), QStringLiteral("Vertical pixel coordinate")) }
        },
        { QStringLiteral("x"), QStringLiteral("y") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("desktop_type"),
        QStringLiteral("Type text into the currently focused field (set usePaste=true for Unicode/Persian or multi-line text)."),
        {
            { QStringLiteral("text"), prop(QStringLiteral("STRING"), QStringLiteral("Text to enter")) },
            { QStringLiteral("usePaste"), prop(QStringLiteral("BOOLEAN"), QStringLiteral("Use clipboard paste (Ctrl+V) for fast Unicode input")) }
        },
        { QStringLiteral("text") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("desktop_key"),
        QStringLiteral("Press a special keyboard key (enter, tab, escape, backspace, delete, space, up, down, left, right, home, end, pageup, pagedown)."),
        {
            { QStringLiteral("key"), prop(QStringLiteral("STRING"), QStringLiteral("Key name")) }
        },
        { QStringLiteral("key") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("desktop_scroll"),
        QStringLiteral("Scroll vertically at the current cursor position (negative scrolls down, positive scrolls up)."),
        {
            { QStringLiteral("deltaY"), prop(QStringLiteral("INTEGER"), QStringLiteral("Scroll amount, e.g. -360 or 360")) }
        },
        { QStringLiteral("deltaY") })));

    // 5. UIA element discovery (Windows)
    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("uia_inspect_window"),
        QStringLiteral("Inspect interactive UI elements (buttons, inputs, links) of a desktop window via Windows UI Automation."),
        {
            { QStringLiteral("windowTitleContains"), prop(QStringLiteral("STRING"), QStringLiteral("Substring of the target window title")) },
            { QStringLiteral("hwnd"), prop(QStringLiteral("INTEGER"), QStringLiteral("Optional native window handle")) },
            { QStringLiteral("interactiveOnly"), prop(QStringLiteral("BOOLEAN"), QStringLiteral("Only return interactive controls (default true)")) },
            { QStringLiteral("maxElements"), prop(QStringLiteral("INTEGER"), QStringLiteral("Max elements to return (default 150)")) }
        })));

    // 6. Browser Automation (CDP)
    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_launch"),
        QStringLiteral("Launch Chromium/Edge controlled by CDP."),
        {
            { QStringLiteral("headless"), prop(QStringLiteral("BOOLEAN"), QStringLiteral("True for background headless mode, false for visible window (default false)")) },
            { QStringLiteral("width"), prop(QStringLiteral("INTEGER"), QStringLiteral("Viewport width (default 1280)")) },
            { QStringLiteral("height"), prop(QStringLiteral("INTEGER"), QStringLiteral("Viewport height (default 800)")) },
            { QStringLiteral("profileDirectory"), prop(QStringLiteral("STRING"), QStringLiteral("Browser profile directory (default Default)")) }
        })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_navigate"),
        QStringLiteral("Navigate the active CDP browser tab to a URL and wait for initial load."),
        {
            { QStringLiteral("url"), prop(QStringLiteral("STRING"), QStringLiteral("Full URL including https://")) },
            { QStringLiteral("waitMs"), prop(QStringLiteral("INTEGER"), QStringLiteral("Optional wait after navigation in ms (default 2500)")) }
        },
        { QStringLiteral("url") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_click_selector"),
        QStringLiteral("Click an element inside the browser using a CSS selector."),
        {
            { QStringLiteral("cssSelector"), prop(QStringLiteral("STRING"), QStringLiteral("CSS selector for input/button/link")) }
        },
        { QStringLiteral("cssSelector") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_click_at"),
        QStringLiteral("Click at viewport coordinates (x, y) inside the CDP browser."),
        {
            { QStringLiteral("x"), prop(QStringLiteral("INTEGER"), QStringLiteral("Viewport X coordinate")) },
            { QStringLiteral("y"), prop(QStringLiteral("INTEGER"), QStringLiteral("Viewport Y coordinate")) }
        },
        { QStringLiteral("x"), QStringLiteral("y") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_type"),
        QStringLiteral("Type text into a browser input field (optionally focusing via CSS selector) and optionally press Enter."),
        {
            { QStringLiteral("text"), prop(QStringLiteral("STRING"), QStringLiteral("Text to type")) },
            { QStringLiteral("cssSelector"), prop(QStringLiteral("STRING"), QStringLiteral("Optional CSS selector to focus first")) },
            { QStringLiteral("pressEnter"), prop(QStringLiteral("BOOLEAN"), QStringLiteral("True to press Enter after typing")) }
        },
        { QStringLiteral("text") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_scroll"),
        QStringLiteral("Scroll inside the CDP browser viewport."),
        {
            { QStringLiteral("x"), prop(QStringLiteral("INTEGER"), QStringLiteral("Viewport X coordinate (default 640)")) },
            { QStringLiteral("y"), prop(QStringLiteral("INTEGER"), QStringLiteral("Viewport Y coordinate (default 400)")) },
            { QStringLiteral("deltaY"), prop(QStringLiteral("INTEGER"), QStringLiteral("Vertical scroll delta (negative down, positive up)")) }
        },
        { QStringLiteral("deltaY") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_press_enter"),
        QStringLiteral("Press Enter inside the active CDP browser tab."),
        {})));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_screenshot"),
        QStringLiteral("Capture a screenshot of the CDP browser page, save it to disk, and return the image visually for inspection."),
        {})));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_eval_js"),
        QStringLiteral("Evaluate a JavaScript expression inside the active CDP browser page and return its JSON result."),
        {
            { QStringLiteral("expression"), prop(QStringLiteral("STRING"), QStringLiteral("JavaScript expression to evaluate")) }
        },
        { QStringLiteral("expression") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("browser_close"),
        QStringLiteral("Close the active CDP browser session."),
        {})));

    // 7. Media & User Image Sharing tools (organized under media/captures and media/outgoing)
    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("media_list_images"),
        QStringLiteral("List saved images inside the app media folder (captures and outgoing subdirectories)."),
        {
            { QStringLiteral("folder"), prop(QStringLiteral("STRING"), QStringLiteral("Optional filter: all, captures, or outgoing (default all).")) }
        })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("media_attach_image"),
        QStringLiteral("Attach an existing image file so it is displayed to the user alongside your final reply text."),
        {
            { QStringLiteral("path"), prop(QStringLiteral("STRING"), QStringLiteral("Absolute path to the image file (e.g. savedPath from a screenshot tool).")) }
        },
        { QStringLiteral("path") })));

    decls.append(injectStatusTextProperty(makeBridgeSchema(
        QStringLiteral("media_delete_image"),
        QStringLiteral("Delete a temporary image file inside the app media directory (captures or outgoing)."),
        {
            { QStringLiteral("path"), prop(QStringLiteral("STRING"), QStringLiteral("Path to the image inside media/captures or media/outgoing.")) }
        },
        { QStringLiteral("path") })));

    return decls;
}

bool MasiToolBridge::isWaitTool(const QString &toolName)
{
    return toolName == QStringLiteral("wait_ms");
}

int MasiToolBridge::extractWaitDurationMs(const QJsonObject &args, const AgentConfig &config)
{
    const int requested = args.value(QStringLiteral("durationMs")).toInt(config.defaultWaitMs);
    return qBound(100, requested, config.maxWaitMs);
}

QString MasiToolBridge::resolveStatusText(const QString &toolName,
                                          const QJsonObject &args,
                                          int maxLength)
{
    QString note = args.value(QStringLiteral("status_text")).toString().trimmed();
    if (!note.isEmpty()) {
        if (note.size() > maxLength)
            note = note.left(maxLength - 1) + QStringLiteral("…");
        return note;
    }

    if (toolName == QStringLiteral("wait_ms"))
        return QStringLiteral("در حال صبر برای بارگذاری...");
    if (toolName == QStringLiteral("desktop_capture_screen") || toolName == QStringLiteral("browser_screenshot"))
        return QStringLiteral("در حال گرفتن اسکرین‌شات...");
    if (toolName.startsWith(QStringLiteral("browser_launch")))
        return QStringLiteral("در حال باز کردن مرورگر...");
    if (toolName == QStringLiteral("browser_navigate"))
        return QStringLiteral("در حال باز کردن صفحه وب...");
    if (toolName.startsWith(QStringLiteral("browser_click")) || toolName == QStringLiteral("desktop_click"))
        return QStringLiteral("در حال کلیک روی صفحه...");
    if (toolName == QStringLiteral("browser_type") || toolName == QStringLiteral("desktop_type"))
        return QStringLiteral("در حال تایپ متن...");
    if (toolName.startsWith(QStringLiteral("fs_")))
        return QStringLiteral("در حال بررسی فایل‌ها...");
    if (toolName.startsWith(QStringLiteral("xlsx_")))
        return QStringLiteral("در حال کار با فایل اکسل...");
    if (toolName.startsWith(QStringLiteral("com_")))
        return QStringLiteral("در حال ارتباط با برنامه...");
    if (toolName == QStringLiteral("uia_inspect_window"))
        return QStringLiteral("در حال بررسی اجزای پنجره...");
    if (toolName == QStringLiteral("media_list_images"))
        return QStringLiteral("در حال بررسی تصاویر ذخیره‌شده...");
    if (toolName == QStringLiteral("media_attach_image"))
        return QStringLiteral("در حال آماده‌سازی تصویر برای ارسال...");
    if (toolName == QStringLiteral("media_delete_image"))
        return QStringLiteral("در حال حذف تصویر موقت...");
    if (toolName == QStringLiteral("desktop_paste"))
        return QStringLiteral("در حال جای‌گذاری متن...");

    return QStringLiteral("در حال انجام مرحله...");
}

bool MasiToolBridge::isPathInsideDir(const QString &candidatePath, const QString &baseDir)
{
    const QString absBase = QDir::cleanPath(QDir(baseDir).absolutePath()) + QLatin1Char('/');
    const QString absCandidate = QDir::cleanPath(QFileInfo(candidatePath).absoluteFilePath());
    return absCandidate.startsWith(absBase, Qt::CaseInsensitive);
}

bool MasiToolBridge::hasNonAsciiOrMultiline(const QString &text)
{
    for (const QChar &ch : text) {
        if (ch.unicode() > 127 || ch == QLatin1Char('\n') || ch == QLatin1Char('\r'))
            return true;
    }
    return false;
}

QPoint MasiToolBridge::resolveTargetPoint(const QJsonObject &args,
                                          const QRect &targetRect,
                                          QJsonObject *outCoordMeta)
{
    const double rawX = args.value(QStringLiteral("x")).toDouble(0.0);
    const double rawY = args.value(QStringLiteral("y")).toDouble(0.0);

    // Default to standard vision normalized [0..1000] coordinate space
    QString coordSpace = args.value(QStringLiteral("coord_space")).toString().trimmed().toLower();
    if (coordSpace.isEmpty() && args.contains(QStringLiteral("normalized"))) {
        coordSpace = args.value(QStringLiteral("normalized")).toBool(true)
                         ? QStringLiteral("normalized_1000")
                         : QStringLiteral("pixels");
    }
    if (coordSpace.isEmpty()) {
        coordSpace = QStringLiteral("normalized_1000");
    }

    int realX = qRound(rawX);
    int realY = qRound(rawY);
    const bool useNormalized = (coordSpace == QStringLiteral("normalized_1000") ||
                                coordSpace == QStringLiteral("normalized") ||
                                coordSpace == QStringLiteral("norm_1000"));

    if (useNormalized && targetRect.width() > 0 && targetRect.height() > 0) {
        const double nx = qBound(0.0, rawX, 1000.0);
        const double ny = qBound(0.0, rawY, 1000.0);
        realX = targetRect.x() + qRound((nx / 1000.0) * qMax(1, targetRect.width() - 1));
        realY = targetRect.y() + qRound((ny / 1000.0) * qMax(1, targetRect.height() - 1));
    } else if (targetRect.width() > 0 && targetRect.height() > 0) {
        // Clamp direct pixel coordinates into valid target bounds
        realX = qBound(targetRect.x(), realX, targetRect.x() + targetRect.width() - 1);
        realY = qBound(targetRect.y(), realY, targetRect.y() + targetRect.height() - 1);
    }

    if (outCoordMeta) {
        outCoordMeta->insert(QStringLiteral("coordSpace"), useNormalized ? QStringLiteral("normalized_1000") : QStringLiteral("pixels"));
        outCoordMeta->insert(QStringLiteral("inputX"), rawX);
        outCoordMeta->insert(QStringLiteral("inputY"), rawY);
        outCoordMeta->insert(QStringLiteral("pixelX"), realX);
        outCoordMeta->insert(QStringLiteral("pixelY"), realY);
        outCoordMeta->insert(QStringLiteral("targetWidth"), targetRect.width());
        outCoordMeta->insert(QStringLiteral("targetHeight"), targetRect.height());
    }
    return QPoint(realX, realY);
}

QString MasiToolBridge::saveCapturedImage(const QByteArray &bytes,
                                          const QString &prefix,
                                          const QString &ext) const
{
    if (bytes.isEmpty())
        return {};

    const QString capturesDir = AgentConfig::defaultCapturesDir();
    QDir().mkpath(capturesDir);
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString path = QDir(capturesDir).filePath(QStringLiteral("%1_%2.%3").arg(prefix, stamp, ext));

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    file.write(bytes);
    file.close();
    return path;
}

ToolExecutionResult MasiToolBridge::executeMediaListImages(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString folderFilter = args.value(QStringLiteral("folder")).toString(QStringLiteral("all")).trimmed().toLower();
    const QString capturesDir = AgentConfig::defaultCapturesDir();
    const QString outgoingDir = AgentConfig::defaultOutgoingMediaDir();
    QDir().mkpath(capturesDir);
    QDir().mkpath(outgoingDir);

    QStringList dirsToScan;
    if (folderFilter == QStringLiteral("captures"))
        dirsToScan << capturesDir;
    else if (folderFilter == QStringLiteral("outgoing"))
        dirsToScan << outgoingDir;
    else
        dirsToScan << capturesDir << outgoingDir;

    const QStringList filters = {
        QStringLiteral("*.png"), QStringLiteral("*.jpg"),
        QStringLiteral("*.jpeg"), QStringLiteral("*.webp"),
        QStringLiteral("*.bmp")
    };

    QJsonArray images;
    for (const QString &dirPath : dirsToScan) {
        const QString folderName = QDir(dirPath).dirName();
        const QFileInfoList entries = QDir(dirPath).entryInfoList(filters, QDir::Files, QDir::Time);
        for (const QFileInfo &fi : entries) {
            QJsonObject item;
            item.insert(QStringLiteral("name"), fi.fileName());
            item.insert(QStringLiteral("folder"), folderName);
            item.insert(QStringLiteral("path"), fi.absoluteFilePath());
            item.insert(QStringLiteral("sizeBytes"), static_cast<double>(fi.size()));
            item.insert(QStringLiteral("modifiedUtc"), fi.lastModified().toUTC().toString(Qt::ISODate));
            images.append(item);
        }
    }

    QJsonObject data;
    data.insert(QStringLiteral("mediaRoot"), AgentConfig::defaultMediaDir());
    data.insert(QStringLiteral("count"), images.size());
    data.insert(QStringLiteral("images"), images);

    res.ok = true;
    res.responseJson = makeResultJson(true, QStringLiteral("media_list_images"),
                                      QStringLiteral("Found %1 saved image(s).").arg(images.size()),
                                      data);
    return res;
}

ToolExecutionResult MasiToolBridge::executeMediaAttachImage(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString rawPath = args.value(QStringLiteral("path")).toString().trimmed();
    QFileInfo srcInfo(rawPath);
    if (rawPath.isEmpty() || !srcInfo.exists() || !srcInfo.isFile()) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("media_attach_image"),
                                          QStringLiteral("Image file not found: %1").arg(rawPath));
        return res;
    }

    QImage checkImg(srcInfo.absoluteFilePath());
    if (checkImg.isNull()) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("media_attach_image"),
                                          QStringLiteral("File is not a valid image: %1").arg(rawPath));
        return res;
    }

    QString finalPath = srcInfo.absoluteFilePath();
    const QString mediaRoot = AgentConfig::defaultMediaDir();
    const QString outgoingDir = AgentConfig::defaultOutgoingMediaDir();
    QDir().mkpath(outgoingDir);

    // Organize external images into media/outgoing so replies remain self-contained
    if (!isPathInsideDir(finalPath, mediaRoot)) {
        const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
        const QString ext = srcInfo.suffix().isEmpty() ? QStringLiteral("png") : srcInfo.suffix().toLower();
        const QString destPath = QDir(outgoingDir).filePath(QStringLiteral("reply_%1.%2").arg(stamp, ext));
        if (QFile::copy(srcInfo.absoluteFilePath(), destPath))
            finalPath = destPath;
    }

    QJsonObject data;
    data.insert(QStringLiteral("attachedPath"), finalPath);
    data.insert(QStringLiteral("width"), checkImg.width());
    data.insert(QStringLiteral("height"), checkImg.height());

    res.ok = true;
    res.attachImageToReply = true;
    res.attachedImagePath = finalPath;
    res.responseJson = makeResultJson(true, QStringLiteral("media_attach_image"),
                                      QStringLiteral("Attached image for final reply: %1").arg(QFileInfo(finalPath).fileName()),
                                      data);
    return res;
}

ToolExecutionResult MasiToolBridge::executeMediaDeleteImage(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString rawPath = args.value(QStringLiteral("path")).toString().trimmed();
    const QString mediaRoot = AgentConfig::defaultMediaDir();
    if (rawPath.isEmpty() || !isPathInsideDir(rawPath, mediaRoot)) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("media_delete_image"),
                                          QStringLiteral("Refused: path must be inside the app media folder (%1).").arg(mediaRoot));
        return res;
    }

    if (!QFile::exists(rawPath)) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("media_delete_image"),
                                          QStringLiteral("Image does not exist: %1").arg(rawPath));
        return res;
    }

    const bool removed = QFile::remove(rawPath);
    res.ok = removed;
    res.responseJson = makeResultJson(removed, QStringLiteral("media_delete_image"),
                                      removed ? QStringLiteral("Deleted image: %1").arg(QFileInfo(rawPath).fileName())
                                              : QStringLiteral("Failed to delete image: %1").arg(rawPath));
    return res;
}

ToolExecutionResult MasiToolBridge::executeTool(const QString &toolName,
                                                const QJsonObject &rawArgs,
                                                const AgentConfig &config)
{
    QJsonObject args = rawArgs;
    const QString statusText = resolveStatusText(toolName, rawArgs, config.maxStatusLength);
    args.remove(QStringLiteral("status_text"));

    ToolExecutionResult result;
    result.toolName = toolName;
    result.statusText = statusText;

    if (toolName == QStringLiteral("media_list_images")) {
        result = executeMediaListImages(args);
    } else if (toolName == QStringLiteral("media_attach_image")) {
        result = executeMediaAttachImage(args);
    } else if (toolName == QStringLiteral("media_delete_image")) {
        result = executeMediaDeleteImage(args);
    } else if (toolName == QStringLiteral("desktop_capture_screen")) {
        result = executeDesktopCapture(args);
    } else if (toolName == QStringLiteral("desktop_click")) {
        result = executeDesktopClick(args);
    } else if (toolName == QStringLiteral("desktop_move")) {
        result = executeDesktopMove(args);
    } else if (toolName == QStringLiteral("desktop_type")) {
        result = executeDesktopType(args);
    } else if (toolName == QStringLiteral("desktop_paste")) {
        result = executeDesktopPaste(args);
    } else if (toolName == QStringLiteral("desktop_key")) {
        result = executeDesktopKey(args);
    } else if (toolName == QStringLiteral("desktop_scroll")) {
        result = executeDesktopScroll(args);
    } else if (toolName == QStringLiteral("uia_inspect_window")) {
        result = executeUiaInspectWindow(args);
    } else if (toolName == QStringLiteral("browser_launch")) {
        result = executeBrowserLaunch(args);
    } else if (toolName == QStringLiteral("browser_navigate")) {
        result = executeBrowserNavigate(args, config);
    } else if (toolName == QStringLiteral("browser_click_selector")) {
        result = executeBrowserClickSelector(args);
    } else if (toolName == QStringLiteral("browser_click_at")) {
        result = executeBrowserClickAt(args);
    } else if (toolName == QStringLiteral("browser_type")) {
        result = executeBrowserType(args);
    } else if (toolName == QStringLiteral("browser_scroll")) {
        result = executeBrowserScroll(args);
    } else if (toolName == QStringLiteral("browser_press_enter")) {
        result = executeBrowserPressEnter();
    } else if (toolName == QStringLiteral("browser_screenshot")) {
        result = executeBrowserScreenshot(args);
    } else if (toolName == QStringLiteral("browser_eval_js")) {
        result = executeBrowserEvalJs(args);
    } else if (toolName == QStringLiteral("browser_close")) {
        result = executeBrowserClose();
    } else {
        // Delegate to MasiAuto's built-in AgentToolRouter (fs_*, xlsx_*, com_*, os_*)
        result.responseJson = m_router.executeTool(toolName, args);
        result.ok = result.responseJson.value(QStringLiteral("ok")).toBool(false);
    }

    result.toolName = toolName;
    result.statusText = statusText;
    return result;
}

ToolExecutionResult MasiToolBridge::executeDesktopCapture(const QJsonObject &args)
{
    ToolExecutionResult res;
    const int screenIndex = args.value(QStringLiteral("screenIndex")).toInt(-1);
    const int maxWidth = qBound(320, args.value(QStringLiteral("maxWidth")).toInt(1280), 2560);
    const int quality = qBound(25, args.value(QStringLiteral("quality")).toInt(75), 95);

    const QImage img = m_capturer.captureScreen(screenIndex);
    if (img.isNull()) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("desktop_capture_screen"),
                                          QStringLiteral("Failed to capture desktop screen."));
        return res;
    }

    // Track actual desktop coordinate space (including multi-monitor origin)
    QRect screenGeom = masiauto::ScreenCapturer::screenGeometry(screenIndex);
    if (!screenGeom.isValid() || screenGeom.width() <= 0 || screenGeom.height() <= 0)
        screenGeom = QRect(0, 0, img.width(), img.height());
    m_lastDesktopRect = screenGeom;

    const QByteArray jpeg = encodeImageJpeg(img, maxWidth, quality);
    const QString savedPath = saveCapturedImage(jpeg, QStringLiteral("desktop"), QStringLiteral("jpg"));

    QJsonObject data;
    data.insert(QStringLiteral("originalWidth"), img.width());
    data.insert(QStringLiteral("originalHeight"), img.height());
    data.insert(QStringLiteral("screenOriginX"), screenGeom.x());
    data.insert(QStringLiteral("screenOriginY"), screenGeom.y());
    data.insert(QStringLiteral("coordSpaceHint"), QStringLiteral("normalized_1000"));
    data.insert(QStringLiteral("savedPath"), savedPath);
    data.insert(QStringLiteral("imageAttached"), !jpeg.isEmpty());

    res.ok = !jpeg.isEmpty();
    res.hasInlineImage = !jpeg.isEmpty();
    res.imageBytes = jpeg;
    res.imageMimeType = QStringLiteral("image/jpeg");
    res.savedImagePath = savedPath;
    res.responseJson = makeResultJson(res.ok, QStringLiteral("desktop_capture_screen"),
                                      QStringLiteral("Captured desktop screenshot (%1x%2)").arg(img.width()).arg(img.height()),
                                      data);
    return res;
}

ToolExecutionResult MasiToolBridge::executeDesktopClick(const QJsonObject &args)
{
    ToolExecutionResult res;
    QRect targetRect = m_lastDesktopRect;
    if (!targetRect.isValid() || targetRect.width() <= 0 || targetRect.height() <= 0)
        targetRect = masiauto::ScreenCapturer::screenGeometry(-1);

    QJsonObject coordMeta;
    const QPoint pt = resolveTargetPoint(args, targetRect, &coordMeta);
    const QString btnStr = args.value(QStringLiteral("button")).toString(QStringLiteral("left")).toLower();
    const bool doubleClick = args.value(QStringLiteral("doubleClick")).toBool(false);

    masiauto::MouseButton btn = masiauto::MouseButton::Left;
    if (btnStr == QStringLiteral("right"))
        btn = masiauto::MouseButton::Right;
    else if (btnStr == QStringLiteral("middle"))
        btn = masiauto::MouseButton::Middle;

    res.ok = m_input.clickAt(pt.x(), pt.y(), btn, doubleClick);
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("desktop_click"),
        res.ok ? QStringLiteral("Clicked at (%1, %2) px").arg(pt.x()).arg(pt.y())
               : QStringLiteral("Desktop click failed at (%1, %2) px").arg(pt.x()).arg(pt.y()),
        coordMeta);
    return res;
}

ToolExecutionResult MasiToolBridge::executeDesktopMove(const QJsonObject &args)
{
    ToolExecutionResult res;
    QRect targetRect = m_lastDesktopRect;
    if (!targetRect.isValid() || targetRect.width() <= 0 || targetRect.height() <= 0)
        targetRect = masiauto::ScreenCapturer::screenGeometry(-1);

    QJsonObject coordMeta;
    const QPoint pt = resolveTargetPoint(args, targetRect, &coordMeta);
    res.ok = m_input.moveTo(pt.x(), pt.y());
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("desktop_move"),
        res.ok ? QStringLiteral("Moved cursor to (%1, %2) px").arg(pt.x()).arg(pt.y())
               : QStringLiteral("Failed to move cursor."),
        coordMeta);
    return res;
}

ToolExecutionResult MasiToolBridge::executeDesktopType(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString text = args.value(QStringLiteral("text")).toString();
    const QString mode = args.value(QStringLiteral("mode")).toString().trimmed().toLower();
    bool usePaste = args.value(QStringLiteral("usePaste")).toBool(false);
    if (mode == QStringLiteral("paste"))
        usePaste = true;
    else if (!args.contains(QStringLiteral("usePaste")) && mode != QStringLiteral("type"))
        usePaste = hasNonAsciiOrMultiline(text); // Auto-paste for Persian/Unicode/multiline

    res.ok = usePaste ? m_input.pasteText(text) : m_input.typeText(text);
    const bool pressEnter = args.value(QStringLiteral("pressEnter")).toBool(false);
    if (res.ok && pressEnter)
        res.ok = m_input.tapKey(masiauto::KeyCode::Enter);

    QJsonObject data;
    data.insert(QStringLiteral("mode"), usePaste ? QStringLiteral("paste") : QStringLiteral("type"));
    data.insert(QStringLiteral("length"), text.size());
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("desktop_type"),
        res.ok ? QStringLiteral("Entered %1 characters (%2)").arg(text.size()).arg(usePaste ? "paste" : "type")
               : QStringLiteral("Failed to enter text."),
        data);
    return res;
}

ToolExecutionResult MasiToolBridge::executeDesktopPaste(const QJsonObject &args)
{
    QJsonObject pasteArgs = args;
    pasteArgs.insert(QStringLiteral("usePaste"), true);
    pasteArgs.insert(QStringLiteral("mode"), QStringLiteral("paste"));
    ToolExecutionResult res = executeDesktopType(pasteArgs);
    res.toolName = QStringLiteral("desktop_paste");
    res.responseJson.insert(QStringLiteral("tool"), QStringLiteral("desktop_paste"));
    return res;
}

ToolExecutionResult MasiToolBridge::executeDesktopKey(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString keyName = args.value(QStringLiteral("key")).toString();
    bool validKey = false;
    const masiauto::KeyCode key = parseKeyName(keyName, &validKey);
    if (!validKey) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("desktop_key"),
                                          QStringLiteral("Unknown key name: %1").arg(keyName));
        return res;
    }
    res.ok = m_input.tapKey(key);
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("desktop_key"),
        res.ok ? QStringLiteral("Pressed key %1").arg(keyName)
               : QStringLiteral("Failed to press key %1").arg(keyName));
    return res;
}

ToolExecutionResult MasiToolBridge::executeDesktopScroll(const QJsonObject &args)
{
    ToolExecutionResult res;
    const int deltaY = args.value(QStringLiteral("deltaY")).toInt(0);
    res.ok = m_input.scroll(deltaY, 0);
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("desktop_scroll"),
        res.ok ? QStringLiteral("Scrolled deltaY=%1").arg(deltaY)
               : QStringLiteral("Failed to scroll."));
    return res;
}

ToolExecutionResult MasiToolBridge::executeUiaInspectWindow(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString title = args.value(QStringLiteral("windowTitleContains")).toString();
    const qint64 hwnd = static_cast<qint64>(args.value(QStringLiteral("hwnd")).toDouble(0));
    const bool interactiveOnly = args.value(QStringLiteral("interactiveOnly")).toBool(true);
    const int maxElements = qBound(1, args.value(QStringLiteral("maxElements")).toInt(150), 500);

    const QJsonArray elements = masiauto::WinUiaBackend::inspectWindowElementsJson(
        title, hwnd, interactiveOnly, maxElements);
    QJsonObject data;
    data.insert(QStringLiteral("count"), elements.size());
    data.insert(QStringLiteral("elements"), elements);

    res.ok = true;
    res.responseJson = makeResultJson(true, QStringLiteral("uia_inspect_window"),
                                      QStringLiteral("Inspected %1 elements.").arg(elements.size()),
                                      data);
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserLaunch(const QJsonObject &args)
{
    ToolExecutionResult res;
    const bool headless = args.value(QStringLiteral("headless")).toBool(false);
    const int width = qBound(640, args.value(QStringLiteral("width")).toInt(1280), 2560);
    const int height = qBound(480, args.value(QStringLiteral("height")).toInt(800), 1600);
    const QString profileDir = args.value(QStringLiteral("profileDirectory")).toString(QStringLiteral("Default"));

    res.ok = m_browser.launch(headless, 0,
                              masiauto::BrowserAutomator::defaultBotUserDataDir(),
                              profileDir, width, height);
    if (res.ok)
        m_lastBrowserViewport = QSize(width, height);
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("browser_launch"),
        res.ok ? QStringLiteral("Browser launched (%1, %2x%3)").arg(headless ? "headless" : "visible").arg(width).arg(height)
               : m_browser.lastError());
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserNavigate(const QJsonObject &args, const AgentConfig &config)
{
    ToolExecutionResult res;
    const QString url = args.value(QStringLiteral("url")).toString().trimmed();
    const int waitMs = qBound(200, args.value(QStringLiteral("waitMs")).toInt(config.defaultWaitMs), config.maxWaitMs);

    if (!m_browser.isRunning()) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("browser_navigate"),
                                          QStringLiteral("Browser is not running. Call browser_launch first."));
        return res;
    }

    res.ok = m_browser.navigate(url, waitMs);
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("browser_navigate"),
        res.ok ? QStringLiteral("Navigated to %1").arg(url) : m_browser.lastError());
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserClickSelector(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString selector = args.value(QStringLiteral("cssSelector")).toString();
    res.ok = m_browser.clickSelector(selector);
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("browser_click_selector"),
        res.ok ? QStringLiteral("Clicked selector %1").arg(selector) : m_browser.lastError());
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserClickAt(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QRect vpRect(0, 0, qMax(1, m_lastBrowserViewport.width()), qMax(1, m_lastBrowserViewport.height()));
    QJsonObject coordMeta;
    const QPoint pt = resolveTargetPoint(args, vpRect, &coordMeta);
    res.ok = m_browser.clickAt(pt.x(), pt.y());
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("browser_click_at"),
        res.ok ? QStringLiteral("Clicked browser viewport (%1, %2) px").arg(pt.x()).arg(pt.y()) : m_browser.lastError(),
        coordMeta);
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserType(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString text = args.value(QStringLiteral("text")).toString();
    const QString selector = args.value(QStringLiteral("cssSelector")).toString().trimmed();
    const bool pressEnter = args.value(QStringLiteral("pressEnter")).toBool(false);
    const QString mode = args.value(QStringLiteral("mode")).toString().trimmed().toLower();
    bool usePaste = args.value(QStringLiteral("usePaste")).toBool(false);
    if (mode == QStringLiteral("paste"))
        usePaste = true;
    else if (!args.contains(QStringLiteral("usePaste")) && mode != QStringLiteral("type"))
        usePaste = hasNonAsciiOrMultiline(text);

    if (!selector.isEmpty()) {
        res.ok = m_browser.setSelectorValue(selector, text, !usePaste);
    } else {
        res.ok = usePaste ? m_browser.typeText(text) : m_browser.typeTextHuman(text);
    }

    if (res.ok && pressEnter) {
        res.ok = m_browser.pressEnter();
    }

    QJsonObject data;
    data.insert(QStringLiteral("mode"), usePaste ? QStringLiteral("paste") : QStringLiteral("type"));
    data.insert(QStringLiteral("length"), text.size());
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("browser_type"),
        res.ok ? QStringLiteral("Entered %1 characters in browser (%2)").arg(text.size()).arg(usePaste ? "paste" : "type")
               : m_browser.lastError(),
        data);
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserScroll(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QRect vpRect(0, 0, qMax(1, m_lastBrowserViewport.width()), qMax(1, m_lastBrowserViewport.height()));
    QPoint pt(vpRect.width() / 2, vpRect.height() / 2);
    if (args.contains(QStringLiteral("x")) && args.contains(QStringLiteral("y"))) {
        pt = resolveTargetPoint(args, vpRect, nullptr);
    }
    const int deltaY = args.value(QStringLiteral("deltaY")).toInt(0);
    res.ok = m_browser.scrollAt(pt.x(), pt.y(), deltaY);
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("browser_scroll"),
        res.ok ? QStringLiteral("Scrolled browser deltaY=%1").arg(deltaY) : m_browser.lastError());
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserPressEnter()
{
    ToolExecutionResult res;
    res.ok = m_browser.pressEnter();
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("browser_press_enter"),
        res.ok ? QStringLiteral("Pressed Enter in browser") : m_browser.lastError());
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserScreenshot(const QJsonObject &args)
{
    Q_UNUSED(args)
    ToolExecutionResult res;
    if (!m_browser.isRunning()) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("browser_screenshot"),
                                          QStringLiteral("Browser is not running. Call browser_launch first."));
        return res;
    }

    const QString capturesDir = AgentConfig::defaultCapturesDir();
    QDir().mkpath(capturesDir);
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString pngPath = QDir(capturesDir).filePath(QStringLiteral("browser_%1.png").arg(stamp));

    if (!m_browser.captureScreenshot(pngPath)) {
        res.ok = false;
        res.responseJson = makeResultJson(false, QStringLiteral("browser_screenshot"), m_browser.lastError());
        return res;
    }

    QImage img(pngPath);
    if (!img.isNull() && img.width() > 0 && img.height() > 0)
        m_lastBrowserViewport = img.size();
    const QByteArray jpeg = encodeImageJpeg(img, 1280, 75);

    QJsonObject data;
    data.insert(QStringLiteral("savedPath"), pngPath);
    data.insert(QStringLiteral("width"), img.width());
    data.insert(QStringLiteral("height"), img.height());
    data.insert(QStringLiteral("coordSpaceHint"), QStringLiteral("normalized_1000"));
    data.insert(QStringLiteral("imageAttached"), !jpeg.isEmpty());

    res.ok = true;
    res.hasInlineImage = !jpeg.isEmpty();
    res.imageBytes = jpeg;
    res.imageMimeType = QStringLiteral("image/jpeg");
    res.savedImagePath = pngPath;
    res.responseJson = makeResultJson(true, QStringLiteral("browser_screenshot"),
                                      QStringLiteral("Captured browser screenshot (%1x%2)").arg(img.width()).arg(img.height()),
                                      data);
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserEvalJs(const QJsonObject &args)
{
    ToolExecutionResult res;
    const QString expr = args.value(QStringLiteral("expression")).toString();
    QJsonObject evalOut;
    res.ok = m_browser.evaluateJs(expr, &evalOut);
    res.responseJson = makeResultJson(
        res.ok,
        QStringLiteral("browser_eval_js"),
        res.ok ? QStringLiteral("Evaluated JavaScript") : m_browser.lastError(),
        evalOut);
    return res;
}

ToolExecutionResult MasiToolBridge::executeBrowserClose()
{
    ToolExecutionResult res;
    m_browser.close();
    res.ok = true;
    res.responseJson = makeResultJson(true, QStringLiteral("browser_close"),
                                      QStringLiteral("Browser closed."));
    return res;
}

} // namespace masichat
