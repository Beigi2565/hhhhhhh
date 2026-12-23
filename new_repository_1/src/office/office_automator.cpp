#include "masiauto/office/office_automator.hpp"

#include <QDir>
#include <QFileInfo>
#include <QJsonValue>
#include <algorithm>
#include <vector>

#if defined(MASIAUTO_HAS_QXLSX) && MASIAUTO_HAS_QXLSX
#include "xlsxdocument.h"
#endif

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

VARIANT makeBstrVariant(const QString& s)
{
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_BSTR;
    v.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(s.utf16()));
    return v;
}

VARIANT makeBoolVariant(bool b)
{
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_BOOL;
    v.boolVal = b ? VARIANT_TRUE : VARIANT_FALSE;
    return v;
}

VARIANT makeIntVariant(int val)
{
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_I4;
    v.lVal = val;
    return v;
}

VARIANT qVariantToComVariant(const QVariant& qv)
{
    if (!qv.isValid() || qv.isNull()) {
        VARIANT v;
        VariantInit(&v);
        return v;
    }
    switch (qv.type()) {
    case QVariant::Bool:
        return makeBoolVariant(qv.toBool());
    case QVariant::Int:
    case QVariant::UInt:
        return makeIntVariant(qv.toInt());
    case QVariant::LongLong:
    case QVariant::ULongLong:
    case QVariant::Double: {
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_R8;
        v.dblVal = qv.toDouble();
        return v;
    }
    default:
        return makeBstrVariant(qv.toString());
    }
}

