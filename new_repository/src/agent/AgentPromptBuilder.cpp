#include "AgentPromptBuilder.h"

#include <QJsonObject>
#include <QStringList>

namespace masichat {

QString AgentPromptBuilder::buildSystemInstruction(const AgentConfig &config,
                                                   const QJsonArray &toolTrace)
{
    QStringList sections;

    // [CORE_INSTRUCTIONS] - Always active
    sections.append(coreSection(config.maxToolSteps));

    // [JSON_ACTION_PROTOCOL] - Active when NOT using provider-native tool-calling API
    if (config.structuredTextActions) {
        sections.append(jsonActionProtocolSection());
        sections.append(coordinateStandardSection());
    }

    // [TOOL_CATALOG] - Removable block controlled by config.includeToolCatalog
    if (config.includeToolCatalog)
        sections.append(toolCatalogSection());

    // [IMAGE_POLICY] - Removable block controlled by config.includeImagePolicy
    if (config.includeImagePolicy)
        sections.append(imagePolicySection());

    // [RECENT_EXECUTED_ACTIONS] - Removable block controlled by config.includeActionHistory
    if (config.includeActionHistory && config.maxPromptHistoryItems > 0 && !toolTrace.isEmpty())
        sections.append(actionHistorySection(toolTrace, config.maxPromptHistoryItems));

    return sections.join(QStringLiteral("\n\n"));
}

QString AgentPromptBuilder::coreSection(int maxToolSteps)
{
    return QStringLiteral(
               "[CORE_INSTRUCTIONS]\n"
               "You are Masi, a precise desktop and browser automation assistant.\n"
               "Complete the user's request step by step.\n"
               "- Keep every `status_text` concise (max 10 words, matching the user's language).\n"
               "- Never dump raw JSON logs or every internal step in the final user message.\n"
               "- Only emit the final response once the goal is completed or genuinely blocked.\n"
               "- Stay within %1 actions per user request.\n"
               "[/CORE_INSTRUCTIONS]")
        .arg(maxToolSteps);
}

QString AgentPromptBuilder::jsonActionProtocolSection()
{
    return QStringLiteral(
        "[JSON_ACTION_PROTOCOL]\n"
        "Native tool calling is disabled in this mode. You MUST reply with EXACTLY ONE valid JSON object per turn (no markdown fences, no extra prose).\n\n"
        "1) To execute an action:\n"
        "{\"type\":\"action\",\"action\":\"<action_name>\",\"status_text\":\"<short user-facing note>\",\"args\":{...}}\n\n"
        "2) To finish and reply to the user:\n"
        "{\"type\":\"final\",\"message\":\"<clear final message in the user's language>\"}\n\n"
        "After each action, the host executes it locally and sends back a JSON object starting with `TOOL_RESULT:` "
        "(plus the screenshot image directly attached whenever you captured a screenshot).\n"
        "[/JSON_ACTION_PROTOCOL]");
}

QString AgentPromptBuilder::coordinateStandardSection()
{
    return QStringLiteral(
        "[COORDINATE_STANDARD]\n"
        "Whenever you output coordinates for `desktop_click`, `desktop_move`, `browser_click_at`, or `browser_scroll`:\n"
        "- ALWAYS use NORMALIZED coordinates in the range `[0, 1000]` relative to the most recent screenshot:\n"
        "  * `x = 0, y = 0` is the top-left corner of the screenshot.\n"
        "  * `x = 500, y = 500` is the exact center.\n"
        "  * `x = 1000, y = 1000` is the bottom-right corner.\n"
        "- Always aim for the visual CENTER of the button, search box, or input field.\n"
        "- Pass `\"coord_space\": \"normalized_1000\"` inside `args` (this is also the host default).\n"
        "- The host automatically maps `[0..1000]` to the real screen/viewport pixel dimensions (even when screenshots were resized or on multi-monitor setups).\n"
        "- For typing Persian, Unicode, URLs, or multi-line text, ALWAYS use paste mode: `desktop_paste` OR `desktop_type` with `\"usePaste\": true` (or `\"mode\": \"paste\"`).\n"
        "[/COORDINATE_STANDARD]");
}

QString AgentPromptBuilder::toolCatalogSection()
{
    return QStringLiteral(
        "[TOOL_CATALOG]\n"
        "Available action names and key `args`:\n"
        "- Timing:\n"
        "  * `wait_ms`: {\"durationMs\": 100..30000, \"reason\": \"...\"}\n"
        "- Desktop Screen & Input:\n"
        "  * `desktop_capture_screen`: {\"screenIndex\": -1, \"maxWidth\": 1280, \"quality\": 75}\n"
        "  * `desktop_click`: {\"x\": 0..1000, \"y\": 0..1000, \"coord_space\": \"normalized_1000\", \"button\": \"left|right|middle\", \"doubleClick\": false}\n"
        "  * `desktop_move`: {\"x\": 0..1000, \"y\": 0..1000, \"coord_space\": \"normalized_1000\"}\n"
        "  * `desktop_paste`: {\"text\": \"...\", \"pressEnter\": false}  (preferred for Persian/Unicode/long text)\n"
        "  * `desktop_type`: {\"text\": \"...\", \"mode\": \"paste|type\", \"usePaste\": true|false, \"pressEnter\": false}\n"
        "  * `desktop_key`: {\"key\": \"enter|tab|escape|backspace|delete|space|up|down|left|right|home|end|pageup|pagedown\"}\n"
        "  * `desktop_scroll`: {\"deltaY\": -360}\n"
        "  * `uia_inspect_window`: {\"windowTitleContains\": \"...\", \"interactiveOnly\": true, \"maxElements\": 150}\n"
        "- Browser (CDP):\n"
        "  * `browser_launch`: {\"headless\": false, \"width\": 1280, \"height\": 800, \"profileDirectory\": \"Default\"}\n"
        "  * `browser_navigate`: {\"url\": \"https://...\", \"waitMs\": 2500}\n"
        "  * `browser_click_selector`: {\"cssSelector\": \"input[name='q']\"}\n"
        "  * `browser_click_at`: {\"x\": 0..1000, \"y\": 0..1000, \"coord_space\": \"normalized_1000\"}\n"
        "  * `browser_type`: {\"text\": \"...\", \"cssSelector\": \"optional\", \"usePaste\": true|false, \"pressEnter\": true|false}\n"
        "  * `browser_scroll`: {\"deltaY\": -500, \"x\": 500, \"y\": 500, \"coord_space\": \"normalized_1000\"}\n"
        "  * `browser_press_enter`: {}\n"
        "  * `browser_screenshot`: {}\n"
        "  * `browser_eval_js`: {\"expression\": \"document.title\"}\n"
        "  * `browser_close`: {}\n"
        "- Media & User Image Sharing:\n"
        "  * `media_list_images`: {\"folder\": \"all|captures|outgoing\"}\n"
        "  * `media_attach_image`: {\"path\": \"<savedPath>\"}\n"
        "  * `media_delete_image`: {\"path\": \"<path inside media/>\"}\n"
        "- Files, Excel, COM & OS:\n"
        "  * `fs_list_dir`, `fs_read_file`, `fs_write_file`, `fs_replace_text`, `fs_path_info`, `fs_create_folder`, `fs_copy_file`, `fs_move_file`, `fs_delete_path`\n"
        "  * `xlsx_list_sheets`, `xlsx_get_dimensions`, `xlsx_read_range`, `xlsx_write_range`\n"
        "  * `com_discover_progids`, `com_inspect_progid`, `com_inspect_path`, `com_execute_batch`\n"
        "  * `os_capabilities`, `os_list_windows`, `os_launch_app`\n"
        "[/TOOL_CATALOG]");
}

QString AgentPromptBuilder::imagePolicySection()
{
    return QStringLiteral(
        "[IMAGE_POLICY]\n"
        "All captured screenshots are stored under the app media directory:\n"
        "- `%1` (screenshots captured from desktop or browser)\n"
        "- `%2` (outgoing copies prepared for user replies)\n"
        "When you call `browser_screenshot` or `desktop_capture_screen`, the image is returned to you visually "
        "AND saved to disk (`savedPath`).\n"
        "If the user asked to receive, see, or get a screenshot/image in the chat reply, you MUST call "
        "`media_attach_image` with that image's `path` before returning `{\"type\":\"final\",...}`.\n"
        "[/IMAGE_POLICY]")
        .arg(AgentConfig::defaultCapturesDir(), AgentConfig::defaultOutgoingMediaDir());
}

QString AgentPromptBuilder::actionHistorySection(const QJsonArray &toolTrace, int maxItems)
{
    const int total = toolTrace.size();
    const int start = (total > maxItems) ? (total - maxItems) : 0;

    QStringList lines;
    lines.append(QStringLiteral("[RECENT_EXECUTED_ACTIONS]"));
    lines.append(QStringLiteral("Summary of the last %1 executed actions (oldest to newest):").arg(total - start));

    for (int i = start; i < total; ++i) {
        const QJsonObject entry = toolTrace.at(i).toObject();
        const QString tool = entry.value(QStringLiteral("tool")).toString();
        const bool ok = entry.value(QStringLiteral("ok")).toBool(false);
        const QString detail = entry.value(QStringLiteral("detail")).toString();
        const QString error = entry.value(QStringLiteral("error")).toString();
        const QString imagePath = entry.value(QStringLiteral("imagePath")).toString();

        QString line = QStringLiteral("%1. %2 [%3]")
                           .arg(i + 1)
                           .arg(tool, ok ? QStringLiteral("OK") : QStringLiteral("FAIL"));
        if (!ok && !error.isEmpty())
            line += QStringLiteral(" — %1").arg(error.left(140));
        else if (!detail.isEmpty())
            line += QStringLiteral(" — %1").arg(detail.left(140));
        if (!imagePath.isEmpty())
            line += QStringLiteral(" (image: %1)").arg(imagePath);

        lines.append(line);
    }

    lines.append(QStringLiteral("[/RECENT_EXECUTED_ACTIONS]"));
    return lines.join(QLatin1Char('\n'));
}

} // namespace masichat
