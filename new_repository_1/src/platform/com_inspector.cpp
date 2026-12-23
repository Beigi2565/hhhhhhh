#include "masiauto/platform/com_inspector.hpp"

#include <QMap>
#include <QSet>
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
QString bstrToQString(BSTR b)
{
    if (!b) return QString();
    return QString::fromWCharArray(b, static_cast<int>(SysStringLen(b)));
}

QString regReadDefaultString(HKEY hKey)
{
    DWORD type = 0;
    DWORD bytes = 0;
    if (RegQueryValueExW(hKey, nullptr, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || bytes < sizeof(wchar_t)) {
        return QString();
    }
    std::vector<wchar_t> buf(bytes / sizeof(wchar_t) + 1, 0);
    if (RegQueryValueExW(hKey, nullptr, nullptr, &type,
                         reinterpret_cast<LPBYTE>(buf.data()), &bytes) != ERROR_SUCCESS) {
        return QString();
    }
    return QString::fromWCharArray(buf.data());
}

QString describeTypeDesc(ITypeInfo* typeInfo, const TYPEDESC* td, int depth = 0)
{
    if (!td || depth > 4) {
        return QStringLiteral("any");
    }
    switch (td->vt) {
    case VT_EMPTY:   return QStringLiteral("empty");
    case VT_NULL:    return QStringLiteral("null");
    case VT_VOID:    return QStringLiteral("void");
    case VT_BOOL:    return QStringLiteral("bool");
    case VT_I1:
    case VT_UI1:
    case VT_I2:
    case VT_UI2:
    case VT_I4:
    case VT_UI4:
    case VT_INT:
    case VT_UINT:    return QStringLiteral("int");
    case VT_I8:
    case VT_UI8:     return QStringLiteral("int64");
    case VT_R4:
    case VT_R8:
    case VT_CY:      return QStringLiteral("double");
    case VT_DATE:    return QStringLiteral("date");
    case VT_BSTR:
    case VT_LPSTR:
    case VT_LPWSTR:  return QStringLiteral("string");
    case VT_VARIANT: return QStringLiteral("variant");
    case VT_DISPATCH:return QStringLiteral("object");
    case VT_UNKNOWN: return QStringLiteral("unknown");
    case VT_HRESULT: return QStringLiteral("hresult");
    case VT_PTR:
        if (td->lptdesc && td->lptdesc->vt == VT_USERDEFINED) {
            return describeTypeDesc(typeInfo, td->lptdesc, depth + 1);
        }
        return QStringLiteral("ptr<") + describeTypeDesc(typeInfo, td->lptdesc, depth + 1) + QLatin1Char('>');
    case VT_SAFEARRAY:
        return QStringLiteral("array<") + describeTypeDesc(typeInfo, td->lptdesc, depth + 1) + QLatin1Char('>');
    case VT_USERDEFINED: {
        if (typeInfo) {
            ITypeInfo* refInfo = nullptr;
            if (SUCCEEDED(typeInfo->GetRefTypeInfo(td->hreftype, &refInfo)) && refInfo) {
                BSTR refName = nullptr;
                refInfo->GetDocumentation(MEMBERID_NIL, &refName, nullptr, nullptr, nullptr);
                const QString name = bstrToQString(refName);
                if (refName) SysFreeString(refName);
                refInfo->Release();
                if (!name.isEmpty()) {
                    return QStringLiteral("object:") + name;
                }
            }
        }
        return QStringLiteral("object:UserDefined");
    }
    default:
        return QStringLiteral("vt_%1").arg(static_cast<int>(td->vt));
    }
}

QJsonObject inspectTypeInfoRecursive(IDispatch* disp,
                                     int currentDepth,
                                     int maxDepth,
                                     int maxMembers,
                                     QSet<QString>& visitedTypes)
{
    QJsonObject out;
    if (!disp) {
        out.insert(QStringLiteral("ok"), false);
        out.insert(QStringLiteral("error"), QStringLiteral("Null IDispatch pointer."));
        return out;
    }

    UINT typeCount = 0;
    if (FAILED(disp->GetTypeInfoCount(&typeCount)) || typeCount == 0) {
        out.insert(QStringLiteral("ok"), false);
        out.insert(QStringLiteral("error"), QStringLiteral("COM object does not expose ITypeInfo."));
        return out;
    }

    ITypeInfo* typeInfo = nullptr;
    if (FAILED(disp->GetTypeInfo(0, LOCALE_USER_DEFAULT, &typeInfo)) || !typeInfo) {
        out.insert(QStringLiteral("ok"), false);
        out.insert(QStringLiteral("error"), QStringLiteral("IDispatch::GetTypeInfo failed."));
        return out;
    }

    BSTR ifaceNameBstr = nullptr;
    BSTR ifaceDocBstr = nullptr;
    typeInfo->GetDocumentation(MEMBERID_NIL, &ifaceNameBstr, &ifaceDocBstr, nullptr, nullptr);
    const QString ifaceName = bstrToQString(ifaceNameBstr);
    const QString ifaceDoc = bstrToQString(ifaceDocBstr);
    if (ifaceNameBstr) SysFreeString(ifaceNameBstr);
    if (ifaceDocBstr) SysFreeString(ifaceDocBstr);

    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("interfaceName"), ifaceName);
    if (!ifaceDoc.isEmpty()) {
        out.insert(QStringLiteral("docString"), ifaceDoc);
    }

    TYPEATTR* typeAttr = nullptr;
    if (FAILED(typeInfo->GetTypeAttr(&typeAttr)) || !typeAttr) {
        typeInfo->Release();
        out.insert(QStringLiteral("ok"), false);
        out.insert(QStringLiteral("error"), QStringLiteral("ITypeInfo::GetTypeAttr failed."));
        return out;
    }

    struct PropInfo {
        QString type;
        QString doc;
        bool readable = false;
        bool writable = false;
    };
    QMap<QString, PropInfo> propMap;
    QJsonArray methodsArr;
    QSet<QString> seenMethods;

    const int funcLimit = std::min(static_cast<int>(typeAttr->cFuncs), maxMembers * 2);
    for (int i = 0; i < funcLimit; ++i) {
        FUNCDESC* fd = nullptr;
        if (FAILED(typeInfo->GetFuncDesc(static_cast<UINT>(i), &fd)) || !fd) {
            continue;
        }

        // Skip hidden/restricted internal members (like QueryInterface/AddRef/Release)
        if (fd->wFuncFlags & (FUNCFLAG_FRESTRICTED | FUNCFLAG_FHIDDEN)) {
            typeInfo->ReleaseFuncDesc(fd);
            continue;
        }

        const UINT maxNames = static_cast<UINT>(fd->cParams) + 1;
        std::vector<BSTR> names(maxNames, nullptr);
        UINT actualNames = 0;
        typeInfo->GetNames(fd->memid, names.data(), maxNames, &actualNames);

        const QString memberName = (actualNames > 0) ? bstrToQString(names[0]) : QString();
        BSTR docBstr = nullptr;
        typeInfo->GetDocumentation(fd->memid, nullptr, &docBstr, nullptr, nullptr);
        const QString memberDoc = bstrToQString(docBstr);
        if (docBstr) SysFreeString(docBstr);

        if (!memberName.isEmpty()) {
            if (fd->invkind == INVOKE_PROPERTYGET) {
                PropInfo& p = propMap[memberName];
                p.readable = true;
                p.type = describeTypeDesc(typeInfo, &fd->elemdescFunc.tdesc);
                if (p.doc.isEmpty()) p.doc = memberDoc;
            } else if (fd->invkind == INVOKE_PROPERTYPUT || fd->invkind == INVOKE_PROPERTYPUTREF) {
                PropInfo& p = propMap[memberName];
                p.writable = true;
                if (p.type.isEmpty() && fd->cParams > 0) {
                    p.type = describeTypeDesc(typeInfo, &fd->lprgelemdescParam[0].tdesc);
                }
                if (p.doc.isEmpty()) p.doc = memberDoc;
            } else if (fd->invkind == INVOKE_FUNC) {
                if (!seenMethods.contains(memberName) && methodsArr.size() < maxMembers) {
                    seenMethods.insert(memberName);
                    QJsonObject mObj;
                    mObj.insert(QStringLiteral("name"), memberName);
                    mObj.insert(QStringLiteral("returnType"),
                                describeTypeDesc(typeInfo, &fd->elemdescFunc.tdesc));
                    if (!memberDoc.isEmpty()) {
                        mObj.insert(QStringLiteral("docString"), memberDoc);
                    }

                    QJsonArray paramsArr;
                    for (int pIdx = 0; pIdx < fd->cParams; ++pIdx) {
                        QJsonObject pObj;
                        const QString pName = (static_cast<UINT>(pIdx + 1) < actualNames)
                            ? bstrToQString(names[static_cast<size_t>(pIdx + 1)])
                            : QStringLiteral("arg%1").arg(pIdx);
                        pObj.insert(QStringLiteral("name"), pName);
                        pObj.insert(QStringLiteral("type"),
                                    describeTypeDesc(typeInfo, &fd->lprgelemdescParam[pIdx].tdesc));
                        const USHORT pFlags = fd->lprgelemdescParam[pIdx].paramdesc.wParamFlags;
                        if (pFlags & PARAMFLAG_FOPT) {
                            pObj.insert(QStringLiteral("optional"), true);
                        }
                        paramsArr.append(pObj);
                    }
                    mObj.insert(QStringLiteral("params"), paramsArr);
                    methodsArr.append(mObj);
                }
            }
        }

        for (UINT n = 0; n < actualNames; ++n) {
            if (names[n]) SysFreeString(names[n]);
        }
        typeInfo->ReleaseFuncDesc(fd);
    }

    QJsonArray propsArr;
    for (auto it = propMap.constBegin(); it != propMap.constEnd(); ++it) {
        if (propsArr.size() >= maxMembers) break;
        QJsonObject pObj;
        pObj.insert(QStringLiteral("name"), it.key());
        pObj.insert(QStringLiteral("type"), it.value().type);
        pObj.insert(QStringLiteral("readable"), it.value().readable);
        pObj.insert(QStringLiteral("writable"), it.value().writable);
        if (!it.value().doc.isEmpty()) {
            pObj.insert(QStringLiteral("docString"), it.value().doc);
        }
        propsArr.append(pObj);
    }

    out.insert(QStringLiteral("properties"), propsArr);
    out.insert(QStringLiteral("methods"), methodsArr);

    // Optional recursive traversal into live child object properties
    if (currentDepth < maxDepth) {
        QJsonObject childrenObj;
        ComObject wrapper(disp, true);
        for (auto it = propMap.constBegin(); it != propMap.constEnd(); ++it) {
            if (!it.value().readable) continue;
            if (!it.value().type.startsWith(QLatin1String("object"))) continue;
            // Skip self-referencing properties like Application / Parent
            if (it.key() == QLatin1String("Application") || it.key() == QLatin1String("Parent")) {
                continue;
            }
            if (visitedTypes.contains(it.value().type)) {
                continue;
            }
            ComObject child = wrapper.getObjectProperty(it.key());
            if (child.isValid()) {
                visitedTypes.insert(it.value().type);
                childrenObj.insert(
                    it.key(),
                    inspectTypeInfoRecursive(static_cast<IDispatch*>(child.rawDispatch()),
                                             currentDepth + 1,
                                             maxDepth,
                                             maxMembers,
                                             visitedTypes));
            }
        }
        if (!childrenObj.isEmpty()) {
            out.insert(QStringLiteral("children"), childrenObj);
        }
    }

    typeInfo->ReleaseTypeAttr(typeAttr);
    typeInfo->Release();
    return out;
}
#endif

} // namespace

