// Tests for the parts of drafting that need no server: reading card lists,
// dealing packs and passing them around the table.

#include "game/draft/draft_card_lists.h"
#include "game/draft/draft_engine.h"
#include "game/draft/draft_pack_builder.h"

#include <QSet>
#include <gtest/gtest.h>

namespace
{
/// A small, repeatable random source (inclusive bounds, like RNG_Abstract).
struct SeededRandom
{
    quint64 state;
    explicit SeededRandom(quint64 seed) : state(seed)
    {
    }
    int operator()(int low, int high)
    {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto span = static_cast<quint64>(high - low + 1);
        return low + static_cast<int>((state >> 33) % span);
    }
};

DraftRandom seeded(quint64 seed)
{
    auto source = std::make_shared<SeededRandom>(seed);
    return [source](int low, int high) { return (*source)(low, high); };
}

DraftCubeList numberedCube(int mainCards, int commanders = 0)
{
    DraftCubeList cube;
    for (int i = 0; i < mainCards; ++i) {
        cube.main.append({.name = QStringLiteral("Card %1").arg(i)});
    }
    for (int i = 0; i < commanders; ++i) {
        cube.commanders.append({.name = QStringLiteral("Commander %1").arg(i), .commander = true});
    }
    return cube;
}

QList<DraftCardData> fakeSet(const QString &code, int commons, int uncommons, int rares, int mythics)
{
    QList<DraftCardData> set;
    auto add = [&](const char *rarity, int count) {
        for (int i = 0; i < count; ++i) {
            set.append({.name = QStringLiteral("%1 %2 %3").arg(code, QString::fromLatin1(rarity)).arg(i),
                        .setCode = code,
                        .rarity = QString::fromLatin1(rarity),
                        .typeLine = QStringLiteral("Creature")});
        }
    };
    add("common", commons);
    add("uncommon", uncommons);
    add("rare", rares);
    add("mythic", mythics);
    set.append({.name = "Forest", .setCode = code, .rarity = "common", .typeLine = "Basic Land — Forest"});
    return set;
}

/// Plays a whole draft, every seat always taking the first card in hand.
void pickUntilDone(DraftEngine &engine, int maxSteps = 100000)
{
    for (int step = 0; step < maxSteps && !engine.isFinished(); ++step) {
        bool picked = false;
        for (const auto &seat : engine.getSeats()) {
            const DraftPack pack = engine.packInHand(seat.playerId);
            if (!pack.isEmpty()) {
                ASSERT_EQ(engine.pick(seat.playerId, pack.first().id), DraftEngine::PickResult::Ok);
                picked = true;
                break;
            }
        }
        ASSERT_TRUE(picked) << "no seat holds a pack, but the draft is not finished";
    }
    ASSERT_TRUE(engine.isFinished());
}
} // namespace

TEST(DraftCubeText, ReadsCountsSetsCommentsAndSections)
{
    const auto cube = DraftCardLists::parseCubeText(QStringLiteral("// My cube\n"
                                                                   "# comment\n"
                                                                   "Lightning Bolt\n"
                                                                   "2 Counterspell (MH2) 267\n"
                                                                   "3x Llanowar Elves *F*\n"
                                                                   "\n"
                                                                   "[Commanders]\n"
                                                                   "1 Atraxa, Praetors' Voice (2XM) 190\n"
                                                                   "Commanders:\n"
                                                                   "Kenrith, the Returned King\n"
                                                                   "[Main]\n"
                                                                   "Sol Ring\n"));
    EXPECT_TRUE(cube.errors.isEmpty()) << cube.errors.join("; ").toStdString();
    ASSERT_EQ(cube.main.size(), 7);
    EXPECT_EQ(cube.main.at(0).name, "Lightning Bolt");
    EXPECT_EQ(cube.main.at(1).name, "Counterspell");
    EXPECT_EQ(cube.main.at(1).setCode, "mh2");
    EXPECT_EQ(cube.main.at(1).collectorNumber, "267");
    EXPECT_EQ(cube.main.at(2).name, "Counterspell");
    EXPECT_EQ(cube.main.at(3).name, "Llanowar Elves");
    EXPECT_EQ(cube.main.at(6).name, "Sol Ring");
    ASSERT_EQ(cube.commanders.size(), 2);
    EXPECT_EQ(cube.commanders.at(0).name, "Atraxa, Praetors' Voice");
    EXPECT_TRUE(cube.commanders.at(0).commander);
    EXPECT_EQ(cube.commanders.at(1).name, "Kenrith, the Returned King");
}

