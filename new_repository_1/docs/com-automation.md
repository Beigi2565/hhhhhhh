# Generic Windows COM & Process Automation (`ComAutomator`)

`ComAutomator` and `ComObject` provide a reusable, dependency-free (`ole32` / `oleaut32`) `IDispatch` + `QProcess` foundation for automating any COM-capable Windows application (such as AutoCAD, SolidWorks, Outlook, or Windows Scripting Host) in the background or attached to a live session.

## Key Features

- **No `ActiveQt` / `Qt::AxContainer` dependency**: Works identically across MinGW 7.3, MSVC, Qt 5.12+, and Qt 6.
- **Background & Live Modes**:
  - `createInstance(progId, visible)`: Launches a COM server out-of-process and optionally hides its window (`Visible = false`).
  - `attachRunning(progId)`: Connects to an already-running instance via `GetActiveObject`.
  - `launchAndAttach(exePath, args, progId, timeoutMs, hideWindow)`: Starts an executable via `QProcess` (optionally with `CREATE_NO_WINDOW` + `SW_HIDE`) and polls until its COM `ProgID` is registered.
- **Indexed & Parameterized Dotted Paths**: Walk nested COM properties, collections, and methods cleanly with automatic intermediate `IDispatch::Release()` cleanup:
  ```cpp
  masiauto::ComAutomator cad;
  if (cad.createInstance(QStringLiteral("AutoCAD.Application"), /*visible=*/false)) {
      const QString docName = cad.getProperty(QStringLiteral("Documents.Item(1).Name")).toString();
      cad.call(QStringLiteral("ActiveDocument.SendCommand"), { QStringLiteral("CIRCLE 50,50 25 \n") });
      cad.close(/*quitComApp=*/true);
  }
  ```
- **JSON Batch Execution (`executeBatch`)**: Execute a sequence of COM commands (`attachRunning`, `createInstance`, `attachOrCreate`, `get`, `getObject`, `set`, `call`, `callObject`, `close`) with `$var` object handles:
  ```cpp
  QJsonArray steps = {
      QJsonObject{{"op", "createInstance"}, {"progId", "Scripting.FileSystemObject"}},
      QJsonObject{{"op", "callObject"}, {"path", "GetFolder"}, {"args", QJsonArray{"C:/Windows"}}, {"saveAs", "$dir"}},
      QJsonObject{{"op", "get"}, {"path", "$dir.Name"}, {"saveAs", "folderName"}},
      QJsonObject{{"op", "close"}, {"quit", false}}
  };
  QJsonObject res = com.executeBatch(steps);
  ```
- **OLE/COM Object Viewer (`ComInspector`)**:
  - `ComInspector::discoverProgIds(filter, maxResults)` scans `HKEY_CLASSES_ROOT` for registered COM `ProgID`s and `CLSID`s.
  - `ComInspector::inspectProgIdTree(progId, maxDepth, maxMembers)` and `ComInspector::inspectPath(com, path)` extract live `ITypeInfo` methods, parameters, properties, and nested child object trees.
- **Safe Ownership**: Only calls `Quit` / terminates `QProcess` if `ComAutomator` launched the instance itself (`isOwnedByUs()`).
