// Tests for a draft table on the server: starting, picking, clocks, leaving,
// what each seat may see, deck checks and the join rules.

#include "game/draft/server_draft_card_source.h"
#include "game/draft/server_draft_controller.h"
#include "game/game_config.h"
#include "game/server_abstract_player.h"
#include "game/server_game.h"
#include "movecard_tests/server_test_helpers.h"
#include "server_abstractuserinterface.h"
#include "server_response_containers.h"
#include "server_room.h"

#include <QCoreApplication>
#include <QTextStream>
#include <QTimer>
#include <gtest/gtest.h>
#include <libcockatrice/deck_list/deck_list.h>
#include <libcockatrice/protocol/pb/command_deck_select.pb.h>
#include <libcockatrice/protocol/pb/command_draft.pb.h>
#include <libcockatrice/protocol/pb/command_ready_start.pb.h>
#include <libcockatrice/protocol/pb/event_draft_state.pb.h>
#include <libcockatrice/protocol/pb/game_event_container.pb.h>
#include <libcockatrice/protocol/pb/room_commands.pb.h>
#include <libcockatrice/protocol/pb/serverinfo_gametype.pb.h>
#include <libcockatrice/protocol/pb/serverinfo_room.pb.h>
#include <libcockatrice/rng/rng_abstract.h>
#include <memory>

namespace
{
class SeededRng : public RNG_Abstract
{
    quint64 state = 42;
    unsigned int rand(int min, int max) override
    {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<unsigned>(min + static_cast<int>((state >> 33) % static_cast<quint64>(max - min + 1)));
    }
};

/// A connected client that keeps the last draft state it was sent.
class User : public Server_AbstractUserInterface
{
public:
    Event_DraftState lastDraft;
    int draftEvents = 0;

    User(Server *server, const char *name, bool draftClient = true) : Server_AbstractUserInterface(server)
    {
        ServerInfo_User info;
        info.set_name(name);
        setUserInfo(info);
        if (draftClient) {
            setClientFeatures({QStringLiteral("draft_v1")});
        }
    }
    int getLastCommandTime() const override
    {
        return 0;
    }
    bool addSaidMessageSize(int) override
    {
        return true;
    }
    void sendProtocolItem(const Response &) override
    {
    }
    void sendProtocolItem(const SessionEvent &) override
    {
    }
    void sendProtocolItem(const RoomEvent &) override
    {
    }
    void sendProtocolItem(const GameEventContainer &cont) override
    {
        for (const auto &event : cont.event_list()) {
            if (event.HasExtension(Event_DraftState::ext)) {
                lastDraft = event.GetExtension(Event_DraftState::ext);
                ++draftEvents;
            }
        }
    }
};

/// Answers fetches a moment later, like the network would.
class FakeCardSource : public Server_DraftCardSource
{
public:
    DraftCubeList cube;
    QString cubeError;
    QHash<QString, QList<DraftCardData>> sets;
    QStringList asked;

    void fetchCubeCobra(const QString &cubeId, QObject *context, CubeCallback callback) override
    {
        asked.append("cube:" + cubeId);
        auto answer = cube;
        auto error = cubeError;
        QTimer::singleShot(0, context, [callback, answer, error]() { callback(answer, error); });
    }
    void fetchSet(const QString &setCode, QObject *context, SetCallback callback) override
    {
        asked.append("set:" + setCode);
        const bool known = sets.contains(setCode);
        auto cards = sets.value(setCode);
        QTimer::singleShot(0, context, [callback, cards, known, setCode]() {
            callback(cards, known ? QString() : QStringLiteral("No set %1").arg(setCode));
        });
    }
};

QString cubeText(int cards, int commanders = 0)
{
    QString text;
    for (int i = 0; i < cards; ++i) {
        text += QStringLiteral("Card %1\n").arg(i);
    }
    if (commanders > 0) {
        text += "[Commanders]\n";
        for (int i = 0; i < commanders; ++i) {
            text += QStringLiteral("Commander %1\n").arg(i);
        }
    }
    return text;
}

QList<DraftCardData> fakeSet(const QString &code)
{
    QList<DraftCardData> set;
    const char *rarities[] = {"common", "uncommon", "rare", "mythic"};
    const int counts[] = {100, 80, 50, 15};
    for (int r = 0; r < 4; ++r) {
        for (int i = 0; i < counts[r]; ++i) {
            set.append({.name = QStringLiteral("%1 %2 %3").arg(code, rarities[r]).arg(i),
                        .setCode = code,
                        .rarity = rarities[r]});
        }
    }
    return set;
}

class DraftTable : public ::testing::Test
{
protected:
    FakeServer server;
    FakeCardSource source;
    User host{&server, "Host"}, second{&server, "Second"}, third{&server, "Third"}, watcher{&server, "Watcher"};
    Server_Room room{0, 0, "", "", "", "", false, "", {}, &server};
    std::unique_ptr<Server_Game> game;
    ResponseContainer response{1};
    qint64 clockMs = 0;