TEST(DraftCubeText, CapsHugeCounts)
{
    const auto cube = DraftCardLists::parseCubeText(QStringLiteral("5000 Island\n"));
    EXPECT_LE(cube.main.size(), DraftCardLists::MaxCopiesPerLine);
}

TEST(DraftCubeCobra, ReadsMainboardAndCommanderTags)
{
    const QByteArray json = R"({
      "name": "Sample cube",
      "cards": {
        "mainboard": [
          {"details": {"name": "Sol Ring", "set": "cmm", "collector_number": "410", "type": "Artifact",
                       "rarity": "uncommon", "scryfall_id": "aaa"}, "tags": []},
          {"details": {"name": "Atraxa, Praetors' Voice", "set": "2xm", "type": "Legendary Creature"},
           "tags": ["Commander"]}
        ],
        "maybeboard": [
          {"details": {"name": "Maybe Card"}}
        ]
      }
    })";
    QString error;
    const auto cube = DraftCardLists::parseCubeCobraJson(json, &error);
    EXPECT_TRUE(error.isEmpty()) << error.toStdString();
    ASSERT_EQ(cube.main.size(), 1);
    EXPECT_EQ(cube.main.at(0).name, "Sol Ring");
    EXPECT_EQ(cube.main.at(0).providerId, "aaa");
    ASSERT_EQ(cube.commanders.size(), 1);
    EXPECT_EQ(cube.commanders.at(0).name, "Atraxa, Praetors' Voice");
    EXPECT_EQ(cube.name, "Sample cube");
}

TEST(DraftCubeText, ASavedListReadsBackTheSame)
{
    DraftCubeList cube;
    cube.main = {DraftCardData{"Sol Ring", "cmm", "410"}, DraftCardData{"Lightning Bolt"}};
    DraftCardData commander{"Atraxa, Praetors' Voice", "2xm"};
    commander.commander = true;
    cube.commanders = {commander};

    const QString text = DraftCardLists::cubeListToText(cube);
    const DraftCubeList back = DraftCardLists::parseCubeText(text);
    EXPECT_TRUE(back.errors.isEmpty()) << back.errors.join("; ").toStdString();
    ASSERT_EQ(back.main.size(), 2);
    EXPECT_EQ(back.main.at(0).name, "Sol Ring");
    EXPECT_EQ(back.main.at(0).setCode.toLower(), "cmm");
    EXPECT_EQ(back.main.at(0).collectorNumber, "410");
    EXPECT_EQ(back.main.at(1).name, "Lightning Bolt");
    ASSERT_EQ(back.commanders.size(), 1);
    EXPECT_EQ(back.commanders.at(0).name, "Atraxa, Praetors' Voice");
}

TEST(DraftCubeCobra, RefusesSomethingElse)
{
    QString error;
    DraftCardLists::parseCubeCobraJson("<html>nope</html>", &error);
    EXPECT_FALSE(error.isEmpty());
}

