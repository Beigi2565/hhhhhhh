#include "masiauto/recording/action_recorder.hpp"

#include "masiauto/platform/win_desktop_backend.hpp"
#include "masiauto/platform/win_uia_backend.hpp"

#include <algorithm>
#include <cmath>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace masiauto {

namespace {

#ifdef _WIN32
struct VkMapping {
    int vk;
    KeyCode code;
};

const VkMapping kTrackedKeys[] = {
    { VK_CONTROL, KeyCode::Ctrl },
    { VK_SHIFT,   KeyCode::Shift },
    { VK_MENU,    KeyCode::Alt },
    { VK_LWIN,    KeyCode::Meta },
    { VK_RETURN,  KeyCode::Enter },
    { VK_TAB,     KeyCode::Tab },
    { VK_ESCAPE,  KeyCode::Escape },
    { VK_BACK,    KeyCode::Backspace },
    { VK_DELETE,  KeyCode::Delete },
    { VK_SPACE,   KeyCode::Space },
    { VK_UP,      KeyCode::Up },
    { VK_DOWN,    KeyCode::Down },
    { VK_LEFT,    KeyCode::Left },
    { VK_RIGHT,   KeyCode::Right },
    { VK_HOME,    KeyCode::Home },
    { VK_END,     KeyCode::End },
    { VK_PRIOR,   KeyCode::PageUp },
    { VK_NEXT,    KeyCode::PageDown },
    { VK_F1, KeyCode::F1 }, { VK_F2, KeyCode::F2 }, { VK_F3, KeyCode::F3 },
    { VK_F4, KeyCode::F4 }, { VK_F5, KeyCode::F5 }, { VK_F6, KeyCode::F6 },
    { VK_F7, KeyCode::F7 }, { VK_F8, KeyCode::F8 }, { VK_F9, KeyCode::F9 },
    { VK_F10, KeyCode::F10 }, { VK_F11, KeyCode::F11 }, { VK_F12, KeyCode::F12 },
    { 'A', KeyCode::A }, { 'B', KeyCode::B }, { 'C', KeyCode::C }, { 'D', KeyCode::D },
    { 'E', KeyCode::E }, { 'F', KeyCode::F }, { 'G', KeyCode::G }, { 'H', KeyCode::H },
    { 'I', KeyCode::I }, { 'J', KeyCode::J }, { 'K', KeyCode::K }, { 'L', KeyCode::L },
    { 'M', KeyCode::M }, { 'N', KeyCode::N }, { 'O', KeyCode::O }, { 'P', KeyCode::P },
    { 'Q', KeyCode::Q }, { 'R', KeyCode::R }, { 'S', KeyCode::S }, { 'T', KeyCode::T },
    { 'U', KeyCode::U }, { 'V', KeyCode::V }, { 'W', KeyCode::W }, { 'X', KeyCode::X },
    { 'Y', KeyCode::Y }, { 'Z', KeyCode::Z },
    { '0', KeyCode::Num0 }, { '1', KeyCode::Num1 }, { '2', KeyCode::Num2 },
    { '3', KeyCode::Num3 }, { '4', KeyCode::Num4 }, { '5', KeyCode::Num5 },
    { '6', KeyCode::Num6 }, { '7', KeyCode::Num7 }, { '8', KeyCode::Num8 },
    { '9', KeyCode::Num9 },
    { VK_NUMPAD0, KeyCode::Num0 }, { VK_NUMPAD1, KeyCode::Num1 }, { VK_NUMPAD2, KeyCode::Num2 },
    { VK_NUMPAD3, KeyCode::Num3 }, { VK_NUMPAD4, KeyCode::Num4 }, { VK_NUMPAD5, KeyCode::Num5 },
    { VK_NUMPAD6, KeyCode::Num6 }, { VK_NUMPAD7, KeyCode::Num7 }, { VK_NUMPAD8, KeyCode::Num8 },
    { VK_NUMPAD9, KeyCode::Num9 },
    { VK_DECIMAL,  static_cast<KeyCode>(VK_DECIMAL) },
    { VK_ADD,      static_cast<KeyCode>(VK_ADD) },
    { VK_SUBTRACT, static_cast<KeyCode>(VK_SUBTRACT) },
    { VK_MULTIPLY, static_cast<KeyCode>(VK_MULTIPLY) },
    { VK_DIVIDE,   static_cast<KeyCode>(VK_DIVIDE) },
    { VK_OEM_1,      static_cast<KeyCode>(VK_OEM_1) },
    { VK_OEM_PLUS,   static_cast<KeyCode>(VK_OEM_PLUS) },
    { VK_OEM_COMMA,  static_cast<KeyCode>(VK_OEM_COMMA) },
    { VK_OEM_MINUS,  static_cast<KeyCode>(VK_OEM_MINUS) },
    { VK_OEM_PERIOD, static_cast<KeyCode>(VK_OEM_PERIOD) },
    { VK_OEM_2,      static_cast<KeyCode>(VK_OEM_2) },
    { VK_OEM_3,      static_cast<KeyCode>(VK_OEM_3) },
    { VK_OEM_4,      static_cast<KeyCode>(VK_OEM_4) },
    { VK_OEM_5,      static_cast<KeyCode>(VK_OEM_5) },
    { VK_OEM_6,      static_cast<KeyCode>(VK_OEM_6) },
    { VK_OEM_7,      static_cast<KeyCode>(VK_OEM_7) }
};

QString vkToPrintableText(int vk)
{
    if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0 ||
        (GetAsyncKeyState(VK_MENU) & 0x8000) != 0) {
        return QString();
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        return QString(QChar('0' + (vk - VK_NUMPAD0)));
    }
    if (vk == VK_SPACE) {
        return QStringLiteral(" ");
    }