QVariant comVariantToQVariant(const VARIANT& v)
{
    switch (v.vt) {
    case VT_EMPTY:
    case VT_NULL:
        return QVariant();
    case VT_BSTR:
        return v.bstrVal ? QVariant(QString::fromWCharArray(v.bstrVal, static_cast<int>(SysStringLen(v.bstrVal))))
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

QJsonValue qVariantToJsonValue(const QVariant& qv)
{
    if (!qv.isValid() || qv.isNull()) {
        return QJsonValue(QJsonValue::Null);
    }
    switch (qv.type()) {
    case QVariant::Bool:
        return QJsonValue(qv.toBool());
    case QVariant::Int:
    case QVariant::LongLong:
        return QJsonValue(qv.toLongLong());
    case QVariant::Double:
        return QJsonValue(qv.toDouble());
    default:
        return QJsonValue(qv.toString());
    }
}

QVariant jsonValueToQVariant(const QJsonValue& jv)
{
    if (jv.isNull() || jv.isUndefined()) return QVariant();
    if (jv.isBool()) return QVariant(jv.toBool());
    if (jv.isDouble()) return QVariant(jv.toDouble());
    return QVariant(jv.toString());
}

HRESULT comInvoke(IDispatch* disp,
                  WORD autoType,
                  VARIANT* pvResult,
                  const wchar_t* name,
                  const std::vector<VARIANT>& argsInOrder = {})
{
    if (!disp || !name) {
        return E_POINTER;
    }

    LPOLESTR szName = const_cast<LPOLESTR>(name);
    DISPID dispID = 0;
    HRESULT hr = disp->GetIDsOfNames(IID_NULL, &szName, 1, LOCALE_USER_DEFAULT, &dispID);
    if (FAILED(hr)) {
        return hr;
    }

    // IDispatch expects arguments in reverse order
    std::vector<VARIANT> revArgs(argsInOrder.rbegin(), argsInOrder.rend());

    DISPPARAMS dp{};
    dp.cArgs = static_cast<UINT>(revArgs.size());
    dp.rgvarg = revArgs.empty() ? nullptr : revArgs.data();

    DISPID dispidNamed = DISPID_PROPERTYPUT;
    if (autoType & DISPATCH_PROPERTYPUT) {
        dp.cNamedArgs = 1;
        dp.rgdispidNamedArgs = &dispidNamed;
    }

    if (pvResult) {
        VariantInit(pvResult);
    }

    hr = disp->Invoke(dispID, IID_NULL, LOCALE_SYSTEM_DEFAULT, autoType, &dp, pvResult, nullptr, nullptr);
    return hr;
}

IDispatch* getDispatchProp(IDispatch* disp, const wchar_t* name, const std::vector<VARIANT>& args = {})
{
    VARIANT res;
    VariantInit(&res);
    const HRESULT hr = comInvoke(disp, DISPATCH_PROPERTYGET | DISPATCH_METHOD, &res, name, args);
    if (SUCCEEDED(hr) && res.vt == VT_DISPATCH && res.pdispVal) {
        return res.pdispVal; // caller owns refcount
    }
    VariantClear(&res);
    return nullptr;
}

IDispatch* resolveExcelSheet(IDispatch* excelBook, const QString& sheetName)
{
    if (!excelBook) {
        return nullptr;
    }
    if (sheetName.isEmpty()) {
        return getDispatchProp(excelBook, L"ActiveSheet");
    }
    IDispatch* sheets = getDispatchProp(excelBook, L"Worksheets");
    if (!sheets) {
        return nullptr;
    }
    VARIANT arg = makeBstrVariant(sheetName);
    IDispatch* sheet = getDispatchProp(sheets, L"Item", { arg });
    VariantClear(&arg);
    sheets->Release();
    return sheet;
}
#endif

} // namespace

OfficeAutomator::~OfficeAutomator()
{
    closeExcel(false);
    closeWord(false);
}

// -------------------------------------------------------------------------
// 1. Direct .xlsx File Engine (QXlsx)
// -------------------------------------------------------------------------

bool OfficeAutomator::isXlsxFileSupported()
{
#if defined(MASIAUTO_HAS_QXLSX) && MASIAUTO_HAS_QXLSX
    return true;
#else
    return false;
#endif
}

QStringList OfficeAutomator::xlsxListSheets(const QString& filePath, QString* outError)
{
#if defined(MASIAUTO_HAS_QXLSX) && MASIAUTO_HAS_QXLSX
    if (!QFileInfo::exists(filePath)) {
        if (outError) *outError = QStringLiteral("File does not exist: %1").arg(filePath);
        return {};
    }
    QXlsx::Document xlsx(filePath);
    if (!xlsx.load()) {
        if (outError) *outError = QStringLiteral("Failed to load .xlsx file: %1").arg(filePath);
        return {};
    }
    return xlsx.sheetNames();
#else
    Q_UNUSED(filePath);
    if (outError) *outError = QStringLiteral("QXlsx support is disabled in this build.");
    return {};
#endif
}

bool OfficeAutomator::xlsxGetSheetDimensions(const QString& filePath,
                                             const QString& sheetName,
                                             int* outRows,
                                             int* outCols,
                                             QString* outError)
{
    if (outRows) *outRows = 0;
    if (outCols) *outCols = 0;
#if defined(MASIAUTO_HAS_QXLSX) && MASIAUTO_HAS_QXLSX
    if (!QFileInfo::exists(filePath)) {
        if (outError) *outError = QStringLiteral("File does not exist: %1").arg(filePath);
        return false;
    }
    QXlsx::Document xlsx(filePath);
    if (!xlsx.load()) {
        if (outError) *outError = QStringLiteral("Failed to load .xlsx file: %1").arg(filePath);
        return false;
    }
    if (!sheetName.isEmpty() && !xlsx.selectSheet(sheetName)) {
        if (outError) *outError = QStringLiteral("Sheet '%1' not found.").arg(sheetName);
        return false;
    }
    const QXlsx::CellRange dim = xlsx.dimension();
    if (dim.isValid()) {
        if (outRows) *outRows = dim.lastRow();
        if (outCols) *outCols = dim.lastColumn();
    }
    return true;
#else
    Q_UNUSED(filePath);
    Q_UNUSED(sheetName);
    if (outError) *outError = QStringLiteral("QXlsx support is disabled in this build.");
    return false;
#endif
}

QList<QVariantList> OfficeAutomator::xlsxReadRange(const QString& filePath,
                                                   const QString& sheetName,
                                                   int startRow,
                                                   int startCol,
                                                   int endRow,
                                                   int endCol,
                                                   QString* outError)
{
    QList<QVariantList> rows;
#if defined(MASIAUTO_HAS_QXLSX) && MASIAUTO_HAS_QXLSX
    if (!QFileInfo::exists(filePath)) {
        if (outError) *outError = QStringLiteral("File does not exist: %1").arg(filePath);
        return rows;
    }
    QXlsx::Document xlsx(filePath);
    if (!xlsx.load()) {
        if (outError) *outError = QStringLiteral("Failed to load .xlsx file: %1").arg(filePath);
        return rows;
    }
    if (!sheetName.isEmpty() && !xlsx.selectSheet(sheetName)) {
        if (outError) *outError = QStringLiteral("Sheet '%1' not found.").arg(sheetName);
        return rows;
    }

    const int r0 = std::max(1, startRow);
    const int c0 = std::max(1, startCol);
    const int r1 = std::max(r0, endRow);
    const int c1 = std::max(c0, endCol);

    for (int r = r0; r <= r1; ++r) {
        QVariantList rowVals;
        rowVals.reserve(c1 - c0 + 1);
        for (int c = c0; c <= c1; ++c) {
            rowVals.append(xlsx.read(r, c));
        }
        rows.append(rowVals);
    }
#else
    Q_UNUSED(filePath);
    Q_UNUSED(sheetName);
    Q_UNUSED(startRow);
    Q_UNUSED(startCol);
    Q_UNUSED(endRow);
    Q_UNUSED(endCol);
    if (outError) *outError = QStringLiteral("QXlsx support is disabled in this build.");
#endif
    return rows;
}

QJsonArray OfficeAutomator::xlsxReadRangeJson(const QString& filePath,
                                              const QString& sheetName,
                                              int startRow,
                                              int startCol,
                                              int endRow,
                                              int endCol,
                                              QString* outError)
{
    QJsonArray out;
    const QList<QVariantList> rows = xlsxReadRange(filePath, sheetName, startRow, startCol, endRow, endCol, outError);
    for (const QVariantList& r : rows) {
        QJsonArray rowArr;
        for (const QVariant& cell : r) {
            if (!cell.isValid() || cell.isNull()) {
                rowArr.append(QJsonValue(QJsonValue::Null));
            } else if (cell.type() == QVariant::Bool) {
                rowArr.append(cell.toBool());
            } else if (cell.type() == QVariant::Int || cell.type() == QVariant::LongLong) {
                rowArr.append(cell.toLongLong());
            } else if (cell.type() == QVariant::Double) {
                rowArr.append(cell.toDouble());
            } else {
                rowArr.append(cell.toString());
            }
        }
        out.append(rowArr);
    }
    return out;
}

bool OfficeAutomator::xlsxWriteCell(const QString& filePath,
                                    const QString& sheetName,
                                    int row,
                                    int col,
                                    const QVariant& value,
                                    QString* outError)
{
    return xlsxWriteRange(filePath, sheetName, row, col, { { value } }, outError);
}

bool OfficeAutomator::xlsxWriteRange(const QString& filePath,
                                     const QString& sheetName,
                                     int startRow,
                                     int startCol,
                                     const QList<QVariantList>& rows,
                                     QString* outError)
{
#if defined(MASIAUTO_HAS_QXLSX) && MASIAUTO_HAS_QXLSX
    if (rows.isEmpty()) {
        return true;
    }
    const QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());

    QXlsx::Document xlsx(filePath);
    if (fi.exists() && !xlsx.load()) {
        if (outError) *outError = QStringLiteral("Failed to load existing .xlsx file: %1").arg(filePath);
        return false;
    }

    if (!sheetName.isEmpty()) {
        if (!xlsx.sheetNames().contains(sheetName)) {
            xlsx.addSheet(sheetName);
        }
        xlsx.selectSheet(sheetName);
    }

    const int r0 = std::max(1, startRow);
    const int c0 = std::max(1, startCol);
    for (int r = 0; r < rows.size(); ++r) {
        const QVariantList& rowVals = rows[r];
        for (int c = 0; c < rowVals.size(); ++c) {
            xlsx.write(r0 + r, c0 + c, rowVals[c]);
        }
    }

    if (!xlsx.saveAs(filePath)) {
        if (outError) *outError = QStringLiteral("Failed to save .xlsx file: %1").arg(filePath);
        return false;
    }
    return true;
#else
    Q_UNUSED(filePath);
    Q_UNUSED(sheetName);
    Q_UNUSED(startRow);
    Q_UNUSED(startCol);
    Q_UNUSED(rows);
    if (outError) *outError = QStringLiteral("QXlsx support is disabled in this build.");
    return false;
#endif
}

