#include "masiauto/core/agent_tool_router.hpp"

#include "masiauto/diagnostics/capability_checker.hpp"
#include "masiauto/office/office_automator.hpp"
#include "masiauto/platform/com_inspector.hpp"
#include "masiauto/platform/win_uia_backend.hpp"

#include <QJsonValue>

namespace masiauto {

namespace {

QJsonObject makeSchema(const QString& name, const QString& desc, const QJsonObject& props, const QStringList& required = {})
{
    QJsonObject schema;
    schema.insert(QStringLiteral("name"), name);
    schema.insert(QStringLiteral("description"), desc);
    QJsonObject params;
    params.insert(QStringLiteral("type"), QStringLiteral("object"));
    params.insert(QStringLiteral("properties"), props);
    if (!required.isEmpty()) {
        QJsonArray reqArr;
        for (const QString& r : required) reqArr.append(r);
        params.insert(QStringLiteral("required"), reqArr);
    }
    schema.insert(QStringLiteral("parameters"), params);
    return schema;
}

QJsonObject prop(const QString& type, const QString& desc)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), type);
    o.insert(QStringLiteral("description"), desc);
    return o;
}

QJsonObject fromTaskResult(const QString& tool, const TaskResult& tr)
{
    QJsonObject out;
    out.insert(QStringLiteral("ok"), tr.success);
    out.insert(QStringLiteral("tool"), tool);
    out.insert(QStringLiteral("mode"), tr.usedMode);
    out.insert(QStringLiteral("detail"), tr.detail);
    if (!tr.data.isEmpty()) {
        out.insert(QStringLiteral("data"), tr.data);
    }
    if (!tr.success) {
        out.insert(QStringLiteral("error"), tr.detail);
    }
    return out;
}

QVariant jsonValToVariant(const QJsonValue& jv)
{
    if (jv.isNull() || jv.isUndefined()) return QVariant();
    if (jv.isBool()) return jv.toBool();
    if (jv.isDouble()) {
        const double d = jv.toDouble();
        if (d == static_cast<double>(static_cast<qint64>(d))) {
            return static_cast<qint64>(d);
        }
        return d;
    }
    return jv.toString();
}

} // namespace