    void SetUp() override
    {
        server.setRng(new SeededRng);
    }

    void makeTable(const ServerInfo_DraftSettings &settings, int maxPlayers = 3)
    {
        GameConfig config;
        config.creatorInfo = *host.getUserInfo();
        config.gameId = 1;
        config.maxPlayers = maxPlayers;
        config.spectatorsAllowed = true;
        config.isDraft = true;
        config.draft = settings;
        game = std::make_unique<Server_Game>(config, &room);
        draft()->setCardSource(&source);
        draft()->setClock([this]() { return clockMs; });
        game->addPlayer(&host, response, {});
        game->addPlayer(&second, response, {});
        game->addPlayer(&third, response, {});
        game->addPlayer(&watcher, response, {.isSpectator = true});
    }

    Server_DraftController *draft() const
    {
        return game->getDraft();
    }

    Server_AbstractParticipant *participantOf(const User &user) const
    {
        for (auto *participant : game->getParticipants()) {
            if (participant->getUserInterface() == &user) {
                return participant;
            }
        }
        return nullptr;
    }

    Response::ResponseCode run(const User &user, const GameCommand &command)
    {
        GameEventStorage events;
        return participantOf(user)->processGameCommand(command, response, events);
    }

    Response::ResponseCode startDraft(const User &user)
    {
        GameCommand command;
        command.MutableExtension(Command_DraftStart::ext);
        return run(user, command);
    }

    Response::ResponseCode pickFirst(User &user)
    {
        const auto &pack = user.lastDraft.pack();
        if (pack.empty()) {
            return Response::RespContextError;
        }
        GameCommand command;
        command.MutableExtension(Command_DraftPick::ext)->set_card_id(pack.Get(0).id());
        return run(user, command);
    }

    /// Everyone picks their first card until the draft ends.
    void draftToTheEnd()
    {
        for (int step = 0; step < 2000 && draft()->getStatus() != Event_DraftState::FINISHED; ++step) {
            bool picked = false;
            for (User *user : {&host, &second, &third}) {
                if (!user->lastDraft.pack().empty() && pickFirst(*user) == Response::RespOk) {
                    picked = true;
                }
            }
            ASSERT_TRUE(picked);
        }
        ASSERT_EQ(draft()->getStatus(), Event_DraftState::FINISHED);
    }

    static ServerInfo_DraftSettings cubeSettings(int cards = 135)
    {
        ServerInfo_DraftSettings settings;
        settings.set_mode(ServerInfo_DraftSettings::CUBE);
        settings.set_cube_list(cubeText(cards).toStdString());
        settings.set_pack_count(3);
        settings.set_pack_size(15);
        settings.set_deck_minimum(40);
        return settings;
    }

    QString deckFromPool(const User &user, int copiesOfFirst = 1, int basics = 0) const
    {
        QString text;
        const auto &pool = user.lastDraft.pool();
        for (int i = 0; i < pool.size(); ++i) {
            text += QStringLiteral("%1 %2\n").arg(i == 0 ? copiesOfFirst : 1).arg(QString::fromStdString(pool.Get(i).name()));
        }
        if (basics > 0) {
            text += QStringLiteral("%1 Forest\n").arg(basics);
        }
        return text;
    }