// -------------------------------------------------------------------------
// 2. Live / Background Excel COM Automation (IDispatch)
// -------------------------------------------------------------------------

bool OfficeAutomator::isExcelComAvailable()
{
#ifdef _WIN32
    ScopedComInit com;
    if (!com.isOk()) return false;
    CLSID clsid{};
    return SUCCEEDED(CLSIDFromProgID(L"Excel.Application", &clsid));
#else
    return false;
#endif
}

bool OfficeAutomator::attachRunningExcel()
{
#ifdef _WIN32
    closeExcel(false);
    ScopedComInit com;
    if (!com.isOk()) {
        m_lastError = QStringLiteral("COM initialization failed.");
        return false;
    }
    CLSID clsid{};
    if (FAILED(CLSIDFromProgID(L"Excel.Application", &clsid))) {
        m_lastError = QStringLiteral("Excel.Application ProgID not registered.");
        return false;
    }
    IUnknown* unk = nullptr;
    if (FAILED(GetActiveObject(clsid, nullptr, &unk)) || !unk) {
        m_lastError = QStringLiteral("No running Excel instance found.");
        return false;
    }
    IDispatch* app = nullptr;
    const HRESULT hr = unk->QueryInterface(IID_IDispatch, reinterpret_cast<void**>(&app));
    unk->Release();
    if (FAILED(hr) || !app) {
        m_lastError = QStringLiteral("Failed to query Excel IDispatch.");
        return false;
    }
    IDispatch* book = getDispatchProp(app, L"ActiveWorkbook");
    if (!book) {
        app->Release();
        m_lastError = QStringLiteral("Running Excel has no active workbook.");
        return false;
    }
    m_excelApp = app;
    m_excelBook = book;
    m_excelOwnedByUs = false;
    return true;
#else
    m_lastError = QStringLiteral("Excel COM automation is Windows-only.");
    return false;
#endif
}