    BYTE keyState[256] = {};
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) {
        keyState[VK_SHIFT] = 0x80;
    }
    if (GetKeyState(VK_CAPITAL) & 0x0001) {
        keyState[VK_CAPITAL] = 0x01;
    }

    HWND fg = GetForegroundWindow();
    const DWORD tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    HKL layout = GetKeyboardLayout(tid);
    const UINT scanCode = MapVirtualKeyExW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC, layout);

    wchar_t buf[8] = {};
    const int rc = ToUnicodeEx(static_cast<UINT>(vk), scanCode, keyState, buf, 7, 0, layout);
    if (rc > 0) {
        QString out = QString::fromWCharArray(buf, rc);
        if (!out.isEmpty() && out.at(0).unicode() >= 0x20) {
            return out;
        }
    }

    if (vk >= '0' && vk <= '9') {
        return QString(QChar(vk));
    }
    if (vk >= 'A' && vk <= 'Z') {
        const bool upper = ((keyState[VK_SHIFT] & 0x80) != 0) ^ ((keyState[VK_CAPITAL] & 0x01) != 0);
        return QString(upper ? QChar(vk) : QChar(vk).toLower());
    }
    return QString();
}
#endif

} // namespace

ActionRecorder::ActionRecorder(QObject* parent)
    : QObject(parent)
{
    connect(&m_pollTimer, &QTimer::timeout, this, &ActionRecorder::pollInputState);
}

ActionRecorder::~ActionRecorder()
{
    if (m_recording) {
        stop();
    }
}

void ActionRecorder::setOptions(const RecordingOptions& options)
{
    m_options = options;
}

