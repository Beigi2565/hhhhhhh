#include "masiauto/platform/com_automator.hpp"

#include <QElapsedTimer>
#include <QJsonValue>
#include <QMetaType>
#include <QThread>
#include <map>
#include <vector>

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
#endif

namespace masiauto {

namespace {

#ifdef _WIN32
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

VARIANT qVariantToCom(const QVariant& qv)
{
    VARIANT v;
    VariantInit(&v);
    if (!qv.isValid() || qv.isNull()) {
        return v;
    }
    switch (qv.userType()) {
    case QMetaType::Bool:
        v.vt = VT_BOOL;
        v.boolVal = qv.toBool() ? VARIANT_TRUE : VARIANT_FALSE;
        return v;
    case QMetaType::Int:
    case QMetaType::UInt:
        v.vt = VT_I4;
        v.lVal = qv.toInt();
        return v;
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double:
        v.vt = VT_R8;
        v.dblVal = qv.toDouble();
        return v;
    default:
        v.vt = VT_BSTR;
        v.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(qv.toString().utf16()));
        return v;
    }
}

QVariant comToQVariant(const VARIANT& v)
{
    switch (v.vt) {
    case VT_EMPTY:
    case VT_NULL:
        return QVariant();
    case VT_BSTR:
        return v.bstrVal
            ? QVariant(QString::fromWCharArray(v.bstrVal, static_cast<int>(SysStringLen(v.bstrVal))))
            : QVariant(QString());
    case VT_I2:
        return QVariant(static_cast<int>(v.iVal));
    case VT_I4:
        return QVariant(static_cast<int>(v.lVal));
    case VT_R4:
        return QVariant(static_cast<double>(v.fltVal));
    case VT_R8:
        return QVariant(v.dblVal);
    case VT_BOOL:
        return QVariant(v.boolVal != VARIANT_FALSE);
    case VT_CY: {
        double d = 0.0;
        VarR8FromCy(v.cyVal, &d);
        return QVariant(d);
    }
    case VT_DATE: {
        BSTR bstr = nullptr;
        if (SUCCEEDED(VarBstrFromDate(v.date, LOCALE_USER_DEFAULT, 0, &bstr)) && bstr) {
            QString s = QString::fromWCharArray(bstr, static_cast<int>(SysStringLen(bstr)));
            SysFreeString(bstr);
            return QVariant(s);
        }
        return QVariant(v.date);
    }
    default: {
        if ((v.vt & VT_ARRAY) && v.parray) {
            SAFEARRAY* psa = v.parray;
            const UINT dims = SafeArrayGetDim(psa);
            if (dims == 1) {
                LONG lb = 0, ub = -1;
                if (SUCCEEDED(SafeArrayGetLBound(psa, 1, &lb)) &&
                    SUCCEEDED(SafeArrayGetUBound(psa, 1, &ub))) {
                    QVariantList list;
                    for (LONG i = lb; i <= ub; ++i) {
                        VARIANT elem;
                        VariantInit(&elem);
                        VARTYPE vtElem = VT_EMPTY;
                        if (SUCCEEDED(SafeArrayGetVartype(psa, &vtElem)) && vtElem == VT_VARIANT) {
                            if (SUCCEEDED(SafeArrayGetElement(psa, &i, &elem))) {
                                list.append(comToQVariant(elem));
                                VariantClear(&elem);
                            }
                        } else if (vtElem == VT_R8) {
                            double d = 0.0;
                            if (SUCCEEDED(SafeArrayGetElement(psa, &i, &d))) list.append(d);
                        } else if (vtElem == VT_I4) {
                            LONG val = 0;
                            if (SUCCEEDED(SafeArrayGetElement(psa, &i, &val))) list.append(static_cast<int>(val));
                        } else if (vtElem == VT_BSTR) {
                            BSTR b = nullptr;
                            if (SUCCEEDED(SafeArrayGetElement(psa, &i, &b)) && b) {
                                list.append(QString::fromWCharArray(b, static_cast<int>(SysStringLen(b))));
                                SysFreeString(b);
                            }
                        }
                    }
                    return list;
                }
            }
        }
        VARIANT tmp;
        VariantInit(&tmp);
        if (SUCCEEDED(VariantChangeType(&tmp, const_cast<VARIANT*>(&v), 0, VT_BSTR)) && tmp.bstrVal) {
            QString s = QString::fromWCharArray(tmp.bstrVal, static_cast<int>(SysStringLen(tmp.bstrVal)));
            VariantClear(&tmp);
            return QVariant(s);
        }
        VariantClear(&tmp);
        return QVariant();
    }
    }
}

HRESULT invokeDispatch(IDispatch* disp,
                       WORD autoType,
                       VARIANT* pvResult,
                       const QString& name,
                       const QVariantList& args,
                       QString* outError)
{
    if (!disp || name.isEmpty()) {
        if (outError) *outError = QStringLiteral("Invalid COM IDispatch or member name.");
        return E_POINTER;
    }

    std::vector<wchar_t> nameBuf(static_cast<size_t>(name.length()) + 1, 0);
    name.toWCharArray(nameBuf.data());
    LPOLESTR szName = nameBuf.data();

    DISPID dispID = 0;
    HRESULT hr = disp->GetIDsOfNames(IID_NULL, &szName, 1, LOCALE_USER_DEFAULT, &dispID);
    if (FAILED(hr)) {
        if (outError) {
            *outError = QStringLiteral("COM member '%1' not found (HRESULT 0x%2)")
                            .arg(name)
                            .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
        }
        return hr;
    }

    // IDispatch expects arguments in reverse order
    std::vector<VARIANT> comArgs(static_cast<size_t>(args.size()));
    for (int i = 0; i < args.size(); ++i) {
        comArgs[static_cast<size_t>(args.size() - 1 - i)] = qVariantToCom(args[i]);
    }

    DISPPARAMS dp{};
    dp.cArgs = static_cast<UINT>(comArgs.size());
    dp.rgvarg = comArgs.empty() ? nullptr : comArgs.data();

    DISPID dispidNamed = DISPID_PROPERTYPUT;
    if (autoType & DISPATCH_PROPERTYPUT) {
        dp.cNamedArgs = 1;
        dp.rgdispidNamedArgs = &dispidNamed;
    }

    if (pvResult) {
        VariantInit(pvResult);
    }

    hr = disp->Invoke(dispID, IID_NULL, LOCALE_SYSTEM_DEFAULT, autoType, &dp, pvResult, nullptr, nullptr);

    for (VARIANT& v : comArgs) {
        VariantClear(&v);
    }

    if (FAILED(hr) && outError) {
        *outError = QStringLiteral("COM Invoke('%1') failed (HRESULT 0x%2)")
                        .arg(name)
                        .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
    }
    return hr;
}
#endif

} // namespace