TEST(DraftScryfall, ReadsOnePageAndTheNextLink)
{
    const QByteArray json = R"({
      "object": "list", "has_more": true,
      "next_page": "https://api.scryfall.com/cards/search?page=2&q=set%3Adsk",
      "data": [
        {"name": "Fear of Lost Teeth", "set": "dsk", "collector_number": "97", "rarity": "common",
         "type_line": "Enchantment Creature — Nightmare", "id": "bbb"}
      ]
    })";
    QString error;
    const auto page = DraftCardLists::parseScryfallSearch(json, &error);
    EXPECT_TRUE(error.isEmpty()) << error.toStdString();
    ASSERT_EQ(page.cards.size(), 1);
    EXPECT_EQ(page.cards.at(0).rarity, "common");
    EXPECT_EQ(page.cards.at(0).setCode, "dsk");
    EXPECT_EQ(page.nextPage.toStdString(), "https://api.scryfall.com/cards/search?page=2&q=set%3Adsk");
}

TEST(DraftInput, CubeCobraIdsAndSetCodes)
{
    EXPECT_EQ(DraftCardLists::cubeCobraIdFromInput("https://cubecobra.com/cube/overview/vintagecube"), "vintagecube");
    EXPECT_EQ(DraftCardLists::cubeCobraIdFromInput("  thepaupercube "), "thepaupercube");
    EXPECT_TRUE(DraftCardLists::cubeCobraIdFromInput("a b c").isEmpty());
    EXPECT_EQ(DraftCardLists::normaliseSetCode(" DSK "), "dsk");
    EXPECT_TRUE(DraftCardLists::normaliseSetCode("x").isEmpty());
    EXPECT_TRUE(DraftCardLists::normaliseSetCode("../etc").isEmpty());
}

TEST(DraftPacks, CubePacksHaveDistinctCardsAndIds)
{
    DraftPackBuilder builder(seeded(1));
    DraftPackPlan plan{.seats = 8, .packCount = 3, .packSize = 15};
    QString error;
    const auto rounds = builder.buildCube(numberedCube(360), plan, &error);
    ASSERT_TRUE(error.isEmpty()) << error.toStdString();
    ASSERT_EQ(rounds.size(), 3);
    QSet<quint32> ids;
    QSet<QString> names;
    for (const auto &round : rounds) {
        ASSERT_EQ(round.packs.size(), 8);
        for (const auto &pack : round.packs) {
            ASSERT_EQ(pack.size(), 15);
            for (const auto &card : pack) {
                ids.insert(card.id);
                names.insert(card.data.name);
            }
        }
    }
    EXPECT_EQ(ids.size(), 360);
    EXPECT_EQ(names.size(), 360); // a 360-card cube is used up exactly once
}

TEST(DraftPacks, TooSmallCubeIsRefused)
{
    DraftPackBuilder builder(seeded(2));
    QString error;
    const auto rounds = builder.buildCube(numberedCube(100), {.seats = 8, .packCount = 3, .packSize = 15}, &error);
    EXPECT_TRUE(rounds.isEmpty());
    EXPECT_FALSE(error.isEmpty());
}

TEST(DraftPacks, CommanderRoundComesFirst)
{
    DraftPackBuilder builder(seeded(3));
    DraftPackPlan plan{
        .seats = 4, .packCount = 3, .packSize = 15, .commanderPack = true, .commanderPackSize = 5, .commanderPicks = 2};
    QString error;
    const auto rounds = builder.buildCube(numberedCube(200, 20), plan, &error);
    ASSERT_TRUE(error.isEmpty()) << error.toStdString();
    ASSERT_EQ(rounds.size(), 4);
    EXPECT_TRUE(rounds.at(0).commander);
    EXPECT_EQ(rounds.at(0).picksPerSeat, 2);
    for (const auto &pack : rounds.at(0).packs) {
        ASSERT_EQ(pack.size(), 5);
        for (const auto &card : pack) {
            EXPECT_TRUE(card.data.commander);
        }
    }
    EXPECT_FALSE(rounds.at(1).commander);
}