QJsonArray ComInspector::discoverProgIds(const QString& filter, int maxResults)
{
    QJsonArray results;
#ifdef _WIN32
    HKEY hkcr = HKEY_CLASSES_ROOT;
    DWORD subKeyCount = 0;
    if (RegQueryInfoKeyW(hkcr, nullptr, nullptr, nullptr, &subKeyCount,
                         nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
        return results;
    }

    const QString needle = filter.trimmed();
    wchar_t nameBuf[256] = {};
    for (DWORD i = 0; i < subKeyCount && results.size() < maxResults; ++i) {
        DWORD nameLen = 255;
        if (RegEnumKeyExW(hkcr, i, nameBuf, &nameLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
            continue;
        }
        const QString keyName = QString::fromWCharArray(nameBuf, static_cast<int>(nameLen));
        // ProgIDs contain a dot (e.g. "Excel.Application", "Scripting.Dictionary")
        // and do not start with '.' (file extensions) or '{' (GUIDs).
        if (keyName.isEmpty() || keyName.startsWith(QLatin1Char('.')) ||
            keyName.startsWith(QLatin1Char('{')) || !keyName.contains(QLatin1Char('.'))) {
            continue;
        }

        HKEY progKey = nullptr;
        if (RegOpenKeyExW(hkcr, nameBuf, 0, KEY_READ, &progKey) != ERROR_SUCCESS) {
            continue;
        }

        HKEY clsidKey = nullptr;
        const bool hasClsid = (RegOpenKeyExW(progKey, L"CLSID", 0, KEY_READ, &clsidKey) == ERROR_SUCCESS);
        if (hasClsid) {
            const QString clsid = regReadDefaultString(clsidKey);
            RegCloseKey(clsidKey);
            const QString desc = regReadDefaultString(progKey);

            if (needle.isEmpty() ||
                keyName.contains(needle, Qt::CaseInsensitive) ||
                desc.contains(needle, Qt::CaseInsensitive)) {
                QJsonObject item;
                item.insert(QStringLiteral("progId"), keyName);
                item.insert(QStringLiteral("clsid"), clsid);
                if (!desc.isEmpty()) {
                    item.insert(QStringLiteral("description"), desc);
                }
                results.append(item);
            }
        }
        RegCloseKey(progKey);
    }
#else
    Q_UNUSED(filter);
    Q_UNUSED(maxResults);
#endif
    return results;
}

QJsonObject ComInspector::inspectComObject(const ComObject& obj, int maxMembers)
{
#ifdef _WIN32
    if (!obj.isValid()) {
        QJsonObject err;
        err.insert(QStringLiteral("ok"), false);
        err.insert(QStringLiteral("error"), QStringLiteral("ComObject is null/invalid."));
        return err;
    }
    QSet<QString> visited;
    return inspectTypeInfoRecursive(static_cast<IDispatch*>(obj.rawDispatch()),
                                    0,
                                    0,
                                    maxMembers,
                                    visited);
#else
    Q_UNUSED(obj);
    Q_UNUSED(maxMembers);
    QJsonObject err;
    err.insert(QStringLiteral("ok"), false);
    err.insert(QStringLiteral("error"), QStringLiteral("COM inspection is Windows-only."));
    return err;
#endif
}

QJsonObject ComInspector::inspectPath(ComAutomator& com, const QString& dottedPath, int maxMembers)
{
    if (!com.isAttached()) {
        QJsonObject err;
        err.insert(QStringLiteral("ok"), false);
        err.insert(QStringLiteral("error"), QStringLiteral("ComAutomator is not attached."));
        return err;
    }
    if (dottedPath.trimmed().isEmpty()) {
        return inspectComObject(com.root(), maxMembers);
    }
    ComObject target = com.resolveObject(dottedPath);
    if (!target.isValid()) {
        QJsonObject err;
        err.insert(QStringLiteral("ok"), false);
        err.insert(QStringLiteral("error"),
                   com.lastError().isEmpty()
                       ? QStringLiteral("Failed to resolve COM object path: %1").arg(dottedPath)
                       : com.lastError());
        return err;
    }
    return inspectComObject(target, maxMembers);
}

QJsonObject ComInspector::inspectProgIdTree(const QString& progId, int maxDepth, int maxMembersPerNode)
{
#ifdef _WIN32
    ComAutomator com;
    if (!com.attachRunning(progId)) {
        if (!com.createInstance(progId, false)) {
            QJsonObject err;
            err.insert(QStringLiteral("ok"), false);
            err.insert(QStringLiteral("progId"), progId);
            err.insert(QStringLiteral("error"), com.lastError());
            return err;
        }
    }
    QSet<QString> visited;
    QJsonObject tree = inspectTypeInfoRecursive(static_cast<IDispatch*>(com.root().rawDispatch()),
                                                0,
                                                std::max(0, maxDepth),
                                                maxMembersPerNode,
                                                visited);
    tree.insert(QStringLiteral("progId"), progId);
    com.close(com.isOwnedByUs());
    return tree;
#else
    Q_UNUSED(progId);
    Q_UNUSED(maxDepth);
    Q_UNUSED(maxMembersPerNode);
    QJsonObject err;
    err.insert(QStringLiteral("ok"), false);
    err.insert(QStringLiteral("error"), QStringLiteral("COM inspection is Windows-only."));
    return err;
#endif
}

} // namespace masiauto
