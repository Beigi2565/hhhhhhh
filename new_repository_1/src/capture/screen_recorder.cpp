#include "masiauto/capture/screen_recorder.hpp"

#include "masiauto/capture/screen_capturer.hpp"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cstring>
#include <vector>

namespace masiauto {

namespace {

void writeU16LE(QFile& f, quint16 v)
{
    char buf[2] = {
        static_cast<char>(v & 0xFF),
        static_cast<char>((v >> 8) & 0xFF)
    };
    f.write(buf, 2);
}

void writeU32LE(QFile& f, quint32 v)
{
    char buf[4] = {
        static_cast<char>(v & 0xFF),
        static_cast<char>((v >> 8) & 0xFF),
        static_cast<char>((v >> 16) & 0xFF),
        static_cast<char>((v >> 24) & 0xFF)
    };
    f.write(buf, 4);
}

void writeFourCC(QFile& f, const char cc[4])
{
    f.write(cc, 4);
}

struct AviIndexEntry {
    quint32 offsetFromMoviList; // offset relative to 'movi' FourCC
    quint32 size;
};

// Offsets inside the AVI header we patch on stop()
constexpr qint64 kOffRiffSize      = 4;
constexpr qint64 kOffAvihMicroSec  = 32;
constexpr qint64 kOffAvihMaxBytes  = 36;
constexpr qint64 kOffAvihTotalFrm  = 48;
constexpr qint64 kOffAvihWidth     = 64;
constexpr qint64 kOffAvihHeight    = 68;
constexpr qint64 kOffStrhLength    = 140;
constexpr qint64 kOffStrfWidth     = 192;
constexpr qint64 kOffStrfHeight    = 196;
constexpr qint64 kOffStrfSizeImg   = 208;
constexpr qint64 kOffMoviSize      = 232;
constexpr qint64 kOffMoviFourCC    = 236; // "movi" starts here; chunks start at 240

bool writeAviHeaderPlaceholder(QFile& f, int fps, int width, int height)
{
    const quint32 microSecPerFrame = static_cast<quint32>(1000000 / std::max(1, fps));

    // 0..11: RIFF <size> AVI
    writeFourCC(f, "RIFF");
    writeU32LE(f, 0); // patched later [offset 4]
    writeFourCC(f, "AVI ");

    // 12..23: LIST <size> hdrl
    writeFourCC(f, "LIST");
    writeU32LE(f, 208); // 4 ("hdrl") + 64 (avih) + 140 (strl) = 208
    writeFourCC(f, "hdrl");

    // 24..87: avih (8 + 56 = 64 bytes)
    writeFourCC(f, "avih");
    writeU32LE(f, 56);
    writeU32LE(f, microSecPerFrame);              // [32] dwMicroSecPerFrame
    writeU32LE(f, 10000000);                    // [36] dwMaxBytesPerSec
    writeU32LE(f, 0);                           // [40] dwPaddingGranularity
    writeU32LE(f, 0x10);                        // [44] dwFlags (AVIF_HASINDEX)
    writeU32LE(f, 0);                           // [48] dwTotalFrames (patched)
    writeU32LE(f, 0);                           // [52] dwInitialFrames
    writeU32LE(f, 1);                           // [56] dwStreams
    writeU32LE(f, 1024 * 1024);                 // [60] dwSuggestedBufferSize
    writeU32LE(f, static_cast<quint32>(width)); // [64] dwWidth
    writeU32LE(f, static_cast<quint32>(height));// [68] dwHeight
    for (int i = 0; i < 4; ++i) writeU32LE(f, 0); // [72..87] dwReserved[4]

    // 88..227: LIST <132> strl (4 + 64 (strh) + 48 (strf) + 16? let's compute exact!)
    // strl payload = 4 ("strl") + 64 (strh: 8+56) + 48 (strf: 8+40) = 116 bytes
    // Wait: let's fix hdrl size too: 4 ("hdrl") + 64 (avih) + 8 (LIST+sz) + 116 (strl) = 192
    // Let's seek-free compute: we'll keep exact byte offsets!
    // Actually let's check offsets:
    // avih ends at 88.
    // LIST strl starts at 88: 88..95 = LIST <116>, 96..99 = "strl"
    // strh starts at 100: 100..107 = "strh" <56>
    //   108: fccType ("vids")
    //   112: fccHandler ("MJPG")
    //   116: dwFlags (0)
    //   120: wPriority/wLanguage (0)
    //   124: dwInitialFrames (0)
    //   128: dwScale (1)
    //   132: dwRate (fps)
    //   136: dwStart (0)
    //   140: dwLength (patched!)
    //   144: dwSuggestedBufferSize (1MB)
    //   148: dwQuality (-1)
    //   152: dwSampleSize (0)
    //   156..163: rcFrame (0,0,width,height as 4x int16)
    // strf starts at 164: 164..171 = "strf" <40>
    //   172: biSize (40)
    //   176: biWidth
    //   180: biHeight
    //   184: biPlanes (1) + biBitCount (24)
    //   188: biCompression ("MJPG")
    //   192: biSizeImage
    //   196..211: XPels, YPels, ClrUsed, ClrImportant (all 0)
    // LIST movi starts at 212!
    //   212..215: "LIST"
    //   216..219: movi size
    //   220..223: "movi"
    Q_UNUSED(kOffRiffSize);
    return f.error() == QFile::NoError;
}

} // namespace

ScreenRecorder::ScreenRecorder(QObject* parent)
    : QObject(parent)
{
    connect(&m_captureTimer, &QTimer::timeout, this, &ScreenRecorder::captureTick);
}

ScreenRecorder::~ScreenRecorder()
{
    stop();
}

QString ScreenRecorder::lastError() const
{
    std::lock_guard<std::mutex> lk(m_errMutex);
    return m_lastError;
}

void ScreenRecorder::setError(const QString& err)
{
    {
        std::lock_guard<std::mutex> lk(m_errMutex);
        m_lastError = err;
    }
    emit errorOccurred(err);
}

qint64 ScreenRecorder::elapsedMs() const
{
    return m_recording.load() ? m_elapsed.elapsed() : 0;
}

bool ScreenRecorder::start(const QString& outputAviPath, const ScreenRecordingOptions& options)
{
    if (m_recording.load()) {
        setError(QStringLiteral("ScreenRecorder is already recording."));
        return false;
    }

    if (outputAviPath.trimmed().isEmpty()) {
        setError(QStringLiteral("Output AVI path is empty."));
        return false;
    }

    const QFileInfo fi(outputAviPath);
    QDir().mkpath(fi.absolutePath());

    m_options = options;
    m_options.fps = std::max(1, std::min(30, m_options.fps));
    m_options.jpegQuality = std::max(10, std::min(100, m_options.jpegQuality));
    m_options.maxQueueFrames = std::max(2, m_options.maxQueueFrames);

    m_outputPath = outputAviPath;
    m_writtenFrames = 0;
    m_droppedFrames = 0;
    m_bytesWritten = 0;
    m_stopWorker = false;
    {
        std::lock_guard<std::mutex> lk(m_queueMutex);
        m_frameQueue.clear();
    }
    {
        std::lock_guard<std::mutex> lk(m_errMutex);
        m_lastError.clear();
    }

    m_recording = true;
    m_elapsed.start();
    m_writerThread = std::thread(&ScreenRecorder::writerLoop, this);

    const int intervalMs = std::max(15, 1000 / m_options.fps);
    m_captureTimer.start(intervalMs);
    emit recordingChanged();

    // Capture first frame immediately
    captureTick();
    return true;
}

bool ScreenRecorder::stop()
{
    if (!m_recording.load() && !m_writerThread.joinable()) {
        return false;
    }

    m_captureTimer.stop();
    m_recording = false;
    m_stopWorker = true;
    m_queueCv.notify_all();

    if (m_writerThread.joinable()) {
        m_writerThread.join();
    }

    emit recordingChanged();
    emit recordingStopped(m_outputPath, m_writtenFrames.load());
    return true;
}

void ScreenRecorder::captureTick()
{
    if (!m_recording.load()) {
        return;
    }

    if (m_options.maxDurationMs > 0 && m_elapsed.elapsed() >= m_options.maxDurationMs) {
        stop();
        return;
    }
    if (m_options.maxFileSizeBytes > 0 && m_bytesWritten.load() >= m_options.maxFileSizeBytes) {
        stop();
        return;
    }

    ScreenCapturer cap;
    QImage img = cap.captureScreen(m_options.screenIndex);
    if (img.isNull()) {
        return;
    }

    if (m_options.maxWidth > 0 && img.width() > m_options.maxWidth) {
        img = img.scaledToWidth(m_options.maxWidth, Qt::SmoothTransformation);
    }

    {
        std::lock_guard<std::mutex> lk(m_queueMutex);
        if (static_cast<int>(m_frameQueue.size()) >= m_options.maxQueueFrames) {
            ++m_droppedFrames;
            return;
        }
        m_frameQueue.push_back(std::move(img));
    }
    m_queueCv.notify_one();
}

void ScreenRecorder::writerLoop()
{
    QFile file(m_outputPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setError(QStringLiteral("Cannot open output AVI file: %1").arg(m_outputPath));
        m_recording = false;
        return;
    }

    const int fps = m_options.fps;
    const quint32 microSecPerFrame = static_cast<quint32>(1000000 / std::max(1, fps));
    int videoWidth = 0;
    int videoHeight = 0;
    quint32 maxFrameBytes = 0;

    // Write 224-byte AVI header (exact offsets tracked below)
    writeFourCC(file, "RIFF");                  // 0
    writeU32LE(file, 0);                        // 4: RIFF size (patched)
    writeFourCC(file, "AVI ");                  // 8

    writeFourCC(file, "LIST");                  // 12
    writeU32LE(file, 192);                      // 16: 4 + 64 + 124 = 192
    writeFourCC(file, "hdrl");                  // 20

    // avih (64 bytes total: 24..87)
    writeFourCC(file, "avih");                  // 24
    writeU32LE(file, 56);                       // 28
    writeU32LE(file, microSecPerFrame);         // 32
    writeU32LE(file, 10000000);                 // 36
    writeU32LE(file, 0);                        // 40
    writeU32LE(file, 0x10);                     // 44: AVIF_HASINDEX
    const qint64 offTotalFrames = file.pos();   // 48
    writeU32LE(file, 0);                        // 48: dwTotalFrames (patched)
    writeU32LE(file, 0);                        // 52
    writeU32LE(file, 1);                        // 56: dwStreams
    writeU32LE(file, 1024 * 1024);              // 60
    const qint64 offAvihWidth = file.pos();     // 64
    writeU32LE(file, 0);                        // 64: dwWidth (patched)
    writeU32LE(file, 0);                        // 68: dwHeight (patched)
    for (int i = 0; i < 4; ++i) writeU32LE(file, 0); // 72..87

    // LIST strl (124 bytes total: 88..211)
    writeFourCC(file, "LIST");                  // 88
    writeU32LE(file, 116);                      // 92: 4 + 64 + 48 = 116
    writeFourCC(file, "strl");                  // 96

    // strh (64 bytes total: 100..163)
    writeFourCC(file, "strh");                  // 100
    writeU32LE(file, 56);                       // 104
    writeFourCC(file, "vids");                  // 108
    writeFourCC(file, "MJPG");                  // 112
    writeU32LE(file, 0);                        // 116: dwFlags
    writeU32LE(file, 0);                        // 120: wPriority/wLanguage
    writeU32LE(file, 0);                        // 124: dwInitialFrames
    writeU32LE(file, 1);                        // 128: dwScale
    writeU32LE(file, static_cast<quint32>(fps));// 132: dwRate
    writeU32LE(file, 0);                        // 136: dwStart
    const qint64 offStrhLength = file.pos();    // 140
    writeU32LE(file, 0);                        // 140: dwLength (patched)
    writeU32LE(file, 1024 * 1024);              // 144
    writeU32LE(file, 0xFFFFFFFFu);              // 148: dwQuality (-1)
    writeU32LE(file, 0);                        // 152: dwSampleSize
    const qint64 offStrhRect = file.pos();      // 156
    writeU16LE(file, 0); writeU16LE(file, 0);
    writeU16LE(file, 0); writeU16LE(file, 0);   // 160: right, bottom (patched)

    // strf (48 bytes total: 164..211)
    writeFourCC(file, "strf");                  // 164
    writeU32LE(file, 40);                       // 168
    writeU32LE(file, 40);                       // 172: biSize
    const qint64 offStrfWidth = file.pos();     // 176
    writeU32LE(file, 0);                        // 176: biWidth (patched)
    writeU32LE(file, 0);                        // 180: biHeight (patched)
    writeU16LE(file, 1);                        // 184: biPlanes
    writeU16LE(file, 24);                       // 186: biBitCount
    writeFourCC(file, "MJPG");                  // 188: biCompression
    const qint64 offStrfSizeImg = file.pos();   // 192
    writeU32LE(file, 0);                        // 192: biSizeImage (patched)
    for (int i = 0; i < 4; ++i) writeU32LE(file, 0); // 196..211

    // LIST movi (starts at 212)
    writeFourCC(file, "LIST");                  // 212
    const qint64 offMoviSize = file.pos();      // 216
    writeU32LE(file, 0);                        // 216: movi size (patched)
    const qint64 offMoviFourCC = file.pos();    // 220
    writeFourCC(file, "movi");                  // 220

    Q_UNUSED(writeAviHeaderPlaceholder);
    Q_UNUSED(kOffAvihMicroSec);
    Q_UNUSED(kOffAvihMaxBytes);
    Q_UNUSED(kOffAvihTotalFrm);
    Q_UNUSED(kOffAvihWidth);
    Q_UNUSED(kOffAvihHeight);
    Q_UNUSED(kOffStrhLength);
    Q_UNUSED(kOffStrfWidth);
    Q_UNUSED(kOffStrfHeight);
    Q_UNUSED(kOffStrfSizeImg);
    Q_UNUSED(kOffMoviSize);
    Q_UNUSED(kOffMoviFourCC);

    std::vector<AviIndexEntry> indexEntries;

    while (true) {
        QImage frame;
        {
            std::unique_lock<std::mutex> lk(m_queueMutex);
            m_queueCv.wait(lk, [&]() {
                return !m_frameQueue.empty() || m_stopWorker.load();
            });
            if (m_frameQueue.empty() && m_stopWorker.load()) {
                break;
            }
            frame = std::move(m_frameQueue.front());
            m_frameQueue.pop_front();
        }

        if (frame.isNull()) {
            continue;
        }
        if (videoWidth == 0) {
            videoWidth = frame.width();
            videoHeight = frame.height();
        }

        QByteArray jpegData;
        QBuffer buf(&jpegData);
        buf.open(QIODevice::WriteOnly);
        if (!frame.save(&buf, "JPEG", m_options.jpegQuality) || jpegData.isEmpty()) {
            continue;
        }

        const quint32 chunkSize = static_cast<quint32>(jpegData.size());
        maxFrameBytes = std::max(maxFrameBytes, chunkSize);

        const quint32 relOffset = static_cast<quint32>(file.pos() - offMoviFourCC);
        writeFourCC(file, "00dc");
        writeU32LE(file, chunkSize);
        file.write(jpegData);
        if (chunkSize & 1u) {
            file.putChar('\0'); // RIFF 2-byte alignment
        }

        indexEntries.push_back(AviIndexEntry{ relOffset, chunkSize });
        ++m_writtenFrames;
        m_bytesWritten = file.pos();
    }

    const qint64 moviEnd = file.pos();
    const quint32 moviSize = static_cast<quint32>(moviEnd - offMoviFourCC);

    // Write idx1 index chunk
    writeFourCC(file, "idx1");
    writeU32LE(file, static_cast<quint32>(indexEntries.size() * 16));
    for (const AviIndexEntry& e : indexEntries) {
        writeFourCC(file, "00dc");
        writeU32LE(file, 0x10); // AVIIF_KEYFRAME
        writeU32LE(file, e.offsetFromMoviList);
        writeU32LE(file, e.size);
    }

    const qint64 fileEnd = file.pos();
    const quint32 totalFrames = static_cast<quint32>(indexEntries.size());

    // Patch header fields
    file.seek(4);
    writeU32LE(file, static_cast<quint32>(fileEnd - 8));

    file.seek(offTotalFrames);
    writeU32LE(file, totalFrames);

    file.seek(offAvihWidth);
    writeU32LE(file, static_cast<quint32>(videoWidth));
    writeU32LE(file, static_cast<quint32>(videoHeight));

    file.seek(offStrhLength);
    writeU32LE(file, totalFrames);

    file.seek(offStrhRect + 4);
    writeU16LE(file, static_cast<quint16>(videoWidth));
    writeU16LE(file, static_cast<quint16>(videoHeight));

    file.seek(offStrfWidth);
    writeU32LE(file, static_cast<quint32>(videoWidth));
    writeU32LE(file, static_cast<quint32>(videoHeight));

    file.seek(offStrfSizeImg);
    writeU32LE(file, maxFrameBytes);

    file.seek(offMoviSize);
    writeU32LE(file, moviSize);

    file.flush();
    file.close();
}

} // namespace masiauto