TEST(DraftPacks, BoostersFollowRarity)
{
    DraftPackBuilder builder(seeded(4));
    const auto set = fakeSet("tst", 100, 80, 50, 15);
    for (int i = 0; i < 50; ++i) {
        const DraftPack pack = builder.makeBooster(set, 15);
        ASSERT_EQ(pack.size(), 15);
        int commons = 0, uncommons = 0, rareOrMythic = 0;
        QSet<QString> names;
        for (const auto &card : pack) {
            EXPECT_NE(card.data.name, "Forest");
            names.insert(card.data.name);
            if (card.data.rarity == "common") {
                ++commons;
            } else if (card.data.rarity == "uncommon") {
                ++uncommons;
            } else {
                ++rareOrMythic;
            }
        }
        EXPECT_EQ(rareOrMythic, 1);
        EXPECT_EQ(uncommons, 3);
        EXPECT_EQ(commons, 11);
        EXPECT_EQ(names.size(), 15);
    }
}

TEST(DraftPacks, OneSetPerRoundAndTheLastRepeats)
{
    DraftPackBuilder builder(seeded(5));
    QHash<QString, QList<DraftCardData>> sets{{"aaa", fakeSet("aaa", 60, 40, 20, 5)},
                                              {"bbb", fakeSet("bbb", 60, 40, 20, 5)}};
    QString error;
    const auto rounds =
        builder.buildSets(sets, {.seats = 2, .packCount = 3, .packSize = 14, .setCodes = {"aaa", "bbb"}}, &error);
    ASSERT_TRUE(error.isEmpty()) << error.toStdString();
    ASSERT_EQ(rounds.size(), 3);
    EXPECT_EQ(rounds.at(0).packs.at(0).at(0).data.setCode, "aaa");
    EXPECT_EQ(rounds.at(1).packs.at(0).at(0).data.setCode, "bbb");
    EXPECT_EQ(rounds.at(2).packs.at(1).at(0).data.setCode, "bbb");
    EXPECT_EQ(rounds.at(0).packs.at(0).size(), 14);
}

TEST(DraftPacks, MissingSetIsAnError)
{
    DraftPackBuilder builder(seeded(6));
    QString error;
    const auto rounds = builder.buildSets({}, {.seats = 2, .packCount = 1, .setCodes = {"zzz"}}, &error);
    EXPECT_TRUE(rounds.isEmpty());
    EXPECT_FALSE(error.isEmpty());
}

TEST(DraftPassing, EightSeatsThreePacksEveryoneGets45)
{
    DraftPackBuilder builder(seeded(7));
    QString error;
    const auto rounds = builder.buildCube(numberedCube(360), {.seats = 8, .packCount = 3, .packSize = 15}, &error);
    DraftEngine engine;
    engine.start({10, 11, 12, 13, 14, 15, 16, 17}, rounds);
    EXPECT_EQ(engine.totalPicksPerSeat(), 45);
    pickUntilDone(engine);
    QSet<quint32> all;
    for (const auto &seat : engine.getSeats()) {
        EXPECT_EQ(seat.pool.size(), 45);
        EXPECT_EQ(seat.picksMade, 45);
        for (const auto &card : seat.pool) {
            all.insert(card.id);
        }
    }
    EXPECT_EQ(all.size(), 360);
}

TEST(DraftPassing, PacksGoLeftThenRight)
{
    DraftPackBuilder builder(seeded(8));
    QString error;
    const auto rounds = builder.buildCube(numberedCube(30), {.seats = 3, .packCount = 2, .packSize = 5}, &error);
    ASSERT_EQ(rounds.size(), 2);
    DraftEngine engine;
    engine.start({1, 2, 3}, rounds);
    EXPECT_TRUE(engine.passesLeft());

    // Seat 1 picks; its pack moves to seat 2, which then holds two packs.
    const DraftPack first = engine.packInHand(1);
    ASSERT_EQ(engine.pick(1, first.at(0).id), DraftEngine::PickResult::Ok);
    EXPECT_TRUE(engine.packInHand(1).isEmpty());
    EXPECT_EQ(engine.seatOf(2)->packs.size(), 2);
    EXPECT_EQ(engine.seatOf(2)->packs.at(1).first().id, first.at(1).id);

    // A card that is not in hand is refused.
    EXPECT_EQ(engine.pick(1, first.at(1).id), DraftEngine::PickResult::NoPack);
    EXPECT_EQ(engine.pick(3, first.at(1).id), DraftEngine::PickResult::UnknownCard);
    EXPECT_EQ(engine.pick(99, 1), DraftEngine::PickResult::NotSeated);

    // Finish round 1, then round 2 passes the other way: seat 1's pack goes to seat 3.
    while (engine.getRound() == 1) {
        for (const auto &seat : engine.getSeats()) {
            const DraftPack pack = engine.packInHand(seat.playerId);
            if (!pack.isEmpty()) {
                engine.pick(seat.playerId, pack.first().id);
                break;
            }
        }
    }
    EXPECT_FALSE(engine.passesLeft());
    const DraftPack secondRound = engine.packInHand(1);
    ASSERT_EQ(engine.pick(1, secondRound.at(0).id), DraftEngine::PickResult::Ok);
    EXPECT_EQ(engine.seatOf(3)->packs.size(), 2);
}

