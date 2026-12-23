#include "masiauto/platform/win_uia_backend.hpp"
#include "masiauto/platform/win_desktop_backend.hpp"

#include <QElapsedTimer>
#include <QThread>
#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#if __has_include(<uiautomation.h>)
#include <uiautomation.h>
#if defined(__IUIAutomation_INTERFACE_DEFINED__) && defined(UIA_InvokePatternId)
#define MASIAUTO_HAS_UIA 1
#else
#define MASIAUTO_HAS_UIA 0
#endif
#else
#define MASIAUTO_HAS_UIA 0
#endif
#else
#define MASIAUTO_HAS_UIA 0
#endif

namespace masiauto {

#if MASIAUTO_HAS_UIA
namespace {

// Explicit GUIDs ensure clean linking on MinGW 7.3 (Qt 5.12.1) as well as MSVC
const GUID kClsidCuiAutomation =
    {0xff48dba4, 0x60ef, 0x4201, {0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e}};
const GUID kIidIuiAutomation =
    {0x30cbe57d, 0xd9d0, 0x452a, {0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee}};
const GUID kIidIuiAutomationInvokePattern =
    {0xfb377fbe, 0x8ea6, 0x46d5, {0x9c, 0x73, 0x64, 0x99, 0x64, 0x2d, 0x30, 0x59}};
const GUID kIidIuiAutomationValuePattern =
    {0xa94cd8b1, 0x0844, 0x4cd6, {0x9d, 0x2d, 0x64, 0x05, 0x37, 0xab, 0x39, 0xe9}};
const GUID kIidIuiAutomationSelectionItemPattern =
    {0xa8efa66a, 0x0fda, 0x421a, {0x91, 0x94, 0x38, 0x02, 0x1f, 0x35, 0x78, 0xea}};
const GUID kIidIuiAutomationTogglePattern =
    {0x94cf8058, 0x9b8d, 0x4ab9, {0x8b, 0xfd, 0x4c, 0xd0, 0xa3, 0x3c, 0x8c, 0x70}};
const GUID kIidIuiAutomationExpandCollapsePattern =
    {0x619be086, 0x1f4e, 0x4ee4, {0xba, 0xfa, 0x21, 0x01, 0x28, 0x7b, 0xf0, 0x73}};

class ScopedComInit {
public:
    ScopedComInit()
    {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        m_shouldUninit = (hr == S_OK || hr == S_FALSE);
        m_ok = SUCCEEDED(hr) || (hr == RPC_E_CHANGED_MODE);
    }
    ~ScopedComInit()
    {
        if (m_shouldUninit) {
            CoUninitialize();
        }
    }
    bool isOk() const { return m_ok; }

private:
    bool m_ok = false;
    bool m_shouldUninit = false;
};

QString bstrToQString(BSTR bstr)
{
    if (!bstr) {
        return QString();
    }
    return QString::fromWCharArray(bstr, static_cast<int>(SysStringLen(bstr)));
}

IUIAutomation* createUiaInstance()
{
    IUIAutomation* uia = nullptr;
    const HRESULT hr = CoCreateInstance(
        kClsidCuiAutomation,
        nullptr,
        CLSCTX_INPROC_SERVER,
        kIidIuiAutomation,
        reinterpret_cast<void**>(&uia));
    if (FAILED(hr)) {
        return nullptr;
    }
    return uia;
}

IUIAutomationElement* findTargetElement(IUIAutomation* uia, const UiaTargetInfo& target)
{
    if (!uia || !target.isValid()) {
        return nullptr;
    }

    IUIAutomationElement* directWindowElem = nullptr;

    // Fast path: if recorded native HWND is still alive, try ElementFromHandle directly
    if (target.nativeWindowHandle != 0) {
        HWND hwnd = reinterpret_cast<HWND>(target.nativeWindowHandle);
        if (IsWindow(hwnd)) {
            IUIAutomationElement* directElem = nullptr;
            if (SUCCEEDED(uia->ElementFromHandle(hwnd, &directElem)) && directElem) {
                if (target.automationId.isEmpty() && target.elementName.isEmpty()) {
                    return directElem;
                }
                // Check if directElem itself matches
                BSTR autoId = nullptr;
                if (SUCCEEDED(directElem->get_CurrentAutomationId(&autoId)) && autoId) {
                    const QString idStr = bstrToQString(autoId);
                    SysFreeString(autoId);
                    if (!target.automationId.isEmpty() && idStr == target.automationId) {
                        return directElem;
                    }
                }
                directWindowElem = directElem;
            }
        }
    }

    IUIAutomationElement* root = nullptr;
    if (!directWindowElem) {
        if (FAILED(uia->GetRootElement(&root)) || !root) {
            return nullptr;
        }
    }

    IUIAutomationElement* searchScope = directWindowElem ? directWindowElem : root;
    IUIAutomationElement* windowElem = directWindowElem;

    // Narrow search to target window if available
    if (!directWindowElem && root && !target.windowTitle.isEmpty()) {
        VARIANT varName;
        VariantInit(&varName);
        varName.vt = VT_BSTR;
        varName.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(target.windowTitle.utf16()));

        IUIAutomationCondition* winCond = nullptr;
        if (SUCCEEDED(uia->CreatePropertyCondition(UIA_NamePropertyId, varName, &winCond)) && winCond) {
            root->FindFirst(TreeScope_Children, winCond, &windowElem);
            winCond->Release();
        }
        VariantClear(&varName);
        if (windowElem) {
            searchScope = windowElem;
        }
    }