    Response::ResponseCode selectDeck(const User &user, const QString &plainText)
    {
        DeckList deck;
        QString copy = plainText;
        QTextStream stream(&copy);
        deck.loadFromStream_Plain(stream, false, [](const QString &name) { return name; });
        GameCommand command;
        command.MutableExtension(Command_DeckSelect::ext)->set_deck(deck.writeToString_Native().toStdString());
        return run(user, command);
    }
};
} // namespace

TEST_F(DraftTable, OnlyTheHostStarts)
{
    makeTable(cubeSettings());
    EXPECT_EQ(startDraft(second), Response::RespFunctionNotAllowed);
    EXPECT_EQ(draft()->getStatus(), Event_DraftState::NOT_STARTED);
    EXPECT_EQ(startDraft(host), Response::RespOk);
    EXPECT_EQ(draft()->getStatus(), Event_DraftState::PICKING);
    EXPECT_EQ(startDraft(host), Response::RespContextError);
}

TEST_F(DraftTable, EachPlayerSeesOnlyTheirOwnPack)
{
    makeTable(cubeSettings());
    ASSERT_EQ(startDraft(host), Response::RespOk);
    ASSERT_EQ(host.lastDraft.status(), Event_DraftState::PICKING);
    EXPECT_EQ(host.lastDraft.pack_size(), 15);
    EXPECT_EQ(second.lastDraft.pack_size(), 15);
    EXPECT_NE(host.lastDraft.pack(0).id(), second.lastDraft.pack(0).id());
    EXPECT_EQ(host.lastDraft.seats_size(), 3);
    EXPECT_EQ(host.lastDraft.round(), 1u);
    EXPECT_EQ(host.lastDraft.round_count(), 3u);
    EXPECT_EQ(host.lastDraft.picks_total(), 45u);
    EXPECT_FALSE(host.lastDraft.settings().has_cube_list());

    // The spectator sees the table, not the cards.
    EXPECT_EQ(watcher.lastDraft.status(), Event_DraftState::PICKING);
    EXPECT_EQ(watcher.lastDraft.seats_size(), 3);
    EXPECT_EQ(watcher.lastDraft.pack_size(), 0);
    EXPECT_EQ(watcher.lastDraft.pool_size(), 0);
}

TEST_F(DraftTable, APickGoesToThePoolAndThePackMovesOn)
{
    makeTable(cubeSettings());
    ASSERT_EQ(startDraft(host), Response::RespOk);
    const quint32 taken = host.lastDraft.pack(0).id();
    ASSERT_EQ(pickFirst(host), Response::RespOk);
    EXPECT_EQ(host.lastDraft.pool_size(), 1);
    EXPECT_EQ(host.lastDraft.pool(0).id(), taken);
    EXPECT_EQ(host.lastDraft.pack_size(), 0); // waiting for the next pack

    // Someone else's card is refused.
    GameCommand command;
    command.MutableExtension(Command_DraftPick::ext)->set_card_id(third.lastDraft.pack(0).id());
    EXPECT_EQ(run(second, command), Response::RespNameNotFound);
    // Spectators cannot pick.
    EXPECT_EQ(run(watcher, command), Response::RespContextError);
}

