#include "masiauto/recording/action_player.hpp"

#include "masiauto/platform/win_desktop_backend.hpp"
#include "masiauto/platform/win_uia_backend.hpp"

#include <QCoreApplication>
#include <QThread>
#include <algorithm>
#include <memory>

namespace masiauto {

ActionPlayer::ActionPlayer(QObject* parent)
    : QObject(parent)
{
}

ActionPlayer::~ActionPlayer()
{
    stop();
}

void ActionPlayer::stop()
{
    m_stopRequested = true;
}

bool ActionPlayer::play(const RecordedSession& session, BackendMode mode, double speedMultiplier)
{
    if (m_playing || session.events.empty()) {
        return false;
    }

    m_playing = true;
    m_stopRequested = false;
    emit playingChanged();

    const double speed = std::max(0.1, speedMultiplier);
    bool allOk = true;

    if (mode == BackendMode::ActiveDesktop) {
        WinDesktopBackend desktop;
        if (!desktop.isSupported()) {
            m_playing = false;
            emit playingChanged();
            emit finished(false);
            return false;
        }

        qint64 prevTs = 0;
        const int total = static_cast<int>(session.events.size());
        for (int i = 0; i < total; ++i) {
            if (m_stopRequested) {
                allOk = false;
                break;
            }
            const RecordedEvent& ev = session.events[static_cast<size_t>(i)];
            const qint64 deltaMs = std::max<qint64>(0, ev.timestampMs - prevTs);
            prevTs = ev.timestampMs;

            if (deltaMs > 0) {
                qint64 remaining = static_cast<qint64>(static_cast<double>(deltaMs) / speed);
                while (remaining > 0 && !m_stopRequested) {
                    const qint64 step = std::min<qint64>(50, remaining);
                    QThread::msleep(static_cast<unsigned long>(step));
                    remaining -= step;
                }
                if (m_stopRequested) {
                    allOk = false;
                    break;
                }
            }

            switch (ev.type) {
            case RecordedEventType::MouseMove:
                desktop.moveMouse(ev.position.x(), ev.position.y());
                break;
            case RecordedEventType::MouseDown:
                desktop.moveMouse(ev.position.x(), ev.position.y());
                desktop.mouseDown(ev.mouseButton);
                break;
            case RecordedEventType::MouseUp:
                desktop.moveMouse(ev.position.x(), ev.position.y());
                desktop.mouseUp(ev.mouseButton);
                break;
            case RecordedEventType::MouseWheel:
                desktop.scrollMouse(ev.wheelDelta, 0);
                break;
            case RecordedEventType::KeyDown:
                desktop.sendKey(ev.key, true);
                break;
            case RecordedEventType::KeyUp:
                desktop.sendKey(ev.key, false);
                break;
            case RecordedEventType::TextInput:
                desktop.typeText(ev.text);
                break;
            case RecordedEventType::PasteText:
                desktop.pasteText(ev.text);
                break;
            case RecordedEventType::Shortcut:
                desktop.sendShortcut(ev.shortcutKeys);
                break;
            }

            emit progress(i + 1, total);
            QCoreApplication::processEvents();
        }
    } else if (mode == BackendMode::VirtualDesktopUIA || mode == BackendMode::VisibleUIA) {
        const bool visibleUia = (mode == BackendMode::VisibleUIA);
        WinUiaBackend uia;
        WinDesktopBackend desktop;
        if (!uia.isSupported() || (visibleUia && !desktop.isSupported())) {
            m_playing = false;
            emit playingChanged();
            emit finished(false);
            return false;
        }

        UiaTargetInfo activeTarget;
        QPoint activePosition;
        QString pendingTypedText;
        qint64 prevUiaTs = 0;
        const int total = static_cast<int>(session.events.size());

        const auto sendWholeString = [&](const UiaTargetInfo& target, const QString& text) -> bool {
            if (text.isEmpty()) {
                return true;
            }
            bool ok = uia.setTargetText(target, text, !visibleUia);
            if (ok) {
                emit stepLog(QStringLiteral("%1 SetValue('%2') -> OK")
                                 .arg(visibleUia ? QStringLiteral("Visible UIA") : QStringLiteral("UIA"),
                                      text));
                return true;
            }
            if (visibleUia) {
                // Target does not expose ValuePattern (e.g. Excel cell / custom grid):
                // ensure target is focused and type/paste the whole string cleanly at OS level.
                QPoint center;
                if (uia.getElementCenter(target, center, true)) {
                    desktop.moveMouse(center.x(), center.y());
                } else {
                    uia.focusTarget(target, true);
                }
                bool hasUnicodeOrNewline = false;
                for (int k = 0; k < text.length(); ++k) {
                    const ushort ch = text.at(k).unicode();
                    if (ch > 127 || ch == '\n' || ch == '\r') {
                        hasUnicodeOrNewline = true;
                        break;
                    }
                }
                ok = hasUnicodeOrNewline ? desktop.pasteText(text) : desktop.typeText(text);
                emit stepLog(QStringLiteral("Visible UIA %1('%2') -> %3")
                                 .arg(hasUnicodeOrNewline ? QStringLiteral("PasteText") : QStringLiteral("TypeText"),
                                      text,
                                      ok ? QStringLiteral("OK") : QStringLiteral("FAILED")));
                return ok;
            }
            emit stepLog(QStringLiteral("UIA SetValue('%1') -> FAILED").arg(text));
            return false;
        };

        const auto flushPendingText = [&]() -> bool {
            if (!pendingTypedText.isEmpty() && activeTarget.isValid()) {
                if (!uia.waitForTarget(activeTarget, 4000, &m_stopRequested)) {
                    emit stepLog(QStringLiteral("[FAIL] Target '%1' not available for text input - stopping execution!")
                                     .arg(activeTarget.elementName));
                    pendingTypedText.clear();
                    return false;
                }
                const QString textToSend = pendingTypedText;
                pendingTypedText.clear();
                return sendWholeString(activeTarget, textToSend);
            }
            return true;
        };

        for (int i = 0; i < total; ++i) {
            if (m_stopRequested) {
                allOk = false;
                break;
            }
            const RecordedEvent& ev = session.events[static_cast<size_t>(i)];

            if (ev.type == RecordedEventType::MouseDown && ev.uiaTarget.isValid()) {
                // Skip clicking the recorder's own Stop button
                if (ev.uiaTarget.elementName == QLatin1String("Stop & Save Session")) {
                    emit stepLog(QStringLiteral("UIA Skip self-control: Stop & Save Session"));
                    continue;
                }

                const qint64 deltaMs = std::max<qint64>(0, ev.timestampMs - prevUiaTs);
                prevUiaTs = ev.timestampMs;
                const unsigned long waitMs = static_cast<unsigned long>(
                    std::min<qint64>(500, std::max<qint64>(80, static_cast<qint64>(deltaMs / speed))));
                QThread::msleep(waitMs);

                if (!flushPendingText()) {
                    allOk = false;
                    break;
                }

                if (!uia.waitForTarget(ev.uiaTarget, 4000, &m_stopRequested)) {
                    if (m_stopRequested) {
                        emit stepLog(QStringLiteral("[STOP] UIA playback cancelled by user."));
                    } else {
                        emit stepLog(QStringLiteral("[FAIL] Step %1: Element '%2' (id='%3' in '%4') not available within 4000ms - stopping execution!")
                                         .arg(i + 1)
                                         .arg(ev.uiaTarget.elementName,
                                              ev.uiaTarget.automationId,
                                              ev.uiaTarget.windowTitle));
                    }
                    allOk = false;
                    break;
                }

                activeTarget = ev.uiaTarget;
                activePosition = ev.position;
                const int clicks = std::max(1, ev.clickCount);

                if (visibleUia) {
                    QPoint clickPt;
                    bool hasTargetPt = uia.getElementCenter(activeTarget, clickPt, true);
                    if (!hasTargetPt && !activePosition.isNull()) {
                        uia.focusTarget(activeTarget, true);
                        clickPt = activePosition;
                        hasTargetPt = true;
                    }
                    if (hasTargetPt) {
                        desktop.moveMouse(clickPt.x(), clickPt.y());
                        QThread::msleep(120);
                        bool ok = true;
                        if (clicks == 2) {
                            ok = desktop.clickMouse(ev.mouseButton, true);
                        } else {
                            for (int c = 0; c < clicks; ++c) {
                                ok = ok && desktop.clickMouse(ev.mouseButton, false);
                                if (c + 1 < clicks) {
                                    QThread::msleep(40);
                                }
                            }
                        }
                        emit stepLog(QStringLiteral("Visible UIA Click%1('%2' @ %3,%4) -> %5")
                                         .arg(clicks > 1 ? QStringLiteral(" x%1").arg(clicks) : QString(),
                                              activeTarget.elementName)
                                         .arg(clickPt.x())
                                         .arg(clickPt.y())
                                         .arg(ok ? QStringLiteral("OK") : QStringLiteral("FAILED")));
                        if (!ok) {
                            allOk = false;
                            break;
                        }
                    } else {
                        const bool ok = uia.invokeTarget(activeTarget, clicks);
                        emit stepLog(QStringLiteral("Visible UIA Invoke%1('%2' / id='%3') -> %4")
                                         .arg(clicks > 1 ? QStringLiteral(" x%1").arg(clicks) : QString(),
                                              activeTarget.elementName,
                                              activeTarget.automationId,
                                              ok ? QStringLiteral("OK") : QStringLiteral("SKIP/NO_INVOKE")));
                    }
                } else {
                    const bool ok = uia.invokeTarget(activeTarget, clicks);
                    emit stepLog(QStringLiteral("UIA Invoke%1('%2' / id='%3' in '%4') -> %5")
                                     .arg(clicks > 1 ? QStringLiteral(" x%1").arg(clicks) : QString(),
                                          activeTarget.elementName,
                                          activeTarget.automationId,
                                          activeTarget.windowTitle,
                                          ok ? QStringLiteral("OK") : QStringLiteral("SKIP/NO_INVOKE")));
                }
            } else if (ev.type == RecordedEventType::TextInput || ev.type == RecordedEventType::PasteText) {
                if (ev.uiaTarget.isValid()) {
                    activeTarget = ev.uiaTarget;
                }
                if (activeTarget.isValid()) {
                    if (!uia.waitForTarget(activeTarget, 4000, &m_stopRequested)) {
                        emit stepLog(QStringLiteral("[FAIL] Step %1: Target '%2' not available within 4000ms - stopping execution!")
                                         .arg(i + 1)
                                         .arg(activeTarget.elementName));
                        allOk = false;
                        break;
                    }
                    if (!sendWholeString(activeTarget, ev.text)) {
                        allOk = false;
                        break;
                    }
                }
            } else if (ev.type == RecordedEventType::KeyDown) {
                if (!ev.text.isEmpty()) {
                    pendingTypedText.append(ev.text);
                } else {
                    const uint16_t raw = static_cast<uint16_t>(ev.key);
                    if ((raw >= 'A' && raw <= 'Z') || (raw >= '0' && raw <= '9')) {
                        pendingTypedText.append(QChar(raw).toLower());
                    } else if (ev.key == KeyCode::Space) {
                        pendingTypedText.append(QLatin1Char(' '));
                    } else if (ev.key == KeyCode::Backspace && !pendingTypedText.isEmpty()) {
                        pendingTypedText.chop(1);
                    } else if (ev.key == KeyCode::Enter || ev.key == KeyCode::Tab) {
                        if (!flushPendingText()) {
                            allOk = false;
                            break;
                        }
                        const bool ok = visibleUia
                            ? desktop.tapKey(ev.key)
                            : uia.sendTargetKey(activeTarget, ev.key);
                        emit stepLog(QStringLiteral("%1 Key(%2) -> %3")
                                         .arg(visibleUia ? QStringLiteral("Visible UIA") : QStringLiteral("UIA"),
                                              ev.key == KeyCode::Enter ? QStringLiteral("Enter") : QStringLiteral("Tab"),
                                              ok ? QStringLiteral("OK") : QStringLiteral("SKIP")));
                    }
                }
            }

            emit progress(i + 1, total);
            QCoreApplication::processEvents();
        }
        if (allOk && !flushPendingText()) {
            allOk = false;
        }
    }

    m_playing = false;
    emit playingChanged();
    emit finished(allOk);
    return allOk;
}

} // namespace masiauto