    IUIAutomationElement* found = nullptr;

    // 1. Prefer AutomationId (most reliable)
    if (!target.automationId.isEmpty()) {
        VARIANT varId;
        VariantInit(&varId);
        varId.vt = VT_BSTR;
        varId.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(target.automationId.utf16()));

        IUIAutomationCondition* cond = nullptr;
        if (SUCCEEDED(uia->CreatePropertyCondition(UIA_AutomationIdPropertyId, varId, &cond)) && cond) {
            searchScope->FindFirst(TreeScope_Descendants, cond, &found);
            cond->Release();
        }
        VariantClear(&varId);
    }

    // 2. Fallback to Element Name (preferring matching ControlType if known)
    if (!found && !target.elementName.isEmpty()) {
        VARIANT varName;
        VariantInit(&varName);
        varName.vt = VT_BSTR;
        varName.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(target.elementName.utf16()));

        IUIAutomationCondition* nameCond = nullptr;
        if (SUCCEEDED(uia->CreatePropertyCondition(UIA_NamePropertyId, varName, &nameCond)) && nameCond) {
            if (target.controlType != 0) {
                VARIANT varType;
                VariantInit(&varType);
                varType.vt = VT_I4;
                varType.lVal = static_cast<LONG>(target.controlType);
                IUIAutomationCondition* typeCond = nullptr;
                if (SUCCEEDED(uia->CreatePropertyCondition(UIA_ControlTypePropertyId, varType, &typeCond)) && typeCond) {
                    IUIAutomationCondition* andCond = nullptr;
                    if (SUCCEEDED(uia->CreateAndCondition(nameCond, typeCond, &andCond)) && andCond) {
                        searchScope->FindFirst(TreeScope_Descendants, andCond, &found);
                        andCond->Release();
                    }
                    typeCond->Release();
                }
                VariantClear(&varType);
            }
            if (!found) {
                searchScope->FindFirst(TreeScope_Descendants, nameCond, &found);
            }
            nameCond->Release();
        }
        VariantClear(&varName);
    }

    // 3. Fallback to ClassName
    if (!found && !target.className.isEmpty()) {
        VARIANT varCls;
        VariantInit(&varCls);
        varCls.vt = VT_BSTR;
        varCls.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(target.className.utf16()));

        IUIAutomationCondition* cond = nullptr;
        if (SUCCEEDED(uia->CreatePropertyCondition(UIA_ClassNamePropertyId, varCls, &cond)) && cond) {
            searchScope->FindFirst(TreeScope_Descendants, cond, &found);
            cond->Release();
        }
        VariantClear(&varCls);
    }

    if (windowElem) {
        windowElem->Release();
    }
    if (root) {
        root->Release();
    }
    return found;
}

} // namespace
#endif

bool WinUiaBackend::isUiaAvailable()
{
#if MASIAUTO_HAS_UIA
    ScopedComInit com;
    if (!com.isOk()) {
        return false;
    }
    IUIAutomation* uia = createUiaInstance();
    if (!uia) {
        return false;
    }
    IUIAutomationElement* root = nullptr;
    const HRESULT hr = uia->GetRootElement(&root);
    if (root) {
        root->Release();
    }
    uia->Release();
    return SUCCEEDED(hr);
#else
    return false;
#endif
}

bool WinUiaBackend::isSupported() const
{
    return isUiaAvailable();
}

QJsonObject WindowSummary::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("hwnd")] = hwnd;
    obj[QStringLiteral("title")] = title;
    obj[QStringLiteral("className")] = className;
    obj[QStringLiteral("processId")] = static_cast<qint64>(processId);
    obj[QStringLiteral("isVisible")] = isVisible;
    return obj;
}

QJsonObject UiaElementSnapshot::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("target")] = target.toJson();
    obj[QStringLiteral("controlTypeName")] = controlTypeName;
    if (!value.isEmpty()) {
        obj[QStringLiteral("value")] = value;
    }
    QJsonObject rectObj;
    rectObj[QStringLiteral("x")] = boundingRect.x();
    rectObj[QStringLiteral("y")] = boundingRect.y();
    rectObj[QStringLiteral("width")] = boundingRect.width();
    rectObj[QStringLiteral("height")] = boundingRect.height();
    obj[QStringLiteral("boundingRect")] = rectObj;
    obj[QStringLiteral("isEnabled")] = isEnabled;
    obj[QStringLiteral("isOffscreen")] = isOffscreen;
    return obj;
}