TEST_F(DraftTable, AWholeDraftThenDecksThenTheGame)
{
    makeTable(cubeSettings());
    ASSERT_EQ(startDraft(host), Response::RespOk);

    // Nobody can load a deck or start the game mid-draft.
    EXPECT_EQ(selectDeck(host, "40 Forest\n"), Response::RespContextError);

    draftToTheEnd();
    for (User *user : {&host, &second, &third}) {
        EXPECT_EQ(user->lastDraft.status(), Event_DraftState::FINISHED);
        EXPECT_EQ(user->lastDraft.pool_size(), 45);
    }

    // A deck of drafted cards plus basics is fine; cards from elsewhere are not.
    EXPECT_EQ(selectDeck(host, deckFromPool(host, 1, 17)), Response::RespOk);
    EXPECT_EQ(selectDeck(second, deckFromPool(second) + "1 Black Lotus\n"), Response::RespContextError);
    EXPECT_EQ(selectDeck(second, deckFromPool(second, 2)), Response::RespContextError);
    EXPECT_EQ(selectDeck(second, "1 " + QString::fromStdString(second.lastDraft.pool(0).name()) + "\n"),
              Response::RespContextError); // under the 40-card minimum
    EXPECT_EQ(selectDeck(second, deckFromPool(second)), Response::RespOk);
    EXPECT_EQ(selectDeck(third, deckFromPool(third)), Response::RespOk);

    for (User *user : {&host, &second, &third}) {
        GameCommand ready;
        ready.MutableExtension(Command_ReadyStart::ext)->set_ready(true);
        EXPECT_EQ(run(*user, ready), Response::RespOk);
    }
    QCoreApplication::processEvents();
    EXPECT_TRUE(game->getGameStarted());
}

TEST_F(DraftTable, ForcedStartDoesNotKickDrafters)
{
    makeTable(cubeSettings());
    ASSERT_EQ(startDraft(host), Response::RespOk);
    game->startGameIfReady(true);
    QCoreApplication::processEvents();
    EXPECT_FALSE(game->getGameStarted());
    EXPECT_EQ(game->getPlayerCount(), 3);
}

TEST_F(DraftTable, TheClockPicksAtRandomWhenTimeRunsOut)
{
    auto settings = cubeSettings();
    settings.set_pick_timer_seconds(30);
    makeTable(settings);
    ASSERT_EQ(startDraft(host), Response::RespOk);
    EXPECT_EQ(host.lastDraft.seconds_left(), 30);

    ASSERT_EQ(pickFirst(host), Response::RespOk);
    clockMs += 29000;
    draft()->tick();
    EXPECT_EQ(second.lastDraft.pool_size(), 0);

    clockMs += 1000;
    draft()->tick();
    // Second and Third ran out; each got a random card from their own pack.
    EXPECT_EQ(second.lastDraft.pool_size(), 1);
    EXPECT_EQ(third.lastDraft.pool_size(), 1);
    EXPECT_EQ(draft()->getEngine().seatOf(participantOf(second)->getPlayerId())->randomPicks, 1);
    // Host picked in time, so the clock for the pack that reached it is fresh.
    EXPECT_EQ(host.lastDraft.seconds_left(), 30);
}

TEST_F(DraftTable, ShrinkingClock)
{
    auto settings = cubeSettings();
    settings.set_pick_timer_seconds(60);
    settings.set_shrinking_timer(true);
    makeTable(settings);
    ASSERT_EQ(startDraft(host), Response::RespOk);
    EXPECT_EQ(host.lastDraft.seconds_left(), 60);
    for (int i = 0; i < 3; ++i) {
        for (User *user : {&host, &second, &third}) {
            ASSERT_EQ(pickFirst(*user), Response::RespOk);
        }
    }
    // 12 of 15 cards left: 60 * 12 / 15 = 48 seconds.
    EXPECT_EQ(host.lastDraft.pack_size(), 12);
    EXPECT_EQ(host.lastDraft.seconds_left(), 48);
}

TEST_F(DraftTable, PauseStopsTheClock)
{
    auto settings = cubeSettings();
    settings.set_pick_timer_seconds(20);
    makeTable(settings);
    ASSERT_EQ(startDraft(host), Response::RespOk);
    clockMs += 5000;

    GameCommand pause;
    pause.MutableExtension(Command_DraftPause::ext)->set_paused(true);
    EXPECT_EQ(run(second, pause), Response::RespFunctionNotAllowed);
    ASSERT_EQ(run(host, pause), Response::RespOk);
    EXPECT_EQ(host.lastDraft.status(), Event_DraftState::PAUSED);
    EXPECT_EQ(pickFirst(host), Response::RespContextError);

    clockMs += 600000;
    draft()->tick();
    EXPECT_EQ(second.lastDraft.pool_size(), 0);

    pause.MutableExtension(Command_DraftPause::ext)->set_paused(false);
    ASSERT_EQ(run(host, pause), Response::RespOk);
    EXPECT_EQ(host.lastDraft.status(), Event_DraftState::PICKING);
    EXPECT_EQ(host.lastDraft.seconds_left(), 15);
}

