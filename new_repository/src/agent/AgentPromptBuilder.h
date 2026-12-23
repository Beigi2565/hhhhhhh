#pragma once

#include "AgentConfig.h"

#include <QJsonArray>
#include <QString>

namespace masichat {

// Builds the English system instruction for the local Gemini test loop.
// Every optional context section is clearly isolated so it can be toggled off
// or removed cleanly later when migrating to the dedicated agent backend/server.
class AgentPromptBuilder {
public:
    static QString buildSystemInstruction(const AgentConfig &config,
                                          const QJsonArray &toolTrace);

private:
    static QString coreSection(int maxToolSteps);
    static QString jsonActionProtocolSection();
    static QString coordinateStandardSection();
    static QString toolCatalogSection();
    static QString imagePolicySection();
    static QString actionHistorySection(const QJsonArray &toolTrace, int maxItems);
};

} // namespace masichat