// -------------------------------------------------------------------------
// ComObject
// -------------------------------------------------------------------------

ComObject::ComObject(void* dispatchPtr, bool addRef)
    : m_disp(dispatchPtr)
{
#ifdef _WIN32
    if (m_disp && addRef) {
        static_cast<IDispatch*>(m_disp)->AddRef();
    }
#else
    Q_UNUSED(addRef);
#endif
}

ComObject::~ComObject()
{
    reset();
}

ComObject::ComObject(ComObject&& other) noexcept
    : m_disp(other.m_disp)
    , m_lastError(std::move(other.m_lastError))
{
    other.m_disp = nullptr;
}

ComObject& ComObject::operator=(ComObject&& other) noexcept
{
    if (this != &other) {
        reset();
        m_disp = other.m_disp;
        m_lastError = std::move(other.m_lastError);
        other.m_disp = nullptr;
    }
    return *this;
}

void ComObject::reset()
{
#ifdef _WIN32
    if (m_disp) {
        ScopedComInit com;
        static_cast<IDispatch*>(m_disp)->Release();
        m_disp = nullptr;
    }
#else
    m_disp = nullptr;
#endif
}

QVariant ComObject::getProperty(const QString& name, const QVariantList& args) const
{
#ifdef _WIN32
    if (!m_disp) return QVariant();
    ScopedComInit com;
    VARIANT res;
    VariantInit(&res);
    QVariant out;
    if (SUCCEEDED(invokeDispatch(static_cast<IDispatch*>(m_disp),
                                 DISPATCH_PROPERTYGET | DISPATCH_METHOD,
                                 &res,
                                 name,
                                 args,
                                 &m_lastError))) {
        out = comToQVariant(res);
        VariantClear(&res);
    }
    return out;
#else
    Q_UNUSED(name);
    Q_UNUSED(args);
    return QVariant();
#endif
}