TEST_F(DraftTable, APlayerWhoLeavesIsDraftedFor)
{
    makeTable(cubeSettings());
    ASSERT_EQ(startDraft(host), Response::RespOk);
    const int thirdId = participantOf(third)->getPlayerId();
    game->removeParticipant(participantOf(third), Event_Leave::USER_LEFT);
    const auto *seat = draft()->getEngine().seatOf(thirdId);
    ASSERT_NE(seat, nullptr);
    EXPECT_TRUE(seat->left);
    EXPECT_EQ(seat->pool.size(), 1); // its first pick was made at once

    // The other two can still finish the draft.
    for (int step = 0; step < 500 && draft()->getStatus() != Event_DraftState::FINISHED; ++step) {
        for (User *user : {&host, &second}) {
            pickFirst(*user);
        }
    }
    EXPECT_EQ(draft()->getStatus(), Event_DraftState::FINISHED);
    EXPECT_EQ(draft()->getEngine().seatOf(thirdId)->pool.size(), 45);
}

TEST_F(DraftTable, ADroppedPlayerGetsAShortClock)
{
    makeTable(cubeSettings()); // no pick timer
    ASSERT_EQ(startDraft(host), Response::RespOk);
    EXPECT_EQ(second.lastDraft.seconds_left(), -1);

    auto *dropped = participantOf(second);
    const int secondId = dropped->getPlayerId();
    dropped->setUserInterface(nullptr);
    draft()->tick();
    clockMs += 14000;
    draft()->tick();
    EXPECT_EQ(draft()->getEngine().seatOf(secondId)->pool.size(), 0);
    clockMs += 1000;
    draft()->tick();
    EXPECT_EQ(draft()->getEngine().seatOf(secondId)->pool.size(), 1);
}

TEST_F(DraftTable, NoNewPlayersOnceTheDraftStarts)
{
    makeTable(cubeSettings(), 4);
    ASSERT_EQ(startDraft(host), Response::RespOk);
    User late(&server, "Late");
    EXPECT_EQ(game->checkJoin(late.getUserInfo(), "", {}, false), Response::RespGameFull);
    EXPECT_EQ(game->checkJoin(late.getUserInfo(), "", {.isSpectator = true}, false), Response::RespOk);
    EXPECT_EQ(game->getMaxPlayers(), 3);
}

TEST_F(DraftTable, OldClientsMayOnlyWatch)
{
    makeTable(cubeSettings(), 4);
    User old(&server, "Old", false);
    Command_JoinGame join;
    join.set_game_id(1);
    room.addGame(game.get());
    EXPECT_EQ(room.processJoinGameCommand(join, response, &old), Response::RespClientUpdateRequired);
    join.set_spectator(true);
    EXPECT_EQ(room.processJoinGameCommand(join, response, &old), Response::RespOk);
    ASSERT_NE(participantOf(old), nullptr);
    EXPECT_TRUE(participantOf(old)->isSpectator());
    // "old" goes away with this test; the table outlives it in the fixture.
    participantOf(old)->setUserInterface(nullptr);
    room.removeGame(game.get());
}

TEST_F(DraftTable, ASmallCubeIsReportedAndTheHostCanTryAgain)
{
    makeTable(cubeSettings(20));
    ASSERT_EQ(startDraft(host), Response::RespOk);
    EXPECT_EQ(draft()->getStatus(), Event_DraftState::NOT_STARTED);
    EXPECT_FALSE(host.lastDraft.message().empty());

    GameCommand command;
    command.MutableExtension(Command_DraftStart::ext)->mutable_settings()->CopyFrom(cubeSettings());
    EXPECT_EQ(run(host, command), Response::RespOk);
    EXPECT_EQ(draft()->getStatus(), Event_DraftState::PICKING);
}

