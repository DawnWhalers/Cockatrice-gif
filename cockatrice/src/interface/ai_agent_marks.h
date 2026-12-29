#ifndef AI_AGENT_MARKS_H
#define AI_AGENT_MARKS_H

#include <QColor>
#include <QCoreApplication>
#include <QString>
#include <libcockatrice/protocol/ai_agent_tag.h>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>

/**
 * What the client adds beside the server's "[AI] " tag for accounts the server marks as AI agents:
 * a name color, and a tooltip that names who runs the agent. The tag itself is part of the display
 * name the server sends, so older clients show it too.
 */
namespace AiAgentMarks
{
inline bool isAiAgent(const ServerInfo_User &user)
{
    return AiAgentTag::isAiAgent(user);
}

/// Name color for AI agents, the same cyan as the robot icon.
inline QColor nameColor()
{
    return QColor(8, 145, 178);
}

/// "AI agent run by Andy", or "AI agent" when the server names no operator.
inline QString tooltip(const ServerInfo_User &user)
{
    const QString operatorName = QString::fromStdString(user.ai_operator()).trimmed();
    if (operatorName.isEmpty()) {
        return QCoreApplication::translate("AiAgentMarks", "AI agent");
    }
    return QCoreApplication::translate("AiAgentMarks", "AI agent run by %1").arg(operatorName);
}
} // namespace AiAgentMarks

#endif