bool ComObject::setProperty(const QString& name, const QVariant& value)
{
#ifdef _WIN32
    if (!m_disp) return false;
    ScopedComInit com;
    return SUCCEEDED(invokeDispatch(static_cast<IDispatch*>(m_disp),
                                    DISPATCH_PROPERTYPUT,
                                    nullptr,
                                    name,
                                    { value },
                                    &m_lastError));
#else
    Q_UNUSED(name);
    Q_UNUSED(value);
    return false;
#endif
}

ComObject ComObject::getObjectProperty(const QString& name, const QVariantList& args) const
{
#ifdef _WIN32
    if (!m_disp) return ComObject();
    ScopedComInit com;
    VARIANT res;
    VariantInit(&res);
    if (SUCCEEDED(invokeDispatch(static_cast<IDispatch*>(m_disp),
                                 DISPATCH_PROPERTYGET | DISPATCH_METHOD,
                                 &res,
                                 name,
                                 args,
                                 &m_lastError))) {
        if (res.vt == VT_DISPATCH && res.pdispVal) {
            return ComObject(res.pdispVal, false); // transfers ownership
        }
        VariantClear(&res);
    }
    return ComObject();
#else
    Q_UNUSED(name);
    Q_UNUSED(args);
    return ComObject();
#endif
}

QVariant ComObject::callMethod(const QString& name, const QVariantList& args)
{
#ifdef _WIN32
    if (!m_disp) return QVariant();
    ScopedComInit com;
    VARIANT res;
    VariantInit(&res);
    QVariant out;
    if (SUCCEEDED(invokeDispatch(static_cast<IDispatch*>(m_disp),
                                 DISPATCH_METHOD,
                                 &res,
                                 name,
                                 args,
                                 &m_lastError))) {
        out = comToQVariant(res);
        VariantClear(&res);
    }
    return out;
#else
    Q_UNUSED(name);
    Q_UNUSED(args);
    return QVariant();
#endif
}

ComObject ComObject::callObjectMethod(const QString& name, const QVariantList& args)
{
#ifdef _WIN32
    if (!m_disp) return ComObject();
    ScopedComInit com;
    VARIANT res;
    VariantInit(&res);
    if (SUCCEEDED(invokeDispatch(static_cast<IDispatch*>(m_disp),
                                 DISPATCH_METHOD,
                                 &res,
                                 name,
                                 args,
                                 &m_lastError))) {
        if (res.vt == VT_DISPATCH && res.pdispVal) {
            return ComObject(res.pdispVal, false);
        }
        VariantClear(&res);
    }
    return ComObject();
#else
    Q_UNUSED(name);
    Q_UNUSED(args);
    return ComObject();
#endif
}

// -------------------------------------------------------------------------
// ComAutomator
// -------------------------------------------------------------------------

ComAutomator::~ComAutomator()
{
    close(true);
}