TEST(DraftPassing, TwoPicksPerTurn)
{
    DraftPackBuilder builder(seeded(9));
    QString error;
    const auto rounds =
        builder.buildCube(numberedCube(28), {.seats = 2, .packCount = 1, .packSize = 14, .picksPerTurn = 2}, &error);
    DraftEngine engine;
    engine.start({1, 2}, rounds);
    const DraftPack pack = engine.packInHand(1);
    ASSERT_EQ(engine.pick(1, pack.at(0).id), DraftEngine::PickResult::Ok);
    EXPECT_EQ(engine.packInHand(1).size(), 13); // still in hand after the first of two picks
    ASSERT_EQ(engine.pick(1, pack.at(1).id), DraftEngine::PickResult::Ok);
    EXPECT_EQ(engine.seatOf(2)->packs.size(), 2);
    pickUntilDone(engine);
    EXPECT_EQ(engine.seatOf(1)->pool.size(), 14);
    EXPECT_EQ(engine.seatOf(2)->pool.size(), 14);
}

TEST(DraftPassing, CommanderRoundStopsAtItsPicks)
{
    DraftPackBuilder builder(seeded(10));
    QString error;
    const auto rounds = builder.buildCube(numberedCube(120, 15),
                                          {.seats = 3,
                                           .packCount = 2,
                                           .packSize = 15,
                                           .commanderPack = true,
                                           .commanderPackSize = 5,
                                           .commanderPicks = 2},
                                          &error);
    ASSERT_TRUE(error.isEmpty()) << error.toStdString();
    DraftEngine engine;
    engine.start({1, 2, 3}, rounds);
    EXPECT_TRUE(engine.isCommanderRound());
    EXPECT_EQ(engine.totalPicksPerSeat(), 2 + 30);
    pickUntilDone(engine);
    for (const auto &seat : engine.getSeats()) {
        int commanders = 0;
        for (const auto &card : seat.pool) {
            commanders += card.data.commander ? 1 : 0;
        }
        EXPECT_EQ(commanders, 2);
        EXPECT_EQ(seat.pool.size(), 32);
    }
}

TEST(DraftPassing, RandomPickTakesFromTheHand)
{
    DraftPackBuilder builder(seeded(11));
    QString error;
    const auto rounds = builder.buildCube(numberedCube(20), {.seats = 2, .packCount = 1, .packSize = 10}, &error);
    DraftEngine engine;
    engine.start({1, 2}, rounds);
    const DraftPack pack = engine.packInHand(2);
    const DraftCard taken = engine.pickRandom(2, seeded(12));
    EXPECT_NE(taken.id, 0u);
    EXPECT_TRUE(std::any_of(pack.begin(), pack.end(), [&](const DraftCard &c) { return c.id == taken.id; }));
    EXPECT_EQ(engine.seatOf(2)->randomPicks, 1);
    EXPECT_EQ(engine.pickRandom(2, seeded(13)).id, 0u); // seat 2 now waits for seat 1
}