bool OfficeAutomator::openExcelWorkbook(const QString& filePath, bool visible, bool attachIfRunning)
{
#ifdef _WIN32
    closeExcel(false);
    ScopedComInit com;
    if (!com.isOk()) {
        m_lastError = QStringLiteral("COM initialization failed.");
        return false;
    }

    CLSID clsid{};
    if (FAILED(CLSIDFromProgID(L"Excel.Application", &clsid))) {
        m_lastError = QStringLiteral("Microsoft Excel is not installed (ProgID not found).");
        return false;
    }

    IDispatch* app = nullptr;
    bool owned = false;

    if (attachIfRunning) {
        IUnknown* unk = nullptr;
        if (SUCCEEDED(GetActiveObject(clsid, nullptr, &unk)) && unk) {
            unk->QueryInterface(IID_IDispatch, reinterpret_cast<void**>(&app));
            unk->Release();
        }
    }

    if (!app) {
        const HRESULT hr = CoCreateInstance(clsid, nullptr, CLSCTX_LOCAL_SERVER, IID_IDispatch,
                                            reinterpret_cast<void**>(&app));
        if (FAILED(hr) || !app) {
            m_lastError = QStringLiteral("Failed to start Excel.Application COM server.");
            return false;
        }
        owned = true;
        VARIANT visVar = makeBoolVariant(visible);
        comInvoke(app, DISPATCH_PROPERTYPUT, nullptr, L"Visible", { visVar });
        VariantClear(&visVar);

        VARIANT alertVar = makeBoolVariant(false);
        comInvoke(app, DISPATCH_PROPERTYPUT, nullptr, L"DisplayAlerts", { alertVar });
        VariantClear(&alertVar);
    }

    IDispatch* workbooks = getDispatchProp(app, L"Workbooks");
    if (!workbooks) {
        if (owned) comInvoke(app, DISPATCH_METHOD, nullptr, L"Quit");
        app->Release();
        m_lastError = QStringLiteral("Failed to access Excel.Workbooks.");
        return false;
    }

    IDispatch* book = nullptr;
    if (QFileInfo::exists(filePath)) {
        VARIANT pathVar = makeBstrVariant(QDir::toNativeSeparators(QFileInfo(filePath).absoluteFilePath()));
        book = getDispatchProp(workbooks, L"Open", { pathVar });
        VariantClear(&pathVar);
    } else {
        book = getDispatchProp(workbooks, L"Add");
        if (book && !filePath.isEmpty()) {
            const QFileInfo fi(filePath);
            QDir().mkpath(fi.absolutePath());
            VARIANT pathVar = makeBstrVariant(QDir::toNativeSeparators(fi.absoluteFilePath()));
            comInvoke(book, DISPATCH_METHOD, nullptr, L"SaveAs", { pathVar });
            VariantClear(&pathVar);
        }
    }
    workbooks->Release();

    if (!book) {
        if (owned) comInvoke(app, DISPATCH_METHOD, nullptr, L"Quit");
        app->Release();
        m_lastError = QStringLiteral("Failed to open/create Excel workbook: %1").arg(filePath);
        return false;
    }

    m_excelApp = app;
    m_excelBook = book;
    m_excelOwnedByUs = owned;
    return true;
#else
    Q_UNUSED(filePath);
    Q_UNUSED(visible);
    Q_UNUSED(attachIfRunning);
    m_lastError = QStringLiteral("Excel COM automation is Windows-only.");
    return false;
#endif
}