QJsonArray AgentToolRouter::toolSchemas()
{
    QJsonArray arr;

    // FileSystem Tools
    arr.append(makeSchema(
        QStringLiteral("fs_list_dir"),
        QStringLiteral("List files and folders inside a directory."),
        {
            { QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("Directory path")) },
            { QStringLiteral("recursive"), prop(QStringLiteral("boolean"), QStringLiteral("Recurse into subdirectories")) },
            { QStringLiteral("maxEntries"), prop(QStringLiteral("integer"), QStringLiteral("Max entries to return")) }
        },
        { QStringLiteral("path") }));

    arr.append(makeSchema(
        QStringLiteral("fs_read_file"),
        QStringLiteral("Read text content of a file."),
        {
            { QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("File path")) },
            { QStringLiteral("maxBytes"), prop(QStringLiteral("integer"), QStringLiteral("Max bytes to read")) }
        },
        { QStringLiteral("path") }));

    arr.append(makeSchema(
        QStringLiteral("fs_write_file"),
        QStringLiteral("Write or append text to a file."),
        {
            { QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("File path")) },
            { QStringLiteral("content"), prop(QStringLiteral("string"), QStringLiteral("Text content")) },
            { QStringLiteral("append"), prop(QStringLiteral("boolean"), QStringLiteral("Append instead of overwrite")) }
        },
        { QStringLiteral("path"), QStringLiteral("content") }));

    arr.append(makeSchema(
        QStringLiteral("fs_path_info"),
        QStringLiteral("Get metadata (exists, isFile, isDir, sizeBytes) for a path."),
        { { QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("Target path")) } },
        { QStringLiteral("path") }));

    // Excel (.xlsx) Tools
    arr.append(makeSchema(
        QStringLiteral("xlsx_list_sheets"),
        QStringLiteral("List sheet names in an .xlsx workbook without opening Excel."),
        { { QStringLiteral("filePath"), prop(QStringLiteral("string"), QStringLiteral("Path to .xlsx file")) } },
        { QStringLiteral("filePath") }));

    arr.append(makeSchema(
        QStringLiteral("xlsx_get_dimensions"),
        QStringLiteral("Get row and column count of an .xlsx sheet."),
        {
            { QStringLiteral("filePath"), prop(QStringLiteral("string"), QStringLiteral("Path to .xlsx file")) },
            { QStringLiteral("sheetName"), prop(QStringLiteral("string"), QStringLiteral("Sheet name (optional)")) }
        },
        { QStringLiteral("filePath") }));

    arr.append(makeSchema(
        QStringLiteral("xlsx_read_range"),
        QStringLiteral("Read a 2D range of cells from an .xlsx sheet."),
        {
            { QStringLiteral("filePath"), prop(QStringLiteral("string"), QStringLiteral("Path to .xlsx file")) },
            { QStringLiteral("sheetName"), prop(QStringLiteral("string"), QStringLiteral("Sheet name")) },
            { QStringLiteral("startRow"), prop(QStringLiteral("integer"), QStringLiteral("1-based start row")) },
            { QStringLiteral("startCol"), prop(QStringLiteral("integer"), QStringLiteral("1-based start col")) },
            { QStringLiteral("endRow"), prop(QStringLiteral("integer"), QStringLiteral("1-based end row")) },
            { QStringLiteral("endCol"), prop(QStringLiteral("integer"), QStringLiteral("1-based end col")) }
        },
        { QStringLiteral("filePath"), QStringLiteral("startRow"), QStringLiteral("startCol"), QStringLiteral("endRow"), QStringLiteral("endCol") }));

    arr.append(makeSchema(
        QStringLiteral("xlsx_write_range"),
        QStringLiteral("Write a 2D array of rows into an .xlsx sheet."),
        {
            { QStringLiteral("filePath"), prop(QStringLiteral("string"), QStringLiteral("Path to .xlsx file")) },
            { QStringLiteral("sheetName"), prop(QStringLiteral("string"), QStringLiteral("Sheet name")) },
            { QStringLiteral("startRow"), prop(QStringLiteral("integer"), QStringLiteral("1-based start row")) },
            { QStringLiteral("startCol"), prop(QStringLiteral("integer"), QStringLiteral("1-based start col")) },
            { QStringLiteral("rows"), prop(QStringLiteral("array"), QStringLiteral("2D array of cell values")) }
        },
        { QStringLiteral("filePath"), QStringLiteral("rows") }));

    // COM Discovery & OLE/COM Viewer Tools
    arr.append(makeSchema(
        QStringLiteral("com_discover_progids"),
        QStringLiteral("Discover installed Windows COM ProgIDs from Registry (like OLE/COM Object Viewer)."),
        {
            { QStringLiteral("filter"), prop(QStringLiteral("string"), QStringLiteral("Optional substring filter (e.g. Excel, AutoCAD, Scripting)")) },
            { QStringLiteral("maxResults"), prop(QStringLiteral("integer"), QStringLiteral("Max results (default 100)")) }
        }));

    arr.append(makeSchema(
        QStringLiteral("com_inspect_progid"),
        QStringLiteral("Inspect a COM ProgID's methods, properties, parameters, and nested object tree via ITypeInfo."),
        {
            { QStringLiteral("progId"), prop(QStringLiteral("string"), QStringLiteral("COM ProgID (e.g. Excel.Application, Scripting.Dictionary)")) },
            { QStringLiteral("maxDepth"), prop(QStringLiteral("integer"), QStringLiteral("Tree depth (default 1)")) },
            { QStringLiteral("maxMembers"), prop(QStringLiteral("integer"), QStringLiteral("Max members per node (default 100)")) }
        },
        { QStringLiteral("progId") }));

    arr.append(makeSchema(
        QStringLiteral("com_inspect_path"),
        QStringLiteral("Inspect ITypeInfo of a sub-object path on the currently attached COM server."),
        {
            { QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("Dotted COM path (empty = root)")) },
            { QStringLiteral("maxMembers"), prop(QStringLiteral("integer"), QStringLiteral("Max members (default 150)")) }
        }));

    arr.append(makeSchema(
        QStringLiteral("com_execute_batch"),
        QStringLiteral("Execute a sequence of generic COM commands (attachOrCreate, get, getObject, set, call, callObject, close) on any Windows COM app."),
        { { QStringLiteral("steps"), prop(QStringLiteral("array"), QStringLiteral("Array of COM step objects")) } },
        { QStringLiteral("steps") }));

    // OS Tools
    arr.append(makeSchema(
        QStringLiteral("os_capabilities"),
        QStringLiteral("Probe OS automation capabilities on the current host."),
        {}));

    arr.append(makeSchema(
        QStringLiteral("os_list_windows"),
        QStringLiteral("List visible top-level windows."),
        {}));

    return arr;
}

