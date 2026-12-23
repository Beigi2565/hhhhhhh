#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace masiauto {

// Production Office & Spreadsheet Automation module.
// Combines:
//   1. Direct .xlsx file read/write via QXlsx (no Excel required, no Admin, background-safe)
//   2. Live/Background Windows COM Automation (IDispatch for Excel.Application & Word.Application)
class OfficeAutomator {
public:
    OfficeAutomator() = default;
    ~OfficeAutomator();

    OfficeAutomator(const OfficeAutomator&) = delete;
    OfficeAutomator& operator=(const OfficeAutomator&) = delete;

    QString lastError() const { return m_lastError; }

    // ---------------------------------------------------------------------
    // 1. Direct .xlsx File Engine (via QXlsx - works without Excel open)
    // ---------------------------------------------------------------------
    static bool isXlsxFileSupported();
    static QStringList xlsxListSheets(const QString& filePath, QString* outError = nullptr);
    static bool xlsxGetSheetDimensions(const QString& filePath,
                                       const QString& sheetName,
                                       int* outRows,
                                       int* outCols,
                                       QString* outError = nullptr);
    static QList<QVariantList> xlsxReadRange(const QString& filePath,
                                             const QString& sheetName,
                                             int startRow,
                                             int startCol,
                                             int endRow,
                                             int endCol,
                                             QString* outError = nullptr);
    static QJsonArray xlsxReadRangeJson(const QString& filePath,
                                         const QString& sheetName,
                                         int startRow,
                                         int startCol,
                                         int endRow,
                                         int endCol,
                                         QString* outError = nullptr);
    static bool xlsxWriteCell(const QString& filePath,
                              const QString& sheetName,
                              int row,
                              int col,
                              const QVariant& value,
                              QString* outError = nullptr);
    static bool xlsxWriteRange(const QString& filePath,
                               const QString& sheetName,
                               int startRow,
                               int startCol,
                               const QList<QVariantList>& rows,
                               QString* outError = nullptr);

    // ---------------------------------------------------------------------
    // 2. Live / Background Excel COM Automation (IDispatch, zero ext deps)
    // ---------------------------------------------------------------------
    static bool isExcelComAvailable();
    bool openExcelWorkbook(const QString& filePath, bool visible = false, bool attachIfRunning = true);
    bool attachRunningExcel();
    bool isExcelOpen() const { return m_excelApp != nullptr; }
    QStringList excelListSheets();
    QVariant excelReadCell(const QString& sheetName, const QString& cellA1);
    bool excelWriteCell(const QString& sheetName, const QString& cellA1, const QVariant& value);
    QJsonArray excelReadRangeJson(const QString& sheetName, const QString& rangeA1);
    bool excelWriteRangeJson(const QString& sheetName, const QString& topLeftA1, const QJsonArray& rows);
    bool excelSaveWorkbook();
    void closeExcel(bool saveChanges = false);

    // ---------------------------------------------------------------------
    // 3. Live / Background Word COM Automation (IDispatch, zero ext deps)
    // ---------------------------------------------------------------------
    static bool isWordComAvailable();
    bool openWordDocument(const QString& filePath, bool visible = false);
    QString wordReadAllText();
    bool wordAppendParagraph(const QString& text);
    bool wordReplaceText(const QString& findText, const QString& replaceWith);
    bool wordSaveDocument();
    void closeWord(bool saveChanges = false);

private:
    QString m_lastError;

    // Opaque COM pointers (IDispatch*) managed safely in .cpp
    void* m_excelApp = nullptr;
    void* m_excelBook = nullptr;
    bool m_excelOwnedByUs = false;

    void* m_wordApp = nullptr;
    void* m_wordDoc = nullptr;
    bool m_wordOwnedByUs = false;
};

} // namespace masiauto
