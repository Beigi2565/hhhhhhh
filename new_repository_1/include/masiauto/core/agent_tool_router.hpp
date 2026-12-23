#pragma once

#include "masiauto/core/automation_engine.hpp"
#include "masiauto/platform/com_automator.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace masiauto {

// Unified LLM Agent Tool Router ("Tools Arm").
// Exposes JSON tool schemas and executes tool calls across FileSystem, Excel (.xlsx),
// Generic COM (discovery, OLE/COM TypeInfo tree inspection, batch script execution),
// and OS/Window inspection, returning structured JSON results.
class AgentToolRouter {
public:
    AgentToolRouter() = default;
    ~AgentToolRouter() = default;

    AutomationEngine& engine() { return m_engine; }
    ComAutomator& com() { return m_com; }

    // Returns JSON schema definitions for all available tools (compatible with LLM tool-use APIs).
    static QJsonArray toolSchemas();

    // Executes a named tool with JSON arguments and returns { ok, tool, detail, data, error }.
    QJsonObject executeTool(const QString& toolName, const QJsonObject& args);

private:
    AutomationEngine m_engine;
    ComAutomator m_com;
};

} // namespace masiauto