QStringList OfficeAutomator::excelListSheets()
{
    QStringList out;
#ifdef _WIN32
    if (!m_excelBook) return out;
    ScopedComInit com;
    auto* book = static_cast<IDispatch*>(m_excelBook);
    IDispatch* sheets = getDispatchProp(book, L"Worksheets");
    if (!sheets) return out;

    VARIANT countVar;
    VariantInit(&countVar);
    if (SUCCEEDED(comInvoke(sheets, DISPATCH_PROPERTYGET, &countVar, L"Count"))) {
        const int count = comVariantToQVariant(countVar).toInt();
        for (int i = 1; i <= count; ++i) {
            VARIANT idxVar = makeIntVariant(i);
            IDispatch* sheet = getDispatchProp(sheets, L"Item", { idxVar });
            VariantClear(&idxVar);
            if (sheet) {
                VARIANT nameVar;
                VariantInit(&nameVar);
                if (SUCCEEDED(comInvoke(sheet, DISPATCH_PROPERTYGET, &nameVar, L"Name"))) {
                    out.append(comVariantToQVariant(nameVar).toString());
                    VariantClear(&nameVar);
                }
                sheet->Release();
            }
        }
    }
    VariantClear(&countVar);
    sheets->Release();
#endif
    return out;
}

QVariant OfficeAutomator::excelReadCell(const QString& sheetName, const QString& cellA1)
{
#ifdef _WIN32
    if (!m_excelBook) {
        m_lastError = QStringLiteral("No Excel workbook is currently open.");
        return QVariant();
    }
    ScopedComInit com;
    IDispatch* sheet = resolveExcelSheet(static_cast<IDispatch*>(m_excelBook), sheetName);
    if (!sheet) {
        m_lastError = QStringLiteral("Excel sheet not found: '%1'").arg(sheetName);
        return QVariant();
    }

    VARIANT cellVar = makeBstrVariant(cellA1);
    IDispatch* range = getDispatchProp(sheet, L"Range", { cellVar });
    VariantClear(&cellVar);
    sheet->Release();
    if (!range) {
        m_lastError = QStringLiteral("Invalid Excel cell range: '%1'").arg(cellA1);
        return QVariant();
    }

    VARIANT valVar;
    VariantInit(&valVar);
    QVariant result;
    if (SUCCEEDED(comInvoke(range, DISPATCH_PROPERTYGET, &valVar, L"Value"))) {
        result = comVariantToQVariant(valVar);
        VariantClear(&valVar);
    }
    range->Release();
    return result;
#else
    Q_UNUSED(sheetName);
    Q_UNUSED(cellA1);
    return QVariant();
#endif
}

bool OfficeAutomator::excelWriteCell(const QString& sheetName, const QString& cellA1, const QVariant& value)
{
#ifdef _WIN32
    if (!m_excelBook) {
        m_lastError = QStringLiteral("No Excel workbook is currently open.");
        return false;
    }
    ScopedComInit com;
    IDispatch* sheet = resolveExcelSheet(static_cast<IDispatch*>(m_excelBook), sheetName);
    if (!sheet) {
        m_lastError = QStringLiteral("Excel sheet not found: '%1'").arg(sheetName);
        return false;
    }

    VARIANT cellVar = makeBstrVariant(cellA1);
    IDispatch* range = getDispatchProp(sheet, L"Range", { cellVar });
    VariantClear(&cellVar);
    sheet->Release();
    if (!range) return false;

    VARIANT valVar = qVariantToComVariant(value);
    const HRESULT hr = comInvoke(range, DISPATCH_PROPERTYPUT, nullptr, L"Value", { valVar });
    VariantClear(&valVar);
    range->Release();
    return SUCCEEDED(hr);
#else
    Q_UNUSED(sheetName);
    Q_UNUSED(cellA1);
    Q_UNUSED(value);
    return false;
#endif
}