TEST_F(DraftTable, CubeCobraCubeArrivesLater)
{
    ServerInfo_DraftSettings settings;
    settings.set_cubecobra_id("https://cubecobra.com/cube/overview/samplecube");
    makeTable(settings);
    for (int i = 0; i < 135; ++i) {
        source.cube.main.append({.name = QStringLiteral("Cobra %1").arg(i)});
    }
    ASSERT_EQ(startDraft(host), Response::RespOk);
    EXPECT_EQ(source.asked, QStringList{"cube:samplecube"});
    EXPECT_EQ(host.lastDraft.status(), Event_DraftState::PREPARING);
    QCoreApplication::processEvents();
    EXPECT_EQ(host.lastDraft.status(), Event_DraftState::PICKING);
    EXPECT_TRUE(QString::fromStdString(host.lastDraft.pack(0).name()).startsWith("Cobra"));
}

TEST_F(DraftTable, CubeCobraErrorIsShown)
{
    ServerInfo_DraftSettings settings;
    settings.set_cubecobra_id("nosuchcube");
    makeTable(settings);
    source.cubeError = "CubeCobra has no cube with that id.";
    ASSERT_EQ(startDraft(host), Response::RespOk);
    QCoreApplication::processEvents();
    EXPECT_EQ(host.lastDraft.status(), Event_DraftState::NOT_STARTED);
    EXPECT_EQ(host.lastDraft.message(), "CubeCobra has no cube with that id.");
}

TEST_F(DraftTable, RegularDraftWithASetPerPack)
{
    ServerInfo_DraftSettings settings;
    settings.set_mode(ServerInfo_DraftSettings::SETS);
    settings.add_set_codes("DSK");
    settings.add_set_codes("blb");
    settings.add_set_codes("dsk");
    settings.set_pack_size(14);
    settings.set_cube_list("ignored"); // not used for set drafts
    makeTable(settings);
    source.sets.insert("dsk", fakeSet("dsk"));
    source.sets.insert("blb", fakeSet("blb"));
    ASSERT_EQ(startDraft(host), Response::RespOk);
    EXPECT_EQ(source.asked.size(), 2); // each set is fetched once
    QCoreApplication::processEvents();
    ASSERT_EQ(host.lastDraft.status(), Event_DraftState::PICKING);
    EXPECT_EQ(host.lastDraft.pack_size(), 14);
    EXPECT_EQ(host.lastDraft.pack(0).set_code(), "dsk");

    // Round two's packs are Bloomburrow.
    for (int i = 0; i < 14; ++i) {
        for (User *user : {&host, &second, &third}) {
            ASSERT_EQ(pickFirst(*user), Response::RespOk);
        }
    }
    EXPECT_EQ(host.lastDraft.round(), 2u);
    EXPECT_EQ(host.lastDraft.pack(0).set_code(), "blb");
    EXPECT_FALSE(host.lastDraft.pass_left());
}

TEST_F(DraftTable, UnknownSetIsShown)
{
    ServerInfo_DraftSettings settings;
    settings.set_mode(ServerInfo_DraftSettings::SETS);
    settings.add_set_codes("zzz");
    makeTable(settings);
    ASSERT_EQ(startDraft(host), Response::RespOk);
    QCoreApplication::processEvents();
    EXPECT_EQ(host.lastDraft.status(), Event_DraftState::NOT_STARTED);
    EXPECT_FALSE(host.lastDraft.message().empty());
}

TEST_F(DraftTable, CommanderCubeDealsCommandersFirst)
{
    auto settings = cubeSettings();
    settings.set_format(ServerInfo_DraftSettings::COMMANDER_CUBE);
    settings.set_cube_list(cubeText(135, 15).toStdString());
    settings.set_commander_pack(true);
    settings.set_commander_pack_size(5);
    settings.set_commander_picks(2);
    settings.set_singleton(true);
    makeTable(settings);
    ASSERT_EQ(startDraft(host), Response::RespOk);
    EXPECT_TRUE(host.lastDraft.commander_round());
    EXPECT_EQ(host.lastDraft.round_count(), 4u);
    EXPECT_TRUE(host.lastDraft.pack(0).commander());
    draftToTheEnd();
    int commanders = 0;
    for (const auto &card : host.lastDraft.pool()) {
        commanders += card.commander() ? 1 : 0;
    }
    EXPECT_EQ(commanders, 2);
}