bool ComAutomator::isProgIdAvailable(const QString& progId)
{
#ifdef _WIN32
    ScopedComInit com;
    if (!com.isOk()) return false;
    std::vector<wchar_t> buf(static_cast<size_t>(progId.length()) + 1, 0);
    progId.toWCharArray(buf.data());
    CLSID clsid{};
    return SUCCEEDED(CLSIDFromProgID(buf.data(), &clsid));
#else
    Q_UNUSED(progId);
    return false;
#endif
}

bool ComAutomator::attachRunning(const QString& progId)
{
    close(false);
    return attachRunningInternal(progId);
}

bool ComAutomator::attachRunningInternal(const QString& progId)
{
#ifdef _WIN32
    m_lastError.clear();
    ScopedComInit com;
    if (!com.isOk()) {
        m_lastError = QStringLiteral("COM initialization failed.");
        return false;
    }

    std::vector<wchar_t> buf(static_cast<size_t>(progId.length()) + 1, 0);
    progId.toWCharArray(buf.data());
    CLSID clsid{};
    if (FAILED(CLSIDFromProgID(buf.data(), &clsid))) {
        m_lastError = QStringLiteral("ProgID '%1' not registered.").arg(progId);
        return false;
    }

    IUnknown* unk = nullptr;
    if (FAILED(GetActiveObject(clsid, nullptr, &unk)) || !unk) {
        m_lastError = QStringLiteral("No running COM instance for '%1'.").arg(progId);
        return false;
    }

    IDispatch* disp = nullptr;
    const HRESULT hr = unk->QueryInterface(IID_IDispatch, reinterpret_cast<void**>(&disp));
    unk->Release();
    if (FAILED(hr) || !disp) {
        m_lastError = QStringLiteral("Failed to query IDispatch for '%1'.").arg(progId);
        return false;
    }

    m_root = ComObject(disp, false);
    m_ownedByUs = false;
    m_progId = progId;
    return true;
#else
    Q_UNUSED(progId);
    m_lastError = QStringLiteral("COM automation is Windows-only.");
    return false;
#endif
}

bool ComAutomator::createInstance(const QString& progId, bool visible)
{
#ifdef _WIN32
    close(false);
    m_lastError.clear();
    ScopedComInit com;
    if (!com.isOk()) {
        m_lastError = QStringLiteral("COM initialization failed.");
        return false;
    }

    std::vector<wchar_t> buf(static_cast<size_t>(progId.length()) + 1, 0);
    progId.toWCharArray(buf.data());
    CLSID clsid{};
    if (FAILED(CLSIDFromProgID(buf.data(), &clsid))) {
        m_lastError = QStringLiteral("ProgID '%1' not registered.").arg(progId);
        return false;
    }

    IDispatch* disp = nullptr;
    const HRESULT hr = CoCreateInstance(clsid, nullptr, CLSCTX_LOCAL_SERVER | CLSCTX_INPROC_SERVER,
                                        IID_IDispatch, reinterpret_cast<void**>(&disp));
    if (FAILED(hr) || !disp) {
        m_lastError = QStringLiteral("CoCreateInstance('%1') failed (0x%2).")
                          .arg(progId)
                          .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
        return false;
    }

    m_root = ComObject(disp, false);
    m_ownedByUs = true;
    m_progId = progId;

    // Best-effort visibility toggle (not all COM servers expose "Visible")
    m_root.setProperty(QStringLiteral("Visible"), visible);
    return true;
#else
    Q_UNUSED(progId);
    Q_UNUSED(visible);
    m_lastError = QStringLiteral("COM automation is Windows-only.");
    return false;
#endif
}