QJsonArray OfficeAutomator::excelReadRangeJson(const QString& sheetName, const QString& rangeA1)
{
    QJsonArray rows;
#ifdef _WIN32
    if (!m_excelBook) return rows;
    ScopedComInit com;
    IDispatch* sheet = resolveExcelSheet(static_cast<IDispatch*>(m_excelBook), sheetName);
    if (!sheet) return rows;

    VARIANT rangeArg = makeBstrVariant(rangeA1);
    IDispatch* range = getDispatchProp(sheet, L"Range", { rangeArg });
    VariantClear(&rangeArg);
    sheet->Release();
    if (!range) return rows;

    VARIANT valVar;
    VariantInit(&valVar);
    if (SUCCEEDED(comInvoke(range, DISPATCH_PROPERTYGET, &valVar, L"Value"))) {
        if ((valVar.vt & VT_ARRAY) && valVar.parray) {
            SAFEARRAY* psa = valVar.parray;
            LONG rLow = 0, rHigh = -1, cLow = 0, cHigh = -1;
            if (SafeArrayGetDim(psa) == 2 &&
                SUCCEEDED(SafeArrayGetLBound(psa, 1, &rLow)) &&
                SUCCEEDED(SafeArrayGetUBound(psa, 1, &rHigh)) &&
                SUCCEEDED(SafeArrayGetLBound(psa, 2, &cLow)) &&
                SUCCEEDED(SafeArrayGetUBound(psa, 2, &cHigh))) {
                for (LONG r = rLow; r <= rHigh; ++r) {
                    QJsonArray rowArr;
                    for (LONG c = cLow; c <= cHigh; ++c) {
                        LONG idx[2] = { r, c };
                        VARIANT cell;
                        VariantInit(&cell);
                        if (SUCCEEDED(SafeArrayGetElement(psa, idx, &cell))) {
                            rowArr.append(qVariantToJsonValue(comVariantToQVariant(cell)));
                            VariantClear(&cell);
                        } else {
                            rowArr.append(QJsonValue(QJsonValue::Null));
                        }
                    }
                    rows.append(rowArr);
                }
            }
        } else {
            QJsonArray singleRow;
            singleRow.append(qVariantToJsonValue(comVariantToQVariant(valVar)));
            rows.append(singleRow);
        }
        VariantClear(&valVar);
    }
    range->Release();
#else
    Q_UNUSED(sheetName);
    Q_UNUSED(rangeA1);
#endif
    return rows;
}

bool OfficeAutomator::excelWriteRangeJson(const QString& sheetName, const QString& topLeftA1, const QJsonArray& rows)
{
#ifdef _WIN32
    if (!m_excelBook || rows.isEmpty()) return false;
    int maxCols = 0;
    for (const QJsonValue& r : rows) {
        maxCols = std::max(maxCols, r.toArray().size());
    }
    if (maxCols <= 0) return false;

    ScopedComInit com;
    IDispatch* sheet = resolveExcelSheet(static_cast<IDispatch*>(m_excelBook), sheetName);
    if (!sheet) return false;

    VARIANT cellArg = makeBstrVariant(topLeftA1);
    IDispatch* topLeft = getDispatchProp(sheet, L"Range", { cellArg });
    VariantClear(&cellArg);
    sheet->Release();
    if (!topLeft) return false;

    VARIANT rArg = makeIntVariant(rows.size());
    VARIANT cArg = makeIntVariant(maxCols);
    IDispatch* targetRange = getDispatchProp(topLeft, L"Resize", { rArg, cArg });
    VariantClear(&rArg);
    VariantClear(&cArg);
    topLeft->Release();
    if (!targetRange) return false;

    SAFEARRAYBOUND bounds[2]{};
    bounds[0].lLbound = 0;
    bounds[0].cElements = static_cast<ULONG>(rows.size());
    bounds[1].lLbound = 0;
    bounds[1].cElements = static_cast<ULONG>(maxCols);

    SAFEARRAY* psa = SafeArrayCreate(VT_VARIANT, 2, bounds);
    if (!psa) {
        targetRange->Release();
        return false;
    }

    for (LONG r = 0; r < rows.size(); ++r) {
        const QJsonArray rowArr = rows.at(static_cast<int>(r)).toArray();
        for (LONG c = 0; c < maxCols; ++c) {
            LONG idx[2] = { r, c };
            const QJsonValue jv = (c < rowArr.size()) ? rowArr.at(static_cast<int>(c)) : QJsonValue(QJsonValue::Null);
            VARIANT v = qVariantToComVariant(jsonValueToQVariant(jv));
            SafeArrayPutElement(psa, idx, &v);
            VariantClear(&v);
        }
    }

    VARIANT arrVar;
    VariantInit(&arrVar);
    arrVar.vt = VT_ARRAY | VT_VARIANT;
    arrVar.parray = psa;

    const HRESULT hr = comInvoke(targetRange, DISPATCH_PROPERTYPUT, nullptr, L"Value", { arrVar });
    VariantClear(&arrVar); // destroys psa
    targetRange->Release();
    return SUCCEEDED(hr);
#else
    Q_UNUSED(sheetName);
    Q_UNUSED(topLeftA1);
    Q_UNUSED(rows);
    return false;
#endif
}

bool OfficeAutomator::excelSaveWorkbook()
{
#ifdef _WIN32
    if (!m_excelBook) return false;
    ScopedComInit com;
    return SUCCEEDED(comInvoke(static_cast<IDispatch*>(m_excelBook), DISPATCH_METHOD, nullptr, L"Save"));
#else
    return false;
#endif
}

