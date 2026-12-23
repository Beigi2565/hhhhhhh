#pragma once

#include "masiauto/platform/com_automator.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace masiauto {

// Programmatic OLE/COM Object Viewer & TypeLib Inspector.
// Enables LLM agents to discover installed COM applications (ProgIDs in Registry)
// and inspect any live IDispatch object's methods, properties, parameters, and nested
// object tree via Windows ITypeInfo / ITypeLib.
class ComInspector {
public:
    // Scans HKEY_CLASSES_ROOT for registered COM ProgIDs that map to a CLSID.
    // Optional filter matches substring in ProgID or description (case-insensitive).
    static QJsonArray discoverProgIds(const QString& filter = QString(), int maxResults = 100);

    // Inspects a live ComObject via IDispatch::GetTypeInfo -> ITypeInfo.
    // Returns { ok, interfaceName, docString, properties: [...], methods: [...], error }.
    static QJsonObject inspectComObject(const ComObject& obj, int maxMembers = 200);

    // Inspects a dotted path on an attached ComAutomator (empty path = root object).
    static QJsonObject inspectPath(ComAutomator& com,
                                   const QString& dottedPath = QString(),
                                   int maxMembers = 200);

    // Creates a temporary instance (or attaches to running) of progId and builds
    // a recursive COM object-model tree up to maxDepth levels.
    static QJsonObject inspectProgIdTree(const QString& progId,
                                         int maxDepth = 2,
                                         int maxMembersPerNode = 100);
};

} // namespace masiauto
