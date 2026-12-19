#include "game/game_config.h"
#include "game/server_card.h"
#include "game/server_cardzone.h"
#include "game/server_game.h"
#include "game/server_player.h"
#include "libcockatrice/protocol/pb/serverinfo_zone.pb.h"
#include "server_response_containers.h"
#include "server_room.h"
#include "server_test_helpers.h"

#include <QList>
#include <QString>
#include <gtest/gtest.h>
#include <libcockatrice/protocol/pb/command_deck_select.pb.h>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>
#include <libcockatrice/utility/zone_names.h>

namespace
{
QString commanderDeck(const QString &commandersXml, const QString &sideXml = QString())
{
    return QStringLiteral(R"(<?xml version="1.0"?><cockatrice_deck version="1"><deckname>Test</deckname>)") +
           commandersXml +
           QStringLiteral(R"(<zone name="main">)"
                          R"(<card number="1" name="Atraxa, Praetors' Voice"/>)"
                          R"(<card number="1" name="Thrasios, Triton Hero"/>)"
                          R"(<card number="98" name="Forest"/>)"
                          R"(</zone>)") +
           sideXml + QStringLiteral("</cockatrice_deck>");
}

class CommanderSetupZonesTest : public ::testing::Test
{
protected:
    ServerInfo_User user;
    FakeServer server;
    Server_Room room{0, 0, "", "", "", "", false, "", {}, &server};
    GameConfig config;
    Server_Game *game = nullptr;
    Server_Player *player = nullptr;

    void SetUp() override
    {
        user.set_name("test-user");
        config = GameConfig{.creatorInfo = user,
                            .gameId = 1,
                            .description = QString(),
                            .password = QString(),
                            .maxPlayers = 2,
                            .gameTypes = QList<int>(),
                            .onlyBuddies = false,
                            .onlyRegistered = false,
                            .spectatorsAllowed = false,
                            .spectatorsNeedPassword = false,
                            .spectatorsCanTalk = false,
                            .spectatorsSeeEverything = false,
                            .startingLifeTotal = 40,
                            .shareDecklistsOnLoad = false};
        game = new Server_Game(config, &room);
        player = new Server_Player(game, 1, user, false, nullptr);
    }

    void TearDown() override
    {
        delete player;
        delete game;
    }

    void selectDeckAndSetUp(const QString &deckText)
    {
        Command_DeckSelect cmd;
        cmd.set_deck(deckText.toStdString());
        ResponseContainer rc(0);
        GameEventStorage ges;
        ASSERT_EQ(player->cmdDeckSelect(cmd, rc, ges), Response::RespOk);
        player->setupZones();
    }

    Server_CardZone *zone(const char *name) const
    {
        return player->getZones().value(name);
    }

    int countNamed(const Server_CardZone *z, const QString &name) const
    {
        int count = 0;
        for (const Server_Card *card : z->getCards()) {
            if (card->getName() == name) {
                ++count;
            }
        }
        return count;
    }
};
} // namespace

TEST_F(CommanderSetupZonesTest, CommandZoneAlwaysExistsAndIsPublic)
{
    selectDeckAndSetUp(commanderDeck(QString()));
    Server_CardZone *command = zone(ZoneNames::COMMAND);
    ASSERT_NE(command, nullptr);
    EXPECT_EQ(command->getType(), ServerInfo_Zone::PublicZone);
    EXPECT_TRUE(command->getCards().isEmpty());
    EXPECT_EQ(zone(ZoneNames::DECK)->getCards().size(), 100);
}

TEST_F(CommanderSetupZonesTest, CommanderStartsInCommandZone)
{
    selectDeckAndSetUp(
        commanderDeck(QStringLiteral(R"(<commanders><commander>Atraxa, Praetors' Voice</commander></commanders>)")));

    Server_CardZone *command = zone(ZoneNames::COMMAND);
    ASSERT_EQ(command->getCards().size(), 1);
    EXPECT_EQ(command->getCards().first()->getName(), QStringLiteral("Atraxa, Praetors' Voice"));

    Server_CardZone *library = zone(ZoneNames::DECK);
    EXPECT_EQ(library->getCards().size(), 99);
    EXPECT_EQ(countNamed(library, QStringLiteral("Atraxa, Praetors' Voice")), 0);
}

TEST_F(CommanderSetupZonesTest, PartnersBothStartInCommandZone)
{
    selectDeckAndSetUp(commanderDeck(QStringLiteral(R"(<commanders>)"
                                                    R"(<commander>Atraxa, Praetors' Voice</commander>)"
                                                    R"(<commander>Thrasios, Triton Hero</commander>)"
                                                    R"(</commanders>)")));
    EXPECT_EQ(zone(ZoneNames::COMMAND)->getCards().size(), 2);
    EXPECT_EQ(zone(ZoneNames::DECK)->getCards().size(), 98);
}

TEST_F(CommanderSetupZonesTest, CommanderInSideboardIsUsed)
{
    selectDeckAndSetUp(
        commanderDeck(QStringLiteral(R"(<commanders><commander>Kenrith, the Returned King</commander></commanders>)"),
                      QStringLiteral(R"(<zone name="side"><card number="1" name="Kenrith, the Returned King"/></zone>)")));
    EXPECT_EQ(zone(ZoneNames::COMMAND)->getCards().size(), 1);
    EXPECT_TRUE(zone(ZoneNames::SIDEBOARD)->getCards().isEmpty());
    EXPECT_EQ(zone(ZoneNames::DECK)->getCards().size(), 100);
}

TEST_F(CommanderSetupZonesTest, MissingCommanderIsSkipped)
{
    selectDeckAndSetUp(
        commanderDeck(QStringLiteral(R"(<commanders><commander>Not In This Deck</commander></commanders>)")));
    EXPECT_TRUE(zone(ZoneNames::COMMAND)->getCards().isEmpty());
    EXPECT_EQ(zone(ZoneNames::DECK)->getCards().size(), 100);
}
