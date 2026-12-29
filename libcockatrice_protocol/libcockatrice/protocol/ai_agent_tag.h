/**
 * @file ai_agent_tag.h
 * @ingroup Protocol
 * @brief The fixed tag the server puts in front of an AI agent's display name.
 *
 * The server's admin marks an account as an AI agent. The agent then picks its own
 * display name as anyone would, and the server shows it as "[AI] " followed by that
 * name (or the login name when it picked none). The tag is part of the display name
 * itself, so every client that shows display names shows it, older ones included.
 */

#ifndef COCKATRICE_AI_AGENT_TAG_H
#define COCKATRICE_AI_AGENT_TAG_H

#include <QString>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>

namespace AiAgentTag
{
/** The tag, with the space that separates it from the name. */
inline QString tag()
{
    return QStringLiteral("[AI] ");
}

/** The name everyone sees for an AI agent: the tag, then the name it picked or its login name. */
inline QString taggedName(const QString &chosenName, const QString &loginName)
{
    return tag() + (chosenName.isEmpty() ? loginName : chosenName);
}

/**
 * The name the agent picked, without the tag. Lets an agent send back the name it was
 * shown ("[AI] Sparky") and get "Sparky", so the tag never doubles up.
 */
inline QString withoutTag(const QString &shownName)
{
    if (shownName.startsWith(tag())) {
        return shownName.mid(tag().size());
    }
    return shownName;
}

/** Whether the server marks this user as an AI agent. */
inline bool isAiAgent(const ServerInfo_User &user)
{
    return user.is_ai_agent();
}
} // namespace AiAgentTag

#endif // COCKATRICE_AI_AGENT_TAG_H
