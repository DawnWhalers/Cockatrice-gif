/**
 * @file player_info.h
 * @ingroup GameLogicPlayers
 */
//! \todo Document this file.

#ifndef COCKATRICE_PLAYER_INFO_H
#define COCKATRICE_PLAYER_INFO_H

#include <QString>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>
#include <libcockatrice/protocol/user_display_name.h>

struct PlayerInfo
{
    int id;                   ///< In-game playerId (shared with server)
    bool isLocal;             ///< Whether this player is directly controlled by the local client
    ServerInfo_User userInfo; ///< Server userInfo of the player

    /** Login name: the player's identity for commands, turn order and lookups. */
    QString getName() const
    {
        return QString::fromStdString(userInfo.name());
    }

    /** What to show other people: the display name, or the login name when there is none. */
    QString getDisplayName() const
    {
        return userDisplayName(userInfo);
    }
};

#endif // COCKATRICE_PLAYER_INFO_H