TEST_F(DraftTable, AReconnectGetsTheCurrentState)
{
    makeTable(cubeSettings());
    ASSERT_EQ(startDraft(host), Response::RespOk);
    ResponseContainer rejoin(2);
    game->createGameJoinedEvent(participantOf(second), rejoin, true);
    bool found = false;
    for (const auto &item : rejoin.getPostResponseQueue()) {
        if (item.first != ServerMessage::GAME_EVENT_CONTAINER) {
            continue;
        }
        const auto *cont = static_cast<const GameEventContainer *>(item.second);
        for (const auto &event : cont->event_list()) {
            if (event.HasExtension(Event_DraftState::ext)) {
                found = true;
                EXPECT_EQ(event.GetExtension(Event_DraftState::ext).pack_size(), 15);
            }
        }
    }
    EXPECT_TRUE(found);
}

TEST_F(DraftTable, RoomsListDraftGameTypesWithTheirFormat)
{
    Server_Room cubeRoom{7, 0, "Cube", "", "", "", false, "", {"Cube", "Commander cube", "Chat"}, &server};
    cubeRoom.setGameTypeDraftFormats(
        {ServerInfo_DraftSettings::REGULAR_CUBE, ServerInfo_DraftSettings::COMMANDER_CUBE, 0});
    EXPECT_EQ(cubeRoom.getGameTypeDraftFormat(1), ServerInfo_DraftSettings::COMMANDER_CUBE);
    EXPECT_EQ(cubeRoom.getGameTypeDraftFormat(2), 0);
    EXPECT_EQ(cubeRoom.getGameTypeDraftFormat(9), 0);

    ServerInfo_Room info;
    cubeRoom.getInfo(info, false, true);
    ASSERT_EQ(info.gametype_list_size(), 3);
    EXPECT_EQ(info.gametype_list(0).draft_format(), ServerInfo_DraftSettings::REGULAR_CUBE);
    EXPECT_EQ(info.gametype_list(1).draft_format(), ServerInfo_DraftSettings::COMMANDER_CUBE);
    EXPECT_FALSE(info.gametype_list(2).has_draft_format());
    EXPECT_FALSE(info.player_made());
}

TEST_F(DraftTable, APlayerMadeRoomNamesItsCreator)
{
    Server_Room made{1001, 0, "Friday", "", "", "", false, "", {"Commander"}, &server};
    made.setPlayerMade("Host");
    ServerInfo_Room info;
    made.getInfo(info, false, true);
    EXPECT_TRUE(info.player_made());
    EXPECT_EQ(info.creator_name(), "Host");
    EXPECT_TRUE(made.isEmptyExcept(QString()));
}

TEST(DraftSettings, ServerLimitsHold)
{
    ServerInfo_DraftSettings settings;
    settings.set_pack_count(40);
    settings.set_pack_size(2);
    settings.set_picks_per_turn(9);
    settings.set_pick_timer_seconds(3);
    settings.set_commander_pack_size(50);
    settings.set_commander_picks(40);
    settings.set_deck_minimum(500);
    settings.set_cube_name(std::string(500, 'x'));
    Server_DraftController::sanitiseSettings(settings);
    EXPECT_EQ(settings.pack_count(), 5u);
    EXPECT_EQ(settings.pack_size(), 5u);
    EXPECT_EQ(settings.picks_per_turn(), 3u);
    EXPECT_EQ(settings.pick_timer_seconds(), 10u);
    EXPECT_EQ(settings.commander_pack_size(), 10u);
    EXPECT_EQ(settings.commander_picks(), 10u);
    EXPECT_EQ(settings.deck_minimum(), 100u);
    EXPECT_EQ(settings.cube_name().size(), 100u);
}

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
