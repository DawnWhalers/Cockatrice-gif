#ifndef GAME_CONFIG_H
#define GAME_CONFIG_H

#include <QList>
#include <QString>
#include <libcockatrice/protocol/pb/serverinfo_draft.pb.h>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>

struct GameConfig
{
    ServerInfo_User creatorInfo;
    int gameId = -1;
    QString description;
    QString password;
    int maxPlayers = 2;
    QList<int> gameTypes;
    bool onlyBuddies = false;
    bool onlyRegistered = false;
    bool spectatorsAllowed = false;
    bool spectatorsNeedPassword = false;
    bool spectatorsCanTalk = true;
    bool spectatorsSeeEverything = true;
    int startingLifeTotal = 20;
    bool shareDecklistsOnLoad = true;
    bool shufflePlayers = false;
    /// Set for a draft table: players draft first, then build decks from their picks.
    bool isDraft = false;
    ServerInfo_DraftSettings draft{};
};

#endif