TEST(DraftPickHistory, SumsEachCardOverTheDraft)
{
    DraftPackBuilder builder(seeded(14));
    QString error;
    const auto rounds = builder.buildCube(numberedCube(40), {.seats = 2, .packCount = 1, .packSize = 10}, &error);
    ASSERT_TRUE(error.isEmpty()) << error.toStdString();
    DraftEngine engine;
    engine.start({1, 2}, rounds);

    // Seat 1 first-picks a card; seat 2's clock runs out on its first pick.
    const DraftPack first = engine.packInHand(1);
    ASSERT_EQ(engine.pick(1, first.at(3).id), DraftEngine::PickResult::Ok);
    const DraftCard randomCard = engine.pickRandom(2, seeded(15));
    ASSERT_NE(randomCard.id, 0u);
    // Seat 2's next pack is seat 1's, one card short: its pick is the second of that pack.
    const DraftPack second = engine.packInHand(2);
    ASSERT_EQ(second.size(), 9);
    ASSERT_EQ(engine.pick(2, second.at(0).id), DraftEngine::PickResult::Ok);
    pickUntilDone(engine);
    ASSERT_TRUE(engine.isFinished());

    const auto stats = engine.pickStats();
    EXPECT_EQ(stats.size(), 20); // every dealt card, each a different name
    int dealt = 0;
    int taken = 0;
    for (const auto &stat : stats) {
        dealt += stat.dealt;
        taken += stat.picked + stat.randomPicks;
        EXPECT_LE(stat.picked + stat.randomPicks, stat.dealt);
    }
    EXPECT_EQ(dealt, 20);
    EXPECT_EQ(taken, 20);

    const auto statOf = [&](const QString &name) {
        for (const auto &stat : stats) {
            if (stat.name == name) {
                return stat;
            }
        }
        return DraftEngine::CardPickStat{};
    };
    const auto firstPick = statOf(first.at(3).data.name);
    EXPECT_EQ(firstPick.picked, 1);
    EXPECT_EQ(firstPick.pickSum, 1);
    EXPECT_EQ(firstPick.firstPicks, 1);
    const auto timedOut = statOf(randomCard.data.name);
    EXPECT_EQ(timedOut.randomPicks, 1);
    EXPECT_EQ(timedOut.picked, 0);
    const auto secondPick = statOf(second.at(0).data.name);
    EXPECT_EQ(secondPick.pickSum, 2);
    EXPECT_EQ(secondPick.firstPicks, 0);
    EXPECT_EQ(engine.getPickLog().size(), 20);
}

TEST(DraftPickHistory, CommanderLeftoversCountAsDealtOnly)
{
    DraftPackBuilder builder(seeded(16));
    QString error;
    const auto rounds = builder.buildCube(numberedCube(60, 10),
                                          {.seats = 2,
                                           .packCount = 1,
                                           .packSize = 10,
                                           .commanderPack = true,
                                           .commanderPackSize = 5,
                                           .commanderPicks = 2},
                                          &error);
    ASSERT_TRUE(error.isEmpty()) << error.toStdString();
    DraftEngine engine;
    engine.start({1, 2}, rounds);
    pickUntilDone(engine);
    int dealt = 0;
    int taken = 0;
    for (const auto &stat : engine.pickStats()) {
        dealt += stat.dealt;
        taken += stat.picked + stat.randomPicks;
    }
    EXPECT_EQ(dealt, 2 * 5 + 2 * 10);
    EXPECT_EQ(taken, 2 * 2 + 2 * 10); // six commanders were never taken
}

TEST(DraftRulesTest, BasicLands)
{
    EXPECT_TRUE(DraftRules::isBasicLand("Plains"));
    EXPECT_TRUE(DraftRules::isBasicLand("Snow-Covered Island"));
    EXPECT_TRUE(DraftRules::isBasicLand("Wastes"));
    EXPECT_TRUE(DraftRules::isBasicLand("Whatever", "Basic Land — Forest"));
    EXPECT_FALSE(DraftRules::isBasicLand("Savannah"));
}