QJsonObject AgentToolRouter::executeTool(const QString& toolName, const QJsonObject& args)
{
    QJsonObject res;
    res.insert(QStringLiteral("tool"), toolName);

    // FileSystem
    if (toolName == QLatin1String("fs_list_dir")) {
        QStringList filters;
        const QJsonArray fArr = args.value(QStringLiteral("nameFilters")).toArray();
        for (const QJsonValue& v : fArr) filters.append(v.toString());
        return fromTaskResult(toolName, m_engine.listDirectory(
            args.value(QStringLiteral("path")).toString(),
            args.value(QStringLiteral("recursive")).toBool(false),
            filters,
            args.value(QStringLiteral("maxEntries")).toInt(500)));
    }
    if (toolName == QLatin1String("fs_read_file")) {
        return fromTaskResult(toolName, m_engine.readTextFile(
            args.value(QStringLiteral("path")).toString(),
            static_cast<qint64>(args.value(QStringLiteral("maxBytes")).toDouble(1048576))));
    }
    if (toolName == QLatin1String("fs_write_file")) {
        return fromTaskResult(toolName, m_engine.writeTextFile(
            args.value(QStringLiteral("path")).toString(),
            args.value(QStringLiteral("content")).toString(),
            args.value(QStringLiteral("append")).toBool(false)));
    }
    if (toolName == QLatin1String("fs_replace_text")) {
        return fromTaskResult(toolName, m_engine.replaceTextInFile(
            args.value(QStringLiteral("path")).toString(),
            args.value(QStringLiteral("findText")).toString(),
            args.value(QStringLiteral("replaceWith")).toString()));
    }
    if (toolName == QLatin1String("fs_path_info")) {
        return fromTaskResult(toolName, m_engine.pathInfo(args.value(QStringLiteral("path")).toString()));
    }
    if (toolName == QLatin1String("fs_create_folder")) {
        return fromTaskResult(toolName, m_engine.createFolder(args.value(QStringLiteral("path")).toString()));
    }
    if (toolName == QLatin1String("fs_copy_file")) {
        return fromTaskResult(toolName, m_engine.copyFile(
            args.value(QStringLiteral("srcPath")).toString(),
            args.value(QStringLiteral("dstPath")).toString(),
            args.value(QStringLiteral("overwrite")).toBool(true)));
    }
    if (toolName == QLatin1String("fs_move_file")) {
        return fromTaskResult(toolName, m_engine.moveFile(
            args.value(QStringLiteral("srcPath")).toString(),
            args.value(QStringLiteral("dstPath")).toString(),
            args.value(QStringLiteral("overwrite")).toBool(true)));
    }
    if (toolName == QLatin1String("fs_delete_path")) {
        return fromTaskResult(toolName, m_engine.deletePath(
            args.value(QStringLiteral("path")).toString(),
            args.value(QStringLiteral("recursive")).toBool(false)));
    }

    // Excel (.xlsx)
    if (toolName == QLatin1String("xlsx_list_sheets")) {
        QString err;
        const QStringList sheets = OfficeAutomator::xlsxListSheets(args.value(QStringLiteral("filePath")).toString(), &err);
        const bool ok = err.isEmpty();
        res.insert(QStringLiteral("ok"), ok);
        QJsonObject data;
        QJsonArray arr;
        for (const QString& s : sheets) arr.append(s);
        data.insert(QStringLiteral("sheets"), arr);
        res.insert(QStringLiteral("data"), data);
        if (!ok) res.insert(QStringLiteral("error"), err);
        return res;
    }
    if (toolName == QLatin1String("xlsx_get_dimensions")) {
        QString err;
        int rows = 0, cols = 0;
        const bool ok = OfficeAutomator::xlsxGetSheetDimensions(
            args.value(QStringLiteral("filePath")).toString(),
            args.value(QStringLiteral("sheetName")).toString(),
            &rows, &cols, &err);
        res.insert(QStringLiteral("ok"), ok);
        QJsonObject data;
        data.insert(QStringLiteral("rows"), rows);
        data.insert(QStringLiteral("cols"), cols);
        res.insert(QStringLiteral("data"), data);
        if (!ok) res.insert(QStringLiteral("error"), err);
        return res;
    }
    if (toolName == QLatin1String("xlsx_read_range")) {
        QString err;
        const QJsonArray rangeData = OfficeAutomator::xlsxReadRangeJson(
            args.value(QStringLiteral("filePath")).toString(),
            args.value(QStringLiteral("sheetName")).toString(),
            args.value(QStringLiteral("startRow")).toInt(1),
            args.value(QStringLiteral("startCol")).toInt(1),
            args.value(QStringLiteral("endRow")).toInt(1),
            args.value(QStringLiteral("endCol")).toInt(1),
            &err);
        const bool ok = err.isEmpty();
        res.insert(QStringLiteral("ok"), ok);
        QJsonObject data;
        data.insert(QStringLiteral("rows"), rangeData);
        res.insert(QStringLiteral("data"), data);
        if (!ok) res.insert(QStringLiteral("error"), err);
        return res;
    }
    if (toolName == QLatin1String("xlsx_write_range")) {
        QString err;
        QList<QVariantList> rowsList;
        const QJsonArray rowsArr = args.value(QStringLiteral("rows")).toArray();
        for (const QJsonValue& rVal : rowsArr) {
            const QJsonArray rArr = rVal.toArray();
            QVariantList rowVars;
            for (const QJsonValue& cVal : rArr) {
                rowVars.append(jsonValToVariant(cVal));
            }
            rowsList.append(rowVars);
        }
        const bool ok = OfficeAutomator::xlsxWriteRange(
            args.value(QStringLiteral("filePath")).toString(),
            args.value(QStringLiteral("sheetName")).toString(),
            args.value(QStringLiteral("startRow")).toInt(1),
            args.value(QStringLiteral("startCol")).toInt(1),
            rowsList,
            &err);
        res.insert(QStringLiteral("ok"), ok);
        if (!ok) res.insert(QStringLiteral("error"), err);
        return res;
    }

    // COM Discovery & OLE/COM Viewer
    if (toolName == QLatin1String("com_discover_progids")) {
        const QJsonArray progIds = ComInspector::discoverProgIds(
            args.value(QStringLiteral("filter")).toString(),
            args.value(QStringLiteral("maxResults")).toInt(100));
        res.insert(QStringLiteral("ok"), true);
        QJsonObject data;
        data.insert(QStringLiteral("count"), progIds.size());
        data.insert(QStringLiteral("progIds"), progIds);
        res.insert(QStringLiteral("data"), data);
        return res;
    }
    if (toolName == QLatin1String("com_inspect_progid")) {
        const QJsonObject tree = ComInspector::inspectProgIdTree(
            args.value(QStringLiteral("progId")).toString(),
            args.value(QStringLiteral("maxDepth")).toInt(1),
            args.value(QStringLiteral("maxMembers")).toInt(100));
        res.insert(QStringLiteral("ok"), tree.value(QStringLiteral("ok")).toBool());
        res.insert(QStringLiteral("data"), tree);
        if (!tree.value(QStringLiteral("ok")).toBool()) {
            res.insert(QStringLiteral("error"), tree.value(QStringLiteral("error")).toString());
        }
        return res;
    }
    if (toolName == QLatin1String("com_inspect_path")) {
        const QJsonObject info = ComInspector::inspectPath(
            m_com,
            args.value(QStringLiteral("path")).toString(),
            args.value(QStringLiteral("maxMembers")).toInt(150));
        res.insert(QStringLiteral("ok"), info.value(QStringLiteral("ok")).toBool());
        res.insert(QStringLiteral("data"), info);
        if (!info.value(QStringLiteral("ok")).toBool()) {
            res.insert(QStringLiteral("error"), info.value(QStringLiteral("error")).toString());
        }
        return res;
    }
    if (toolName == QLatin1String("com_execute_batch")) {
        const QJsonObject batchRes = m_com.executeBatch(args.value(QStringLiteral("steps")).toArray());
        res.insert(QStringLiteral("ok"), batchRes.value(QStringLiteral("ok")).toBool());
        res.insert(QStringLiteral("data"), batchRes);
        if (!batchRes.value(QStringLiteral("ok")).toBool()) {
            res.insert(QStringLiteral("error"), batchRes.value(QStringLiteral("error")).toString());
        }
        return res;
    }

    // OS Tools
    if (toolName == QLatin1String("os_capabilities")) {
        const CapabilityReport rep = CapabilityChecker::probeAll();
        res.insert(QStringLiteral("ok"), true);
        QJsonObject data;
        data.insert(QStringLiteral("summary"), rep.summaryText());
        res.insert(QStringLiteral("data"), data);
        return res;
    }
    if (toolName == QLatin1String("os_list_windows")) {
        const auto wins = WinUiaBackend::listTopWindows(true);
        QJsonArray wArr;
        for (const auto& w : wins) {
            QJsonObject wo;
            wo.insert(QStringLiteral("title"), w.title);
            wo.insert(QStringLiteral("className"), w.className);
            wo.insert(QStringLiteral("hwnd"), static_cast<qint64>(w.hwnd));
            wArr.append(wo);
        }
        res.insert(QStringLiteral("ok"), true);
        QJsonObject data;
        data.insert(QStringLiteral("windows"), wArr);
        res.insert(QStringLiteral("data"), data);
        return res;
    }
    if (toolName == QLatin1String("os_launch_app")) {
        QStringList appArgs;
        const QJsonArray aArr = args.value(QStringLiteral("args")).toArray();
        for (const QJsonValue& v : aArr) appArgs.append(v.toString());
        return fromTaskResult(toolName, m_engine.launchApplication(
            args.value(QStringLiteral("program")).toString(), appArgs));
    }

    res.insert(QStringLiteral("ok"), false);
    res.insert(QStringLiteral("error"), QStringLiteral("Unknown tool: %1").arg(toolName));
    return res;
}

} // namespace masiauto