QString WinUiaBackend::controlTypeToString(int controlTypeId)
{
#if MASIAUTO_HAS_UIA
    switch (controlTypeId) {
    case UIA_ButtonControlTypeId:      return QStringLiteral("Button");
    case UIA_CalendarControlTypeId:    return QStringLiteral("Calendar");
    case UIA_CheckBoxControlTypeId:    return QStringLiteral("CheckBox");
    case UIA_ComboBoxControlTypeId:    return QStringLiteral("ComboBox");
    case UIA_EditControlTypeId:        return QStringLiteral("Edit");
    case UIA_HyperlinkControlTypeId:   return QStringLiteral("Hyperlink");
    case UIA_ImageControlTypeId:       return QStringLiteral("Image");
    case UIA_ListItemControlTypeId:    return QStringLiteral("ListItem");
    case UIA_ListControlTypeId:        return QStringLiteral("List");
    case UIA_MenuControlTypeId:        return QStringLiteral("Menu");
    case UIA_MenuBarControlTypeId:     return QStringLiteral("MenuBar");
    case UIA_MenuItemControlTypeId:    return QStringLiteral("MenuItem");
    case UIA_ProgressBarControlTypeId: return QStringLiteral("ProgressBar");
    case UIA_RadioButtonControlTypeId: return QStringLiteral("RadioButton");
    case UIA_ScrollBarControlTypeId:   return QStringLiteral("ScrollBar");
    case UIA_SliderControlTypeId:      return QStringLiteral("Slider");
    case UIA_SpinnerControlTypeId:     return QStringLiteral("Spinner");
    case UIA_StatusBarControlTypeId:   return QStringLiteral("StatusBar");
    case UIA_TabControlTypeId:         return QStringLiteral("Tab");
    case UIA_TabItemControlTypeId:     return QStringLiteral("TabItem");
    case UIA_TextControlTypeId:        return QStringLiteral("Text");
    case UIA_ToolBarControlTypeId:     return QStringLiteral("ToolBar");
    case UIA_ToolTipControlTypeId:     return QStringLiteral("ToolTip");
    case UIA_TreeControlTypeId:        return QStringLiteral("Tree");
    case UIA_TreeItemControlTypeId:    return QStringLiteral("TreeItem");
    case UIA_CustomControlTypeId:      return QStringLiteral("Custom");
    case UIA_GroupControlTypeId:       return QStringLiteral("Group");
    case UIA_ThumbControlTypeId:       return QStringLiteral("Thumb");
    case UIA_DataGridControlTypeId:    return QStringLiteral("DataGrid");
    case UIA_DataItemControlTypeId:    return QStringLiteral("DataItem");
    case UIA_DocumentControlTypeId:    return QStringLiteral("Document");
    case UIA_SplitButtonControlTypeId: return QStringLiteral("SplitButton");
    case UIA_WindowControlTypeId:      return QStringLiteral("Window");
    case UIA_PaneControlTypeId:        return QStringLiteral("Pane");
    case UIA_HeaderControlTypeId:      return QStringLiteral("Header");
    case UIA_HeaderItemControlTypeId:  return QStringLiteral("HeaderItem");
    case UIA_TableControlTypeId:       return QStringLiteral("Table");
    case UIA_TitleBarControlTypeId:    return QStringLiteral("TitleBar");
    case UIA_SeparatorControlTypeId:   return QStringLiteral("Separator");
    default: break;
    }
#else
    Q_UNUSED(controlTypeId);
#endif
    return QStringLiteral("Unknown(%1)").arg(controlTypeId);
}

