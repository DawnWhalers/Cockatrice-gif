#include "game/draft/cube_analytics.h"

#include <gtest/gtest.h>

using namespace CubeAnalytics;

namespace
{
CardFacts card(const QString &name, const QString &colors, int mv, const QString &type, const QString &text = {})
{
    CardFacts c;
    c.name = name;
    c.colors = colors;
    c.manaValue = mv;
    c.typeLine = type;
    c.text = text;
    return c;
}
} // namespace

TEST(CubeAnalytics, BalanceCountsColorsPairsAndLands)
{
    QList<CardFacts> cards = {
        card("Savannah Lions", "W", 1, "Creature — Cat"),
        card("Counterspell", "U", 2, "Instant", "Counter target spell."),
        card("Azorius Charm", "WU", 2, "Instant"),
        card("Sphinx of the Steel Wind", "WUB", 8, "Artifact Creature — Sphinx"),
        card("Sol Ring", "", 1, "Artifact", "{T}: Add {C}{C}."),
        card("Tundra", "", 0, "Land — Plains Island"),
    };
    CardFacts unknown = card("Made Up Card", "", 0, "");
    unknown.known = false;
    cards << unknown;
    CardFacts commander = card("Atraxa", "WUBG", 4, "Legendary Creature");
    commander.commander = true;
    cards << commander;

    QList<BalanceRow> expected = {{"W", 1},  {"U", 1},  {"B", 0},       {"R", 0},   {"G", 0},
                                  {"WU", 1}, {"3+", 1}, {Colorless, 1}, {Lands, 1}, {Unknown, 1}};
    EXPECT_EQ(colorBalance(cards), expected);
    EXPECT_EQ(pairName("WU"), "Azorius");
    EXPECT_EQ(normaliseColors("gw"), "WG");
}

TEST(CubeAnalytics, CurveSkipsLandsAndCapsTheTop)
{
    QList<CardFacts> cards = {
        card("A", "R", 1, "Creature"),
        card("B", "R", 1, "Instant"),
        card("C", "R", 9, "Sorcery"),
        card("D", "RG", 3, "Creature"),
        card("E", "", 0, "Basic Land — Mountain"),
    };
    const auto curves = curveByColor(cards);
    ASSERT_TRUE(curves.contains("R"));
    EXPECT_EQ(curves["R"].value(1), 2);
    EXPECT_EQ(curves["R"].value(CurveTop), 1);
    EXPECT_EQ(curves[Multicolor].value(3), 1);
    EXPECT_FALSE(curves.contains(Lands));
}

TEST(CubeAnalytics, RolesReadRemovalFixingAndRamp)
{
    auto has = [](const CardFacts &c, Role r) { return roles(c).contains(r); };
    EXPECT_TRUE(has(card("Swords to Plowshares", "W", 1, "Instant",
                         "Exile target creature. Its controller gains life equal to its power."),
                    Role::Removal));
    EXPECT_TRUE(
        has(card("Lightning Bolt", "R", 1, "Instant", "Lightning Bolt deals 3 damage to any target."), Role::Removal));
    EXPECT_TRUE(has(card("Counterspell", "U", 2, "Instant", "Counter target spell."), Role::Removal));
    EXPECT_FALSE(has(card("Bojuka Bog", "", 0, "Land", "Exile target player's graveyard."), Role::Removal));
    EXPECT_FALSE(has(card("Grizzly Bears", "G", 2, "Creature — Bear"), Role::Removal));

    EXPECT_TRUE(has(card("Llanowar Elves", "G", 1, "Creature — Elf Druid", "{T}: Add {G}."), Role::Ramp));
    EXPECT_FALSE(has(card("Llanowar Elves", "G", 1, "Creature — Elf Druid", "{T}: Add {G}."), Role::Fixing));
    EXPECT_TRUE(has(card("Birds of Paradise", "G", 1, "Creature", "{T}: Add one mana of any color."), Role::Fixing));
    EXPECT_TRUE(has(card("Cultivate", "G", 3, "Sorcery",
                         "Search your library for up to two basic land cards, reveal those cards, put one onto the "
                         "battlefield tapped and the other into your hand, then shuffle."),
                    Role::Ramp));

    EXPECT_TRUE(has(card("Tundra", "", 0, "Land — Plains Island"), Role::Fixing));
    EXPECT_TRUE(has(card("Adarkar Wastes", "", 0, "Land", "{T}: Add {C}.\n{T}: Add {W} or {U}."), Role::Fixing));
    EXPECT_TRUE(has(card("Evolving Wilds", "", 0, "Land",
                         "{T}, Sacrifice Evolving Wilds: Search your library for a basic land card, put it onto the "
                         "battlefield tapped, then shuffle."),
                    Role::Fixing));
    EXPECT_FALSE(has(card("Mountain", "", 0, "Basic Land — Mountain"), Role::Fixing));
    EXPECT_FALSE(has(card("Tundra", "", 0, "Land — Plains Island"), Role::Ramp));

    QList<CardFacts> cards = {card("Llanowar Elves", "G", 1, "Creature", "{T}: Add {G}."),
                              card("Tundra", "", 0, "Land — Plains Island")};
    QList<RoleRow> expected = {{"G", 0, 0, 1}, {Lands, 0, 1, 0}};
    EXPECT_EQ(roleCounts(cards), expected);
}

TEST(CubeAnalytics, PickHistoryJoinsTheCurrentList)
{
    QList<DraftEngine::CardPickStat> stats = {
        {"bolt", 4, 4, 4, 4, 0},     // first pick each time
        {"Bears", 4, 2, 20, 0, 1},   // late
        {"Filler", 3, 0, 0, 0, 2},   // never chosen
        {"Cut Card", 2, 2, 2, 0, 0}, // no longer in the cube
    };
    auto history = pickHistory({"Bolt", "Bears", "Filler", "New Card", "bolt"}, 4, stats);
    EXPECT_EQ(history.drafts, 4);
    ASSERT_EQ(history.rows.size(), 3);
    EXPECT_EQ(history.rows[0].name, "Bolt");
    EXPECT_DOUBLE_EQ(history.rows[0].averagePick, 1.0);
    EXPECT_EQ(history.rows[1].name, "Bears");
    EXPECT_DOUBLE_EQ(history.rows[1].averagePick, 10.0);
    EXPECT_EQ(history.rows[2].name, "Filler");
    EXPECT_EQ(history.neverChosen, QStringList{"Filler"});
    EXPECT_EQ(history.notOpened, QStringList{"New Card"});
}