bool ComAutomator::launchAndAttach(const QString& exePath,
                                   const QStringList& args,
                                   const QString& progId,
                                   int timeoutMs,
                                   bool hideWindow)
{
#ifdef _WIN32
    close(false);
    m_lastError.clear();

    if (hideWindow) {
        m_process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* cpArgs) {
            cpArgs->flags |= CREATE_NO_WINDOW;
            if (cpArgs->startupInfo) {
                cpArgs->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
                cpArgs->startupInfo->wShowWindow = SW_HIDE;
            }
        });
    } else {
        m_process.setCreateProcessArgumentsModifier(nullptr);
    }

    m_process.start(exePath, args);
    if (!m_process.waitForStarted(5000)) {
        m_lastError = QStringLiteral("Failed to start '%1': %2").arg(exePath, m_process.errorString());
        return false;
    }

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (attachRunningInternal(progId)) {
            m_ownedByUs = true; // we launched the process
            return true;
        }
        if (m_process.state() == QProcess::NotRunning) {
            break;
        }
        QThread::msleep(200);
    }

    m_lastError = QStringLiteral("Process '%1' started, but COM ProgID '%2' did not register within %3 ms.")
                      .arg(exePath, progId)
                      .arg(timeoutMs);
    close(false);
    return false;
#else
    Q_UNUSED(exePath);
    Q_UNUSED(args);
    Q_UNUSED(progId);
    Q_UNUSED(timeoutMs);
    Q_UNUSED(hideWindow);
    m_lastError = QStringLiteral("COM automation is Windows-only.");
    return false;
#endif
}

namespace {

struct PathSegment {
    QString name;
    QVariantList args;
    bool hasArgs = false;
};

QVariant parseLiteralArg(const QString& raw)
{
    const QString s = raw.trimmed();
    if (s.isEmpty()) return QVariant();
    if ((s.startsWith(QLatin1Char('"')) && s.endsWith(QLatin1Char('"'))) ||
        (s.startsWith(QLatin1Char('\'')) && s.endsWith(QLatin1Char('\'')))) {
        return s.mid(1, s.length() - 2);
    }
    if (s.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) return true;
    if (s.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0) return false;
    bool okInt = false;
    const int iv = s.toInt(&okInt);
    if (okInt) return iv;
    bool okDbl = false;
    const double dv = s.toDouble(&okDbl);
    if (okDbl) return dv;
    return s;
}

std::vector<PathSegment> parseDottedPath(const QString& dottedPath)
{
    std::vector<PathSegment> segments;
    QString cur;
    bool inQuotes = false;
    QChar quoteChar;
    int parenDepth = 0;

    auto flush = [&]() {
        const QString trimmed = cur.trimmed();
        cur.clear();
        if (trimmed.isEmpty()) return;

        PathSegment seg;
        const int openIdx = trimmed.indexOf(QLatin1Char('('));
        if (openIdx > 0 && trimmed.endsWith(QLatin1Char(')'))) {
            seg.name = trimmed.left(openIdx).trimmed();
            seg.hasArgs = true;
            const QString inner = trimmed.mid(openIdx + 1, trimmed.length() - openIdx - 2).trimmed();
            if (!inner.isEmpty()) {
                QString argBuf;
                bool argQuotes = false;
                QChar argQuoteChar;
                for (int k = 0; k < inner.length(); ++k) {
                    const QChar ch = inner.at(k);
                    if (argQuotes) {
                        argBuf.append(ch);
                        if (ch == argQuoteChar) argQuotes = false;
                    } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                        argQuotes = true;
                        argQuoteChar = ch;
                        argBuf.append(ch);
                    } else if (ch == QLatin1Char(',')) {
                        seg.args.append(parseLiteralArg(argBuf));
                        argBuf.clear();
                    } else {
                        argBuf.append(ch);
                    }
                }
                if (!argBuf.trimmed().isEmpty()) {
                    seg.args.append(parseLiteralArg(argBuf));
                }
            }
        } else {
            seg.name = trimmed;
        }
        segments.push_back(std::move(seg));
    };