void OfficeAutomator::closeExcel(bool saveChanges)
{
#ifdef _WIN32
    if (!m_excelApp && !m_excelBook) return;
    ScopedComInit com;
    if (m_excelBook) {
        auto* book = static_cast<IDispatch*>(m_excelBook);
        if (saveChanges) {
            comInvoke(book, DISPATCH_METHOD, nullptr, L"Save");
        }
        if (m_excelOwnedByUs) {
            VARIANT saveVar = makeBoolVariant(saveChanges);
            comInvoke(book, DISPATCH_METHOD, nullptr, L"Close", { saveVar });
            VariantClear(&saveVar);
        }
        book->Release();
        m_excelBook = nullptr;
    }
    if (m_excelApp) {
        auto* app = static_cast<IDispatch*>(m_excelApp);
        if (m_excelOwnedByUs) {
            comInvoke(app, DISPATCH_METHOD, nullptr, L"Quit");
        }
        app->Release();
        m_excelApp = nullptr;
    }
    m_excelOwnedByUs = false;
#else
    Q_UNUSED(saveChanges);
#endif
}

// -------------------------------------------------------------------------
// 3. Live / Background Word COM Automation (IDispatch)
// -------------------------------------------------------------------------

bool OfficeAutomator::isWordComAvailable()
{
#ifdef _WIN32
    ScopedComInit com;
    if (!com.isOk()) return false;
    CLSID clsid{};
    return SUCCEEDED(CLSIDFromProgID(L"Word.Application", &clsid));
#else
    return false;
#endif
}

bool OfficeAutomator::openWordDocument(const QString& filePath, bool visible)
{
#ifdef _WIN32
    closeWord(false);
    ScopedComInit com;
    if (!com.isOk()) {
        m_lastError = QStringLiteral("COM initialization failed.");
        return false;
    }

    CLSID clsid{};
    if (FAILED(CLSIDFromProgID(L"Word.Application", &clsid))) {
        m_lastError = QStringLiteral("Microsoft Word is not installed (ProgID not found).");
        return false;
    }

    IDispatch* app = nullptr;
    if (FAILED(CoCreateInstance(clsid, nullptr, CLSCTX_LOCAL_SERVER, IID_IDispatch,
                                reinterpret_cast<void**>(&app))) || !app) {
        m_lastError = QStringLiteral("Failed to start Word.Application COM server.");
        return false;
    }

    VARIANT visVar = makeBoolVariant(visible);
    comInvoke(app, DISPATCH_PROPERTYPUT, nullptr, L"Visible", { visVar });
    VariantClear(&visVar);

    IDispatch* docs = getDispatchProp(app, L"Documents");
    if (!docs) {
        comInvoke(app, DISPATCH_METHOD, nullptr, L"Quit");
        app->Release();
        return false;
    }

    IDispatch* doc = nullptr;
    if (QFileInfo::exists(filePath)) {
        VARIANT pathVar = makeBstrVariant(QDir::toNativeSeparators(QFileInfo(filePath).absoluteFilePath()));
        doc = getDispatchProp(docs, L"Open", { pathVar });
        VariantClear(&pathVar);
    } else {
        doc = getDispatchProp(docs, L"Add");
        if (doc && !filePath.isEmpty()) {
            const QFileInfo fi(filePath);
            QDir().mkpath(fi.absolutePath());
            VARIANT pathVar = makeBstrVariant(QDir::toNativeSeparators(fi.absoluteFilePath()));
            comInvoke(doc, DISPATCH_METHOD, nullptr, L"SaveAs2", { pathVar });
            VariantClear(&pathVar);
        }
    }
    docs->Release();

    if (!doc) {
        comInvoke(app, DISPATCH_METHOD, nullptr, L"Quit");
        app->Release();
        m_lastError = QStringLiteral("Failed to open/create Word document: %1").arg(filePath);
        return false;
    }

    m_wordApp = app;
    m_wordDoc = doc;
    m_wordOwnedByUs = true;
    return true;
#else
    Q_UNUSED(filePath);
    Q_UNUSED(visible);
    m_lastError = QStringLiteral("Word COM automation is Windows-only.");
    return false;
#endif
}

QString OfficeAutomator::wordReadAllText()
{
#ifdef _WIN32
    if (!m_wordDoc) return QString();
    ScopedComInit com;
    IDispatch* content = getDispatchProp(static_cast<IDispatch*>(m_wordDoc), L"Content");
    if (!content) return QString();
    VARIANT txtVar;
    VariantInit(&txtVar);
    QString text;
    if (SUCCEEDED(comInvoke(content, DISPATCH_PROPERTYGET, &txtVar, L"Text"))) {
        text = comVariantToQVariant(txtVar).toString();
        VariantClear(&txtVar);
    }
    content->Release();
    return text;
#else
    return QString();
#endif
}

