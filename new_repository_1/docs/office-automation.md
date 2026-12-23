# Office & Spreadsheet Automation (`OfficeAutomator`)

`OfficeAutomator` provides a production-ready, zero-admin, antivirus-safe foundation for automating Microsoft Excel and Word in **two complementary modes**:

1. **Direct `.xlsx` File Engine (`QXlsx`)** — Reads and writes `.xlsx` workbooks directly on disk **without Excel installed or open**.
2. **Live / Background COM Automation (`IDispatch`)** — Attaches to an already-open Excel instance or runs Excel/Word invisibly in the background (`Visible = false`) using standard Windows COM (`ole32` / `oleaut32`).

---

## 1. Direct `.xlsx` File Engine (Offline / No Excel Needed)

Enable in CMake with `-DMASIAUTO_ENABLE_QXLSX=ON` (default `ON`; uses `find_package(QXlsxQt5/6)` or `FetchContent` of `QtExcel/QXlsx` `v1.4.10`). Set `-DMASIAUTO_FETCH_QXLSX=OFF` for strictly offline builds.

```cpp
#include "masiauto/office/office_automator.hpp"

QString err;
QList<QVariantList> rows = {
    { "AccountCode", "Amount", "Note" },
    { 1010, 250000.5, "Invoice #1" }
};
masiauto::OfficeAutomator::xlsxWriteRange("ledger.xlsx", "Sheet1", 1, 1, rows, &err);

int totalRows = 0, totalCols = 0;
masiauto::OfficeAutomator::xlsxGetSheetDimensions("ledger.xlsx", "Sheet1", &totalRows, &totalCols, &err);
QJsonArray data = masiauto::OfficeAutomator::xlsxReadRangeJson("ledger.xlsx", "Sheet1", 1, 1, totalRows, totalCols, &err);
```

- **1-based indexing**: `startRow`, `startCol`, `endRow`, `endCol` are all 1-based (`A1` = `1, 1`).
- Check runtime availability with `OfficeAutomator::isXlsxFileSupported()`.

---

## 2. Live & Background COM Automation (Excel & Word)

Uses standard Windows `IDispatch` late binding (`CLSIDFromProgID` + `CoCreateInstance` / `GetActiveObject`) with **zero external dependencies**.

```cpp
masiauto::OfficeAutomator office;

// Attach to user's running Excel, or launch hidden in background:
if (office.openExcelWorkbook("C:/data/report.xlsx", /*visible=*/false, /*attachIfRunning=*/true)) {
    QJsonArray range = office.excelReadRangeJson("Sheet1", "A1:D20");
    office.excelWriteCell("Sheet1", "E1", "Processed");
    office.excelSaveWorkbook();
    office.closeExcel(false);
}
```

### Batch Table Writes (`SAFEARRAY`)
`excelReadRangeJson()` and `excelWriteRangeJson()` transfer the entire 2D range in a **single `SAFEARRAY` COM call**, avoiding cell-by-cell COM round-trips.

### COM & Process Safety Rules
- **Ownership tracking**: If `OfficeAutomator` attaches to a user's already-running Excel (`attachRunningExcel()` or `attachIfRunning=true`), `closeExcel()` only releases the COM interface and **never** closes the user's Excel window. If `OfficeAutomator` launched Excel itself, `closeExcel()` calls `Workbook.Close` and `Application.Quit`.
- **Apartment threading**: Each call initializes STA COM via `ScopedComInit` (`COINIT_APARTMENTTHREADED`). Keep an `OfficeAutomator` instance on the same thread that opened it.
- **No Admin required**: Standard desktop user privileges are sufficient.