std::vector<WindowSummary> WinUiaBackend::listTopWindows(bool visibleOnly)
{
    std::vector<WindowSummary> result;
#ifdef _WIN32
    struct EnumCtx {
        std::vector<WindowSummary>* list;
        bool visibleOnly;
    } ctx{ &result, visibleOnly };

    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        auto* c = reinterpret_cast<EnumCtx*>(lParam);
        const bool vis = IsWindowVisible(hwnd) != FALSE;
        if (c->visibleOnly && !vis) {
            return TRUE;
        }
        wchar_t titleBuf[512] = {};
        const int len = GetWindowTextW(hwnd, titleBuf, 511);
        if (len <= 0) {
            return TRUE;
        }
        WindowSummary ws;
        ws.hwnd = reinterpret_cast<qint64>(hwnd);
        ws.title = QString::fromWCharArray(titleBuf, len);
        ws.isVisible = vis;
        wchar_t clsBuf[256] = {};
        if (GetClassNameW(hwnd, clsBuf, 255) > 0) {
            ws.className = QString::fromWCharArray(clsBuf);
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        ws.processId = static_cast<uint32_t>(pid);
        c->list->push_back(ws);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
#else
    Q_UNUSED(visibleOnly);
#endif
    return result;
}

std::vector<UiaElementSnapshot> WinUiaBackend::inspectWindowElements(const QString& windowTitleContains,
                                                                     qint64 hwnd,
                                                                     bool interactiveOnly,
                                                                     int maxElements)
{
    std::vector<UiaElementSnapshot> out;
#if MASIAUTO_HAS_UIA
    ScopedComInit com;
    if (!com.isOk()) {
        return out;
    }
    IUIAutomation* uia = createUiaInstance();
    if (!uia) {
        return out;
    }

    HWND targetHwnd = reinterpret_cast<HWND>(hwnd);
    if (!targetHwnd && !windowTitleContains.isEmpty()) {
        const auto windows = listTopWindows(true);
        for (const auto& w : windows) {
            if (w.title.contains(windowTitleContains, Qt::CaseInsensitive)) {
                targetHwnd = reinterpret_cast<HWND>(w.hwnd);
                break;
            }
        }
    }

    if (!targetHwnd || !IsWindow(targetHwnd)) {
        uia->Release();
        return out;
    }

    wchar_t winTitleBuf[512] = {};
    GetWindowTextW(targetHwnd, winTitleBuf, 511);
    const QString winTitle = QString::fromWCharArray(winTitleBuf);

    wchar_t winClsBuf[256] = {};
    GetClassNameW(targetHwnd, winClsBuf, 255);
    const QString winClass = QString::fromWCharArray(winClsBuf);

    IUIAutomationElement* winElem = nullptr;
    if (FAILED(uia->ElementFromHandle(targetHwnd, &winElem)) || !winElem) {
        uia->Release();
        return out;
    }

    IUIAutomationCacheRequest* cacheReq = nullptr;
    if (SUCCEEDED(uia->CreateCacheRequest(&cacheReq)) && cacheReq) {
        cacheReq->put_TreeScope(TreeScope_Element);
        cacheReq->AddProperty(UIA_NamePropertyId);
        cacheReq->AddProperty(UIA_AutomationIdPropertyId);
        cacheReq->AddProperty(UIA_ClassNamePropertyId);
        cacheReq->AddProperty(UIA_ControlTypePropertyId);
        cacheReq->AddProperty(UIA_BoundingRectanglePropertyId);
        cacheReq->AddProperty(UIA_IsEnabledPropertyId);
        cacheReq->AddProperty(UIA_IsOffscreenPropertyId);
        cacheReq->AddProperty(UIA_NativeWindowHandlePropertyId);
        cacheReq->AddProperty(UIA_ValueValuePropertyId);

        IUIAutomationCondition* cond = nullptr;
        if (interactiveOnly) {
            static const CONTROLTYPEID kInteractiveTypes[] = {
                UIA_ButtonControlTypeId,
                UIA_EditControlTypeId,
                UIA_ComboBoxControlTypeId,
                UIA_CheckBoxControlTypeId,
                UIA_RadioButtonControlTypeId,
                UIA_ListItemControlTypeId,
                UIA_MenuItemControlTypeId,
                UIA_TabItemControlTypeId,
                UIA_DataItemControlTypeId,
                UIA_HyperlinkControlTypeId,
                UIA_SliderControlTypeId,
                UIA_SpinnerControlTypeId,
                UIA_TreeItemControlTypeId,
                UIA_SplitButtonControlTypeId,
                UIA_DocumentControlTypeId
            };
            for (CONTROLTYPEID ct : kInteractiveTypes) {
                VARIANT v;
                VariantInit(&v);
                v.vt = VT_I4;
                v.lVal = static_cast<LONG>(ct);
                IUIAutomationCondition* c = nullptr;
                if (SUCCEEDED(uia->CreatePropertyCondition(UIA_ControlTypePropertyId, v, &c)) && c) {
                    if (!cond) {
                        cond = c;
                    } else {
                        IUIAutomationCondition* combined = nullptr;
                        if (SUCCEEDED(uia->CreateOrCondition(cond, c, &combined)) && combined) {
                            cond->Release();
                            c->Release();
                            cond = combined;
                        } else {
                            c->Release();
                        }
                    }
                }
                VariantClear(&v);
            }
        }
        if (!cond) {
            uia->CreateTrueCondition(&cond);
        }

        if (cond) {
            IUIAutomationElementArray* elemArray = nullptr;
            if (SUCCEEDED(winElem->FindAllBuildCache(TreeScope_Descendants, cond, cacheReq, &elemArray)) && elemArray) {
                int length = 0;
                elemArray->get_Length(&length);
                const int cap = (maxElements > 0) ? std::min(length, maxElements) : length;
                out.reserve(static_cast<size_t>(cap));

                for (int i = 0; i < cap; ++i) {
                    IUIAutomationElement* el = nullptr;
                    if (FAILED(elemArray->GetElement(i, &el)) || !el) {
                        continue;
                    }

                    UiaElementSnapshot snap;
                    snap.target.windowTitle = winTitle;
                    snap.target.windowClass = winClass;
                    snap.target.nativeWindowHandle = reinterpret_cast<qint64>(targetHwnd);

                    BSTR bstr = nullptr;
                    if (SUCCEEDED(el->get_CachedName(&bstr)) && bstr) {
                        snap.target.elementName = bstrToQString(bstr);
                        SysFreeString(bstr);
                        bstr = nullptr;
                    }
                    if (SUCCEEDED(el->get_CachedAutomationId(&bstr)) && bstr) {
                        snap.target.automationId = bstrToQString(bstr);
                        SysFreeString(bstr);
                        bstr = nullptr;
                    }
                    if (SUCCEEDED(el->get_CachedClassName(&bstr)) && bstr) {
                        snap.target.className = bstrToQString(bstr);
                        SysFreeString(bstr);
                        bstr = nullptr;
                    }

                    CONTROLTYPEID ct = 0;
                    if (SUCCEEDED(el->get_CachedControlType(&ct))) {
                        snap.target.controlType = static_cast<int>(ct);
                        snap.controlTypeName = controlTypeToString(static_cast<int>(ct));
                    }

                    UIA_HWND elHwnd = nullptr;
                    if (SUCCEEDED(el->get_CachedNativeWindowHandle(&elHwnd)) && elHwnd) {
                        snap.target.nativeWindowHandle = reinterpret_cast<qint64>(elHwnd);
                    }

                    RECT rc{};
                    if (SUCCEEDED(el->get_CachedBoundingRectangle(&rc))) {
                        snap.boundingRect = QRect(static_cast<int>(rc.left),
                                                  static_cast<int>(rc.top),
                                                  static_cast<int>(rc.right - rc.left),
                                                  static_cast<int>(rc.bottom - rc.top));
                    }

                    BOOL enabled = TRUE;
                    if (SUCCEEDED(el->get_CachedIsEnabled(&enabled))) {
                        snap.isEnabled = (enabled != FALSE);
                    }
                    BOOL offscreen = FALSE;
                    if (SUCCEEDED(el->get_CachedIsOffscreen(&offscreen))) {
                        snap.isOffscreen = (offscreen != FALSE);
                    }

                    VARIANT valVar;
                    VariantInit(&valVar);
                    if (SUCCEEDED(el->GetCachedPropertyValue(UIA_ValueValuePropertyId, &valVar)) &&
                        valVar.vt == VT_BSTR && valVar.bstrVal) {
                        snap.value = bstrToQString(valVar.bstrVal);
                    }
                    VariantClear(&valVar);

                    el->Release();

                    if (snap.target.isValid()) {
                        out.push_back(std::move(snap));
                    }
                }
                elemArray->Release();
            }
            cond->Release();
        }
        cacheReq->Release();
    }

    winElem->Release();
    uia->Release();
#else
    Q_UNUSED(windowTitleContains);
    Q_UNUSED(hwnd);
    Q_UNUSED(interactiveOnly);
    Q_UNUSED(maxElements);
#endif
    return out;
}

QJsonArray WinUiaBackend::inspectWindowElementsJson(const QString& windowTitleContains,
                                                     qint64 hwnd,
                                                     bool interactiveOnly,
                                                     int maxElements)
{
    QJsonArray arr;
    const auto elements = inspectWindowElements(windowTitleContains, hwnd, interactiveOnly, maxElements);
    for (const auto& el : elements) {
        arr.append(el.toJson());
    }
    return arr;
}

UiaTargetInfo WinUiaBackend::inspectPoint(int x, int y)
{
    UiaTargetInfo info;
#if MASIAUTO_HAS_UIA
    ScopedComInit com;
    if (!com.isOk()) {
        return info;
    }
    IUIAutomation* uia = createUiaInstance();
    if (!uia) {
        return info;
    }

    POINT pt{ x, y };
    IUIAutomationElement* elem = nullptr;
    if (SUCCEEDED(uia->ElementFromPoint(pt, &elem)) && elem) {
        BSTR bstr = nullptr;
        if (SUCCEEDED(elem->get_CurrentName(&bstr)) && bstr) {
            info.elementName = bstrToQString(bstr);
            SysFreeString(bstr);
            bstr = nullptr;
        }
        if (SUCCEEDED(elem->get_CurrentAutomationId(&bstr)) && bstr) {
            info.automationId = bstrToQString(bstr);
            SysFreeString(bstr);
            bstr = nullptr;
        }
        if (SUCCEEDED(elem->get_CurrentClassName(&bstr)) && bstr) {
            info.className = bstrToQString(bstr);
            SysFreeString(bstr);
            bstr = nullptr;
        }
        CONTROLTYPEID ctrlType = 0;
        if (SUCCEEDED(elem->get_CurrentControlType(&ctrlType))) {
            info.controlType = static_cast<int>(ctrlType);
        }
        UIA_HWND hwnd = nullptr;
        if (SUCCEEDED(elem->get_CurrentNativeWindowHandle(&hwnd)) && hwnd) {
            info.nativeWindowHandle = reinterpret_cast<qint64>(hwnd);
        }
        elem->Release();
    }

    // Also inspect top-level window at (x, y)
    HWND rootHwnd = WindowFromPoint(pt);
    if (rootHwnd) {
        rootHwnd = GetAncestor(rootHwnd, GA_ROOT);
        if (rootHwnd) {
            if (info.nativeWindowHandle == 0) {
                info.nativeWindowHandle = reinterpret_cast<qint64>(rootHwnd);
            }
            wchar_t titleBuf[256] = {};
            if (GetWindowTextW(rootHwnd, titleBuf, 255) > 0) {
                info.windowTitle = QString::fromWCharArray(titleBuf);
            }
            wchar_t clsBuf[256] = {};
            if (GetClassNameW(rootHwnd, clsBuf, 255) > 0) {
                info.windowClass = QString::fromWCharArray(clsBuf);
            }
        }
    }

    uia->Release();
#else
    Q_UNUSED(x);
    Q_UNUSED(y);
#endif
    return info;
}

bool WinUiaBackend::waitForTarget(const UiaTargetInfo& target, int timeoutMs, const volatile bool* stopFlag)
{
#if MASIAUTO_HAS_UIA
    if (!target.isValid()) {
        return false;
    }
    ScopedComInit com;
    if (!com.isOk()) {
        return false;
    }
    IUIAutomation* uia = createUiaInstance();
    if (!uia) {
        return false;
    }

    QElapsedTimer timer;
    timer.start();
    const int maxWait = std::max(0, timeoutMs);

    bool found = false;
    while (true) {
        if (stopFlag && *stopFlag) {
            break;
        }
        IUIAutomationElement* elem = findTargetElement(uia, target);
        if (elem) {
            BOOL isEnabled = TRUE;
            elem->get_CurrentIsEnabled(&isEnabled);
            elem->Release();
            if (isEnabled) {
                found = true;
                break;
            }
        }
        if (timer.elapsed() >= maxWait) {
            break;
        }
        QThread::msleep(100);
    }

    uia->Release();
    return found;
#else
    Q_UNUSED(target);
    Q_UNUSED(timeoutMs);
    Q_UNUSED(stopFlag);
    return false;
#endif
}

bool WinUiaBackend::getElementCenter(const UiaTargetInfo& target, QPoint& outCenter, bool bringWindowToFront)
{
#if MASIAUTO_HAS_UIA
    if (!target.isValid()) {
        return false;
    }
    ScopedComInit com;
    if (!com.isOk()) {
        return false;
    }
    IUIAutomation* uia = createUiaInstance();
    if (!uia) {
        return false;
    }

    bool ok = false;
    if (bringWindowToFront && target.nativeWindowHandle != 0) {
        HWND hwnd = reinterpret_cast<HWND>(target.nativeWindowHandle);
        if (IsWindow(hwnd)) {
            HWND root = GetAncestor(hwnd, GA_ROOT);
            if (!root) {
                root = hwnd;
            }
            if (IsIconic(root)) {
                ShowWindow(root, SW_RESTORE);
            }
            SetForegroundWindow(root);
            QThread::msleep(60);
        }
    }

    // Do not return the bounding box center of an unnamed container HWND;
    // let the caller fall back to exact recorded coordinates instead.
    if (!target.automationId.isEmpty() || !target.elementName.isEmpty()) {
        IUIAutomationElement* elem = findTargetElement(uia, target);
        if (elem) {
            RECT rect{};
            if (SUCCEEDED(elem->get_CurrentBoundingRectangle(&rect)) &&
                rect.right > rect.left && rect.bottom > rect.top) {
                outCenter = QPoint(static_cast<int>((rect.left + rect.right) / 2),
                                   static_cast<int>((rect.top + rect.bottom) / 2));
                ok = true;
            }
            elem->Release();
        }
    }

    uia->Release();
    return ok;
#else
    Q_UNUSED(target);
    Q_UNUSED(outCenter);
    Q_UNUSED(bringWindowToFront);
    return false;
#endif
}

bool WinUiaBackend::focusTarget(const UiaTargetInfo& target, bool bringWindowToFront)
{
#if MASIAUTO_HAS_UIA
    if (!target.isValid()) {
        return false;
    }
    ScopedComInit com;
    if (!com.isOk()) {
        return false;
    }
    IUIAutomation* uia = createUiaInstance();
    if (!uia) {
        return false;
    }

    if (bringWindowToFront && target.nativeWindowHandle != 0) {
        HWND hwnd = reinterpret_cast<HWND>(target.nativeWindowHandle);
        if (IsWindow(hwnd)) {
            HWND root = GetAncestor(hwnd, GA_ROOT);
            if (!root) {
                root = hwnd;
            }
            if (IsIconic(root)) {
                ShowWindow(root, SW_RESTORE);
            }
            SetForegroundWindow(root);
            QThread::msleep(50);
        }
    }

    bool ok = false;
    IUIAutomationElement* elem = findTargetElement(uia, target);
    if (elem) {
        ok = SUCCEEDED(elem->SetFocus());
        elem->Release();
    }
    uia->Release();
    return ok;
#else
    Q_UNUSED(target);
    Q_UNUSED(bringWindowToFront);
    return false;
#endif
}

bool WinUiaBackend::invokeTarget(const UiaTargetInfo& target, int clickCount)
{
#if MASIAUTO_HAS_UIA
    m_lastTarget = target;
    const int clicks = std::max(1, clickCount);
    ScopedComInit com;
    if (!com.isOk()) {
        return false;
    }
    IUIAutomation* uia = createUiaInstance();
    if (!uia) {
        return false;
    }

    bool ok = false;
    IUIAutomationElement* elem = findTargetElement(uia, target);
    if (elem) {
        for (int c = 0; c < clicks; ++c) {
            bool stepOk = false;

            IUIAutomationInvokePattern* invokePattern = nullptr;
            if (SUCCEEDED(elem->GetCurrentPatternAs(UIA_InvokePatternId,
                                                    kIidIuiAutomationInvokePattern,
                                                    reinterpret_cast<void**>(&invokePattern))) &&
                invokePattern) {
                stepOk = SUCCEEDED(invokePattern->Invoke());
                invokePattern->Release();
            }

            if (!stepOk) {
                IUIAutomationSelectionItemPattern* selPattern = nullptr;
                if (SUCCEEDED(elem->GetCurrentPatternAs(UIA_SelectionItemPatternId,
                                                        kIidIuiAutomationSelectionItemPattern,
                                                        reinterpret_cast<void**>(&selPattern))) &&
                    selPattern) {
                    stepOk = SUCCEEDED(selPattern->Select());
                    selPattern->Release();
                }
            }

            if (!stepOk) {
                IUIAutomationTogglePattern* togglePattern = nullptr;
                if (SUCCEEDED(elem->GetCurrentPatternAs(UIA_TogglePatternId,
                                                        kIidIuiAutomationTogglePattern,
                                                        reinterpret_cast<void**>(&togglePattern))) &&
                    togglePattern) {
                    stepOk = SUCCEEDED(togglePattern->Toggle());
                    togglePattern->Release();
                }
            }

            if (!stepOk) {
                IUIAutomationExpandCollapsePattern* expPattern = nullptr;
                if (SUCCEEDED(elem->GetCurrentPatternAs(UIA_ExpandCollapsePatternId,
                                                        kIidIuiAutomationExpandCollapsePattern,
                                                        reinterpret_cast<void**>(&expPattern))) &&
                    expPattern) {
                    ExpandCollapseState st = ExpandCollapseState_Collapsed;
                    expPattern->get_CurrentExpandCollapseState(&st);
                    stepOk = SUCCEEDED(st == ExpandCollapseState_Expanded ? expPattern->Collapse() : expPattern->Expand());
                    expPattern->Release();
                }
            }

            if (!stepOk) {
                break;
            }
            ok = true;
            if (c + 1 < clicks) {
                QThread::msleep(40);
            }
        }

        // Fallback: background window message click(s) if element has an HWND
        if (!ok && target.nativeWindowHandle != 0) {
            HWND hwnd = reinterpret_cast<HWND>(target.nativeWindowHandle);
            if (IsWindow(hwnd)) {
                POINT clickScreenPt{};
                bool hasScreenPt = false;
                if (!m_virtualCursor.isNull()) {
                    clickScreenPt = POINT{ m_virtualCursor.x(), m_virtualCursor.y() };
                    hasScreenPt = true;
                } else {
                    RECT rc{};
                    if (SUCCEEDED(elem->get_CurrentBoundingRectangle(&rc)) &&
                        rc.right > rc.left && rc.bottom > rc.top) {
                        clickScreenPt = POINT{ (rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2 };
                        hasScreenPt = true;
                    }
                }

                if (hasScreenPt) {
                    POINT clientPt = clickScreenPt;
                    ScreenToClient(hwnd, &clientPt);
                    const LPARAM lParam = MAKELPARAM(clientPt.x, clientPt.y);
                    if (clicks == 2) {
                        PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lParam);
                        PostMessageW(hwnd, WM_LBUTTONUP, 0, lParam);
                        PostMessageW(hwnd, WM_LBUTTONDBLCLK, MK_LBUTTON, lParam);
                        PostMessageW(hwnd, WM_LBUTTONUP, 0, lParam);
                    } else {
                        for (int c = 0; c < clicks; ++c) {
                            PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lParam);
                            PostMessageW(hwnd, WM_LBUTTONUP, 0, lParam);
                            if (c + 1 < clicks) {
                                QThread::msleep(40);
                            }
                        }
                    }
                } else {
                    for (int c = 0; c < clicks; ++c) {
                        PostMessageW(hwnd, BM_CLICK, 0, 0);
                        if (c + 1 < clicks) {
                            QThread::msleep(40);
                        }
                    }
                }
                ok = true;
            }
        }

        elem->Release();
    }

    uia->Release();
    return ok;
#else
    Q_UNUSED(target);
    Q_UNUSED(clickCount);
    return false;
#endif
}