void ActionRecorder::start(const QString& sessionName)
{
    if (m_recording) {
        return;
    }

    m_session = RecordedSession{};
    m_session.name = sessionName;
    m_lastMouseSampleMs = -1000;
    m_lastLeftDownMs = -10000;
    m_lastLeftDownPos = QPoint();
    m_prevKeyStates.fill(false);

#ifdef _WIN32
    POINT pt{};
    GetCursorPos(&pt);
    m_lastCursorPos = QPoint(pt.x, pt.y);
    m_prevLeftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    m_prevRightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    m_prevMiddleDown = (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;

    for (const auto& m : kTrackedKeys) {
        m_prevKeyStates[static_cast<size_t>(m.vk)] = (GetAsyncKeyState(m.vk) & 0x8000) != 0;
    }
#endif

    m_elapsed.start();
    m_recording = true;
    emit recordingChanged();
    emit eventCountChanged();

    const int pollHz = std::max(m_options.mouseSampleRateHz, 30);
    const int intervalMs = std::max(10, 1000 / pollHz);
    m_pollTimer.start(intervalMs);
}

RecordedSession ActionRecorder::stop()
{
    if (!m_recording) {
        return m_session;
    }

    m_pollTimer.stop();
    m_recording = false;
    m_session.durationMs = m_elapsed.elapsed();
    emit recordingChanged();
    emit recordingStopped(m_session);
    return m_session;
}

void ActionRecorder::appendManualEvent(const RecordedEvent& event)
{
    RecordedEvent ev = event;
    if (m_recording && ev.timestampMs == 0 && !m_session.events.empty()) {
        ev.timestampMs = m_elapsed.elapsed();
    }
    m_session.events.push_back(ev);
    emit eventCountChanged();
    emit eventRecorded(ev);
}

void ActionRecorder::pollInputState()
{
#ifdef _WIN32
    if (!m_recording) {
        return;
    }

    const qint64 nowMs = m_elapsed.elapsed();

    POINT pt{};
    GetCursorPos(&pt);
    const QPoint pos(pt.x, pt.y);

    // 1. Sample mouse movement at configured Hz
    if (m_options.recordMouseMove && m_options.mouseSampleRateHz > 0) {
        const qint64 minIntervalMs = std::max<qint64>(1, 1000 / m_options.mouseSampleRateHz);
        if (pos != m_lastCursorPos && (nowMs - m_lastMouseSampleMs) >= minIntervalMs) {
            m_lastMouseSampleMs = nowMs;
            m_lastCursorPos = pos;

            RecordedEvent ev;
            ev.timestampMs = nowMs;
            ev.type = RecordedEventType::MouseMove;
            ev.position = pos;
            m_session.events.push_back(ev);
            emit eventCountChanged();
            emit eventRecorded(ev);
        }
    }

    // 2. Record mouse button transitions
    if (m_options.recordClicks) {
        const auto checkBtn = [&](int vk, MouseButton btn, bool& prevState) {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down != prevState) {
                prevState = down;
                RecordedEvent ev;
                ev.timestampMs = nowMs;
                ev.type = down ? RecordedEventType::MouseDown : RecordedEventType::MouseUp;
                ev.position = pos;
                ev.mouseButton = btn;
                if (down) {
                    if (btn == MouseButton::Left) {
                        const qint64 dblWindow = static_cast<qint64>(GetDoubleClickTime());
                        if ((nowMs - m_lastLeftDownMs) <= dblWindow &&
                            std::abs(pos.x() - m_lastLeftDownPos.x()) <= 6 &&
                            std::abs(pos.y() - m_lastLeftDownPos.y()) <= 6) {
                            ev.clickCount = 2;
                            m_lastLeftDownMs = -10000;
                        } else {
                            m_lastLeftDownMs = nowMs;
                            m_lastLeftDownPos = pos;
                        }
                    }
                    if (m_options.captureUiaTargets) {
                        ev.uiaTarget = WinUiaBackend::inspectPoint(pos.x(), pos.y());
                    }
                }
                m_session.events.push_back(ev);
                emit eventCountChanged();
                emit eventRecorded(ev);
            }
        };

        checkBtn(VK_LBUTTON, MouseButton::Left, m_prevLeftDown);
        checkBtn(VK_RBUTTON, MouseButton::Right, m_prevRightDown);
        checkBtn(VK_MBUTTON, MouseButton::Middle, m_prevMiddleDown);
    }

    // 3. Record keyboard transitions
    if (m_options.recordKeyboard) {
        for (const auto& m : kTrackedKeys) {
            const bool down = (GetAsyncKeyState(m.vk) & 0x8000) != 0;
            bool& prev = m_prevKeyStates[static_cast<size_t>(m.vk)];
            if (down != prev) {
                prev = down;
                RecordedEvent ev;
                ev.timestampMs = nowMs;
                ev.type = down ? RecordedEventType::KeyDown : RecordedEventType::KeyUp;
                ev.position = pos;
                ev.key = m.code;
                if (down) {
                    ev.text = vkToPrintableText(m.vk);
                }
                m_session.events.push_back(ev);
                emit eventCountChanged();
                emit eventRecorded(ev);
            }
        }
    }
#endif
}

} // namespace masiauto
