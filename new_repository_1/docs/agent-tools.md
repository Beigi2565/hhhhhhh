# LLM Agent Tool Router & FileSystem Tools (`AgentToolRouter`, `AutomationEngine`)

`AgentToolRouter` provides a unified, in-process JSON tool-calling interface ("Tools Arm") designed for LLM agents. It exposes JSON Schemas (`toolSchemas()`) and dispatches tool calls (`executeTool(toolName, args)`) across FileSystem operations, Excel (`.xlsx`), Generic COM discovery/inspection/execution, and OS inspection.

## Quick Usage

```cpp
#include "masiauto/core/agent_tool_router.hpp"

masiauto::AgentToolRouter router;

// 1. Export tool schemas to pass to your LLM (Gemini / OpenAI / Anthropic / local)
QJsonArray schemas = masiauto::AgentToolRouter::toolSchemas();

// 2. Execute a tool call from the LLM
QJsonObject result = router.executeTool(
    QStringLiteral("fs_list_dir"),
    QJsonObject{
        { QStringLiteral("path"), QStringLiteral("C:/Projects/Reports") },
        { QStringLiteral("recursive"), false }
    });

if (result.value(QStringLiteral("ok")).toBool()) {
    QJsonArray entries = result.value(QStringLiteral("data")).toObject()
                               .value(QStringLiteral("entries")).toArray();
}
```

## Available Tools

### FileSystem (`AutomationEngine`)
- `fs_list_dir` — List files/folders (`path`, `recursive`, `nameFilters`, `maxEntries`)
- `fs_read_file` — Read UTF-8 text content (`path`, `maxBytes`) with `truncated` flag
- `fs_write_file` — Write or append text (`path`, `content`, `append`)
- `fs_replace_text` — Find & replace text in a file (`path`, `findText`, `replaceWith`)
- `fs_path_info` — Metadata (`exists`, `isFile`, `isDir`, `sizeBytes`, `suffix`, `modifiedUtc`)
- `fs_create_folder`, `fs_copy_file`, `fs_move_file`, `fs_delete_path`

### Excel `.xlsx` (`OfficeAutomator`)
- `xlsx_list_sheets` — List sheet names without Excel installed
- `xlsx_get_dimensions` — Get row/column count of a sheet before reading
- `xlsx_read_range` — Read a 2D range as JSON arrays
- `xlsx_write_range` — Write a 2D array of rows into a sheet

### Generic COM & OLE/COM Inspector (`ComInspector`, `ComAutomator`)
- `com_discover_progids` — Search Windows Registry (`HKEY_CLASSES_ROOT`) for installed COM `ProgID`s
- `com_inspect_progid` — Inspect a COM `ProgID`'s methods, properties, parameters, and nested object tree via `ITypeInfo`
- `com_inspect_path` — Inspect `ITypeInfo` at a dotted sub-path on an attached COM server
- `com_execute_batch` — Run a multi-step COM script (`attachRunning`, `createInstance`, `attachOrCreate`, `get`, `getObject`, `set`, `call`, `callObject`, `close`) with `$var` object handles

### OS & Window Discovery
- `os_capabilities` — Probe available OS automation capabilities
- `os_list_windows` — List visible top-level windows (`title`, `className`, `hwnd`)
- `os_launch_app` — Launch an application detached (`program`, `args`)

## Response Envelope

Every `executeTool(...)` call returns a consistent JSON object:

```json
{
  "ok": true,
  "tool": "fs_path_info",
  "mode": "NativeOS::FileSystem",
  "detail": "Path exists: ...",
  "data": { ... }
}
```
On failure, `"ok"` is `false` and `"error"` contains the diagnostic message.