    for (int i = 0; i < dottedPath.length(); ++i) {
        const QChar ch = dottedPath.at(i);
        if (inQuotes) {
            cur.append(ch);
            if (ch == quoteChar) inQuotes = false;
        } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
            inQuotes = true;
            quoteChar = ch;
            cur.append(ch);
        } else if (ch == QLatin1Char('(')) {
            ++parenDepth;
            cur.append(ch);
        } else if (ch == QLatin1Char(')')) {
            if (parenDepth > 0) --parenDepth;
            cur.append(ch);
        } else if (ch == QLatin1Char('.') && parenDepth == 0) {
            flush();
        } else {
            cur.append(ch);
        }
    }
    flush();
    return segments;
}

QVariant jsonValueToVariant(const QJsonValue& v)
{
    if (v.isNull() || v.isUndefined()) return QVariant();
    if (v.isBool()) return v.toBool();
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (d == static_cast<double>(static_cast<int>(d))) {
            return static_cast<int>(d);
        }
        return d;
    }
    return v.toString();
}

QJsonValue variantToJsonVal(const QVariant& v)
{
    if (!v.isValid() || v.isNull()) return QJsonValue(QJsonValue::Null);
    if (v.userType() == QMetaType::Bool) return v.toBool();
    if (v.userType() == QMetaType::Int || v.userType() == QMetaType::LongLong) return v.toLongLong();
    if (v.userType() == QMetaType::Double) return v.toDouble();
    if (v.userType() == QMetaType::QVariantList) {
        QJsonArray arr;
        const QVariantList list = v.toList();
        for (const QVariant& item : list) {
            arr.append(variantToJsonVal(item));
        }
        return arr;
    }
    return v.toString();
}

} // namespace

ComObject ComAutomator::resolveParentObject(const QString& dottedPath, QString& outLeafName) const
{
    const std::vector<PathSegment> parts = parseDottedPath(dottedPath);
    if (parts.empty() || !m_root.isValid()) {
        outLeafName.clear();
        return ComObject();
    }
    outLeafName = parts.back().name;
    if (parts.size() == 1) {
        return ComObject(m_root.rawDispatch(), true);
    }

    ComObject cur(m_root.rawDispatch(), true);
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        ComObject next = cur.getObjectProperty(parts[i].name, parts[i].args);
        if (!next.isValid()) {
            m_lastError = cur.lastError();
            return ComObject();
        }
        cur = std::move(next);
    }
    return cur;
}

ComObject ComAutomator::resolveObject(const QString& dottedPath) const
{
    const std::vector<PathSegment> parts = parseDottedPath(dottedPath);
    if (parts.empty() || !m_root.isValid()) {
        return ComObject();
    }
    ComObject cur(m_root.rawDispatch(), true);
    for (const PathSegment& seg : parts) {
        ComObject next = cur.getObjectProperty(seg.name, seg.args);
        if (!next.isValid()) {
            m_lastError = cur.lastError();
            return ComObject();
        }
        cur = std::move(next);
    }
    return cur;
}

QVariant ComAutomator::getProperty(const QString& dottedPath) const
{
    const std::vector<PathSegment> parts = parseDottedPath(dottedPath);
    if (parts.empty() || !m_root.isValid()) {
        return QVariant();
    }
    ComObject cur(m_root.rawDispatch(), true);
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        ComObject next = cur.getObjectProperty(parts[i].name, parts[i].args);
        if (!next.isValid()) {
            m_lastError = cur.lastError();
            return QVariant();
        }
        cur = std::move(next);
    }
    const QVariant res = cur.getProperty(parts.back().name, parts.back().args);
    if (!cur.lastError().isEmpty()) {
        m_lastError = cur.lastError();
    }
    return res;
}

bool ComAutomator::setProperty(const QString& dottedPath, const QVariant& value)
{
    QString leaf;
    ComObject parent = resolveParentObject(dottedPath, leaf);
    if (!parent.isValid() || leaf.isEmpty()) {
        return false;
    }
    const bool ok = parent.setProperty(leaf, value);
    if (!ok) {
        m_lastError = parent.lastError();
    }
    return ok;
}