bool OfficeAutomator::wordAppendParagraph(const QString& text)
{
#ifdef _WIN32
    if (!m_wordDoc) return false;
    ScopedComInit com;
    IDispatch* content = getDispatchProp(static_cast<IDispatch*>(m_wordDoc), L"Content");
    if (!content) return false;
    VARIANT txtVar = makeBstrVariant(text + QStringLiteral("\r"));
    const HRESULT hr = comInvoke(content, DISPATCH_METHOD, nullptr, L"InsertAfter", { txtVar });
    VariantClear(&txtVar);
    content->Release();
    return SUCCEEDED(hr);
#else
    Q_UNUSED(text);
    return false;
#endif
}

bool OfficeAutomator::wordReplaceText(const QString& findText, const QString& replaceWith)
{
#ifdef _WIN32
    if (!m_wordDoc) return false;
    ScopedComInit com;
    IDispatch* content = getDispatchProp(static_cast<IDispatch*>(m_wordDoc), L"Content");
    if (!content) return false;
    IDispatch* findObj = getDispatchProp(content, L"Find");
    content->Release();
    if (!findObj) return false;

    comInvoke(findObj, DISPATCH_METHOD, nullptr, L"ClearFormatting");
    IDispatch* replObj = getDispatchProp(findObj, L"Replacement");
    if (replObj) {
        comInvoke(replObj, DISPATCH_METHOD, nullptr, L"ClearFormatting");
        VARIANT repVar = makeBstrVariant(replaceWith);
        comInvoke(replObj, DISPATCH_PROPERTYPUT, nullptr, L"Text", { repVar });
        VariantClear(&repVar);
        replObj->Release();
    }

    VARIANT findVar = makeBstrVariant(findText);
    VARIANT vFalse1 = makeBoolVariant(false);
    VARIANT vFalse2 = makeBoolVariant(false);
    VARIANT vFalse3 = makeBoolVariant(false);
    VARIANT vFalse4 = makeBoolVariant(false);
    VARIANT vFalse5 = makeBoolVariant(false);
    VARIANT vTrue = makeBoolVariant(true);
    VARIANT vWrap = makeIntVariant(1); // wdFindContinue = 1
    VARIANT vFalse6 = makeBoolVariant(false);
    VARIANT repVar = makeBstrVariant(replaceWith);
    VARIANT replaceAll = makeIntVariant(2); // wdReplaceAll = 2

    VARIANT res;
    VariantInit(&res);
    const HRESULT hr = comInvoke(findObj, DISPATCH_METHOD, &res, L"Execute",
                                 { findVar, vFalse1, vFalse2, vFalse3, vFalse4, vFalse5,
                                   vTrue, vWrap, vFalse6, repVar, replaceAll });
    VariantClear(&findVar);
    VariantClear(&repVar);

    const bool ok = SUCCEEDED(hr) && comVariantToQVariant(res).toBool();
    VariantClear(&res);
    findObj->Release();
    return ok;
#else
    Q_UNUSED(findText);
    Q_UNUSED(replaceWith);
    return false;
#endif
}

bool OfficeAutomator::wordSaveDocument()
{
#ifdef _WIN32
    if (!m_wordDoc) return false;
    ScopedComInit com;
    return SUCCEEDED(comInvoke(static_cast<IDispatch*>(m_wordDoc), DISPATCH_METHOD, nullptr, L"Save"));
#else
    return false;
#endif
}

void OfficeAutomator::closeWord(bool saveChanges)
{
#ifdef _WIN32
    if (!m_wordApp && !m_wordDoc) return;
    ScopedComInit com;
    if (m_wordDoc) {
        auto* doc = static_cast<IDispatch*>(m_wordDoc);
        if (saveChanges) {
            comInvoke(doc, DISPATCH_METHOD, nullptr, L"Save");
        }
        if (m_wordOwnedByUs) {
            VARIANT saveVar = makeBoolVariant(saveChanges);
            comInvoke(doc, DISPATCH_METHOD, nullptr, L"Close", { saveVar });
            VariantClear(&saveVar);
        }
        doc->Release();
        m_wordDoc = nullptr;
    }
    if (m_wordApp) {
        auto* app = static_cast<IDispatch*>(m_wordApp);
        if (m_wordOwnedByUs) {
            comInvoke(app, DISPATCH_METHOD, nullptr, L"Quit");
        }
        app->Release();
        m_wordApp = nullptr;
    }
    m_wordOwnedByUs = false;
#else
    Q_UNUSED(saveChanges);
#endif
}

} // namespace masiauto