bool WinUiaBackend::setTargetText(const UiaTargetInfo& target, const QString& text, bool allowHwndFallback)
{
#if MASIAUTO_HAS_UIA
    m_lastTarget = target;
    ScopedComInit com;
    if (!com.isOk()) {
        return false;
    }
    IUIAutomation* uia = createUiaInstance();
    if (!uia) {
        return false;
    }

    bool ok = false;
    HWND fallbackHwnd = nullptr;
    if (target.nativeWindowHandle != 0) {
        HWND h = reinterpret_cast<HWND>(target.nativeWindowHandle);
        if (IsWindow(h)) {
            fallbackHwnd = h;
        }
    }

    IUIAutomationElement* elem = findTargetElement(uia, target);
    if (elem) {
        IUIAutomationValuePattern* valuePattern = nullptr;
        if (SUCCEEDED(elem->GetCurrentPatternAs(UIA_ValuePatternId,
                                                kIidIuiAutomationValuePattern,
                                                reinterpret_cast<void**>(&valuePattern))) &&
            valuePattern) {
            BSTR bstr = SysAllocString(reinterpret_cast<const wchar_t*>(text.utf16()));
            ok = SUCCEEDED(valuePattern->SetValue(bstr));
            SysFreeString(bstr);
            valuePattern->Release();
        }

        if (!ok && allowHwndFallback) {
            elem->SetFocus();
        }

        UIA_HWND elemHwnd = nullptr;
        if (SUCCEEDED(elem->get_CurrentNativeWindowHandle(&elemHwnd)) && elemHwnd) {
            HWND h = reinterpret_cast<HWND>(elemHwnd);
            if (IsWindow(h)) {
                fallbackHwnd = h;
            }
        }
        elem->Release();
    }

    // Fallback: background WM_CHAR stream to target HWND (resolve child Edit/RichEditD2DPT for Win11 Notepad)
    if (!ok && allowHwndFallback && fallbackHwnd && IsWindow(fallbackHwnd)) {
        HWND editHwnd = fallbackHwnd;
        EnumChildWindows(fallbackHwnd, [](HWND child, LPARAM lParam) -> BOOL {
            wchar_t cls[128] = {};
            if (GetClassNameW(child, cls, 127) > 0) {
                const QString clsStr = QString::fromWCharArray(cls);
                if (clsStr.contains(QStringLiteral("RichEdit"), Qt::CaseInsensitive) ||
                    clsStr.contains(QStringLiteral("Edit"), Qt::CaseInsensitive)) {
                    *reinterpret_cast<HWND*>(lParam) = child;
                    return FALSE;
                }
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&editHwnd));

        const ushort* utf16 = text.utf16();
        bool postedAll = true;
        for (int i = 0; i < text.length(); ++i) {
            if (!PostMessageW(editHwnd, WM_CHAR, static_cast<WPARAM>(utf16[i]), 1)) {
                postedAll = false;
                break;
            }
        }
        ok = postedAll && !text.isEmpty();
    }

    uia->Release();
    return ok;
#else
    Q_UNUSED(target);
    Q_UNUSED(text);
    Q_UNUSED(allowHwndFallback);
    return false;
#endif
}

bool WinUiaBackend::sendTargetKey(const UiaTargetInfo& target, KeyCode key)
{
#ifdef _WIN32
    if (target.nativeWindowHandle == 0) {
        return false;
    }
    HWND hwnd = reinterpret_cast<HWND>(target.nativeWindowHandle);
    if (!IsWindow(hwnd)) {
        return false;
    }
    const WPARAM vk = static_cast<WPARAM>(WinDesktopBackend::toWinVirtualKey(key));
    if (vk == 0) {
        return false;
    }
    const BOOL downOk = PostMessageW(hwnd, WM_KEYDOWN, vk, 0);
    const BOOL upOk = PostMessageW(hwnd, WM_KEYUP, vk, 0);
    return downOk && upOk;
#else
    Q_UNUSED(target);
    Q_UNUSED(key);
    return false;
#endif
}

QPoint WinUiaBackend::cursorPosition() const
{
    return m_virtualCursor;
}

bool WinUiaBackend::moveMouse(int x, int y)
{
    m_virtualCursor = QPoint(x, y);
    m_lastTarget = inspectPoint(x, y);
    return true;
}

bool WinUiaBackend::clickMouse(MouseButton button, bool doubleClick)
{
    Q_UNUSED(button);
    return m_lastTarget.isValid() ? invokeTarget(m_lastTarget, doubleClick ? 2 : 1) : false;
}

bool WinUiaBackend::mouseDown(MouseButton button)
{
    Q_UNUSED(button);
    return true;
}

bool WinUiaBackend::mouseUp(MouseButton button)
{
    Q_UNUSED(button);
    return m_lastTarget.isValid() ? invokeTarget(m_lastTarget) : false;
}

bool WinUiaBackend::scrollMouse(int deltaY, int deltaX)
{
    Q_UNUSED(deltaY);
    Q_UNUSED(deltaX);
    return false;
}

bool WinUiaBackend::sendKey(KeyCode key, bool pressed)
{
    Q_UNUSED(key);
    Q_UNUSED(pressed);
    return false;
}

bool WinUiaBackend::tapKey(KeyCode key)
{
    Q_UNUSED(key);
    return false;
}

bool WinUiaBackend::sendShortcut(const std::vector<KeyCode>& keys)
{
    Q_UNUSED(keys);
    return false;
}

bool WinUiaBackend::typeText(const QString& text)
{
    return m_lastTarget.isValid() ? setTargetText(m_lastTarget, text) : false;
}

bool WinUiaBackend::pasteText(const QString& text)
{
    return typeText(text);
}

} // namespace masiauto