QVariant ComAutomator::call(const QString& dottedPath, const QVariantList& args)
{
    const std::vector<PathSegment> parts = parseDottedPath(dottedPath);
    if (parts.empty() || !m_root.isValid()) {
        return QVariant();
    }
    ComObject cur(m_root.rawDispatch(), true);
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        ComObject next = cur.getObjectProperty(parts[i].name, parts[i].args);
        if (!next.isValid()) {
            m_lastError = cur.lastError();
            return QVariant();
        }
        cur = std::move(next);
    }
    const QVariantList& leafArgs = args.isEmpty() ? parts.back().args : args;
    const QVariant res = cur.callMethod(parts.back().name, leafArgs);
    if (!cur.lastError().isEmpty()) {
        m_lastError = cur.lastError();
    }
    return res;
}

QJsonObject ComAutomator::executeBatch(const QJsonArray& steps)
{
    QJsonObject summary;
    QJsonArray stepResults;
    std::map<QString, ComObject> objectVars;
    QJsonObject scalarVars;

    auto resolveBaseAndParts = [&](const QString& path, std::vector<PathSegment>& outParts) -> ComObject {
        outParts = parseDottedPath(path);
        if (!outParts.empty() && outParts.front().name.startsWith(QLatin1Char('$'))) {
            const QString varKey = outParts.front().name;
            auto it = objectVars.find(varKey);
            if (it == objectVars.end() || !it->second.isValid()) {
                m_lastError = QStringLiteral("Unknown or invalid COM object variable: %1").arg(varKey);
                return ComObject();
            }
            outParts.erase(outParts.begin());
            return ComObject(it->second.rawDispatch(), true);
        }
        if (!m_root.isValid()) {
            m_lastError = QStringLiteral("ComAutomator is not attached.");
            return ComObject();
        }
        return ComObject(m_root.rawDispatch(), true);
    };

    for (int idx = 0; idx < steps.size(); ++idx) {
        const QJsonObject step = steps.at(idx).toObject();
        const QString op = step.value(QStringLiteral("op")).toString().trimmed();
        const QString path = step.value(QStringLiteral("path")).toString().trimmed();
        const QString saveAs = step.value(QStringLiteral("saveAs")).toString().trimmed();

        QJsonObject stepOut;
        stepOut.insert(QStringLiteral("step"), idx);
        stepOut.insert(QStringLiteral("op"), op);

        bool ok = false;
        if (op == QLatin1String("attachRunning")) {
            ok = attachRunning(step.value(QStringLiteral("progId")).toString());
        } else if (op == QLatin1String("createInstance")) {
            ok = createInstance(step.value(QStringLiteral("progId")).toString(),
                                step.value(QStringLiteral("visible")).toBool(false));
        } else if (op == QLatin1String("attachOrCreate")) {
            const QString progId = step.value(QStringLiteral("progId")).toString();
            ok = attachRunning(progId) || createInstance(progId, step.value(QStringLiteral("visible")).toBool(false));
        } else if (op == QLatin1String("close")) {
            close(step.value(QStringLiteral("quit")).toBool(true));
            objectVars.clear();
            ok = true;
        } else if (op == QLatin1String("get") || op == QLatin1String("getObject") ||
                   op == QLatin1String("set") || op == QLatin1String("call") ||
                   op == QLatin1String("callObject")) {
            std::vector<PathSegment> parts;
            ComObject cur = resolveBaseAndParts(path, parts);
            if (cur.isValid() && !parts.empty()) {
                for (size_t i = 0; i + 1 < parts.size(); ++i) {
                    ComObject next = cur.getObjectProperty(parts[i].name, parts[i].args);
                    if (!next.isValid()) {
                        m_lastError = cur.lastError();
                        cur.reset();
                        break;
                    }
                    cur = std::move(next);
                }
            } else if (cur.isValid() && parts.empty() && op == QLatin1String("getObject") && !saveAs.isEmpty()) {
                objectVars[saveAs] = std::move(cur);
                ok = true;
            }

            if (cur.isValid() && !parts.empty()) {
                const PathSegment& leaf = parts.back();
                QVariantList argsList;
                const QJsonArray argsArr = step.value(QStringLiteral("args")).toArray();
                for (const QJsonValue& av : argsArr) {
                    argsList.append(jsonValueToVariant(av));
                }
                if (argsList.isEmpty()) {
                    argsList = leaf.args;
                }

                if (op == QLatin1String("get")) {
                    const QVariant val = cur.getProperty(leaf.name, argsList);
                    ok = cur.lastError().isEmpty();
                    if (!ok) m_lastError = cur.lastError();
                    const QJsonValue jv = variantToJsonVal(val);
                    stepOut.insert(QStringLiteral("value"), jv);
                    if (!saveAs.isEmpty()) scalarVars.insert(saveAs, jv);
                } else if (op == QLatin1String("getObject")) {
                    ComObject obj = cur.getObjectProperty(leaf.name, argsList);
                    ok = obj.isValid();
                    if (!ok) {
                        m_lastError = cur.lastError();
                    } else if (!saveAs.isEmpty()) {
                        objectVars[saveAs] = std::move(obj);
                    }
                } else if (op == QLatin1String("set")) {
                    const QVariant val = jsonValueToVariant(step.value(QStringLiteral("value")));
                    ok = cur.setProperty(leaf.name, val);
                    if (!ok) m_lastError = cur.lastError();
                } else if (op == QLatin1String("call")) {
                    const QVariant res = cur.callMethod(leaf.name, argsList);
                    ok = cur.lastError().isEmpty();
                    if (!ok) m_lastError = cur.lastError();
                    const QJsonValue jv = variantToJsonVal(res);
                    stepOut.insert(QStringLiteral("value"), jv);
                    if (!saveAs.isEmpty()) scalarVars.insert(saveAs, jv);
                } else if (op == QLatin1String("callObject")) {
                    ComObject obj = cur.callObjectMethod(leaf.name, argsList);
                    ok = obj.isValid();
                    if (!ok) {
                        m_lastError = cur.lastError();
                    } else if (!saveAs.isEmpty()) {
                        objectVars[saveAs] = std::move(obj);
                    }
                }
            }
        } else {
            m_lastError = QStringLiteral("Unknown COM batch op: %1").arg(op);
        }

        stepOut.insert(QStringLiteral("ok"), ok);
        if (!ok) {
            stepOut.insert(QStringLiteral("error"), m_lastError);
            stepResults.append(stepOut);
            summary.insert(QStringLiteral("ok"), false);
            summary.insert(QStringLiteral("failedStep"), idx);
            summary.insert(QStringLiteral("error"), m_lastError);
            summary.insert(QStringLiteral("results"), stepResults);
            summary.insert(QStringLiteral("variables"), scalarVars);
            return summary;
        }
        stepResults.append(stepOut);
    }

    summary.insert(QStringLiteral("ok"), true);
    summary.insert(QStringLiteral("results"), stepResults);
    summary.insert(QStringLiteral("variables"), scalarVars);
    return summary;
}

void ComAutomator::close(bool quitComApp, const QString& quitMethod)
{
    if (m_root.isValid()) {
        if (m_ownedByUs && quitComApp && !quitMethod.isEmpty()) {
            m_root.callMethod(quitMethod);
        }
        m_root.reset();
    }

    if (m_process.state() != QProcess::NotRunning) {
        m_process.terminate();
        if (!m_process.waitForFinished(2000)) {
            m_process.kill();
            m_process.waitForFinished(2000);
        }
    }

    m_ownedByUs = false;
    m_progId.clear();
}

} // namespace masiauto
