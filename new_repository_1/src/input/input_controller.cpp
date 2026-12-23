#include "masiauto/input/input_controller.hpp"

#ifdef _WIN32
#include "masiauto/platform/win_desktop_backend.hpp"
#endif

#include <QThread>

namespace masiauto {

InputController::InputController(std::unique_ptr<IDesktopBackend> backend)
    : m_backend(std::move(backend))
{
    if (!m_backend) {
#ifdef _WIN32
        m_backend = std::make_unique<WinDesktopBackend>();
#endif
    }
}

InputController::~InputController() = default;

void InputController::setBackend(std::unique_ptr<IDesktopBackend> backend)
{
    m_backend = std::move(backend);
}

IDesktopBackend* InputController::backend() const
{
    return m_backend.get();
}

bool InputController::isReady() const
{
    return m_backend && m_backend->isSupported();
}

BackendMode InputController::activeMode() const
{
    return m_backend ? m_backend->mode() : BackendMode::ActiveDesktop;
}

QPoint InputController::cursorPosition() const
{
    return isReady() ? m_backend->cursorPosition() : QPoint();
}

bool InputController::moveTo(int x, int y)
{
    return isReady() && m_backend->moveMouse(x, y);
}

bool InputController::click(MouseButton button, bool doubleClick)
{
    return isReady() && m_backend->clickMouse(button, doubleClick);
}

bool InputController::clickAt(int x, int y, MouseButton button, bool doubleClick)
{
    if (!isReady()) {
        return false;
    }
    if (!m_backend->moveMouse(x, y)) {
        return false;
    }
    QThread::msleep(10);
    return m_backend->clickMouse(button, doubleClick);
}

bool InputController::drag(int fromX, int fromY, int toX, int toY, MouseButton button)
{
    if (!isReady()) {
        return false;
    }
    if (!m_backend->moveMouse(fromX, fromY)) {
        return false;
    }
    QThread::msleep(10);
    if (!m_backend->mouseDown(button)) {
        return false;
    }
    QThread::msleep(20);
    if (!m_backend->moveMouse(toX, toY)) {
        m_backend->mouseUp(button);
        return false;
    }
    QThread::msleep(20);
    return m_backend->mouseUp(button);
}

bool InputController::scroll(int deltaY, int deltaX)
{
    return isReady() && m_backend->scrollMouse(deltaY, deltaX);
}

bool InputController::tapKey(KeyCode key)
{
    return isReady() && m_backend->tapKey(key);
}

bool InputController::shortcut(const std::vector<KeyCode>& keys)
{
    return isReady() && m_backend->sendShortcut(keys);
}

bool InputController::typeText(const QString& text)
{
    return isReady() && m_backend->typeText(text);
}

bool InputController::pasteText(const QString& text)
{
    return isReady() && m_backend->pasteText(text);
}

} // namespace masiauto
