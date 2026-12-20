#include "gtest/gtest.h"
#include <QString>
#include <QTextStream>
#include <libcockatrice/deck_list/deck_list.h>
#include <libcockatrice/deck_list/tree/deck_list_card_node.h>
#include <libcockatrice/deck_list/tree/inner_deck_list_node.h>

namespace
{
QString identity(const QString &name)
{
    return name;
}

DeckList importText(const QString &text)
{
    DeckList deck;
    QString copy(text);
    QTextStream stream(&copy);
    deck.loadFromStream_Plain(stream, false, identity);
    return deck;
}

int countIn(const DeckList &deck, const QString &zone)
{
    int total = 0;
    deck.forEachCard([&](const InnerDecklistNode *node, const DecklistCardNode *card) {
        if (node->getName() == zone) {
            total += card->getNumber();
        }
    });
    return total;
}

bool hasCard(const DeckList &deck, const QString &zone, const QString &name)
{
    bool found = false;
    deck.forEachCard([&](const InnerDecklistNode *node, const DecklistCardNode *card) {
        found = found || (node->getName() == zone && card->getName() == name);
    });
    return found;
}
} // namespace

TEST(CommanderTextImportTest, ArenaStyleExportMarksCommander)
{
    // The layout MTG Arena and Moxfield's "Copy for Arena" produce.
    const DeckList deck = importText("Commander\n"
                                     "1 Atraxa, Praetors' Voice (ONE) 196\n"
                                     "\n"
                                     "Deck\n"
                                     "1 Sol Ring (C21) 263\n"
                                     "98 Forest\n");

    ASSERT_EQ(deck.getCommanders().size(), 1);
    EXPECT_EQ(deck.getCommanders().at(0).name, QStringLiteral("Atraxa, Praetors' Voice"));
    EXPECT_EQ(countIn(deck, DECK_ZONE_MAIN), 100);
    EXPECT_EQ(countIn(deck, DECK_ZONE_SIDE), 0);
    EXPECT_TRUE(hasCard(deck, DECK_ZONE_MAIN, QStringLiteral("Atraxa, Praetors' Voice")));
    EXPECT_FALSE(hasCard(deck, DECK_ZONE_MAIN, QStringLiteral("Commander")));
    EXPECT_FALSE(hasCard(deck, DECK_ZONE_MAIN, QStringLiteral("Deck")));
}

TEST(CommanderTextImportTest, PartnersAndSectionCountsAndSideboard)
{
    const DeckList deck = importText("Commander (2)\n"
                                     "1x Thrasios, Triton Hero\n"
                                     "1x Tymna the Weaver\n"
                                     "\n"
                                     "Mainboard (98):\n"
                                     "1x Sol Ring\n"
                                     "97x Island\n"
                                     "\n"
                                     "Sideboard\n"
                                     "1 Swords to Plowshares\n"
                                     "\n"
                                     "Maybeboard\n"
                                     "1 Mana Crypt\n");

    ASSERT_EQ(deck.getCommanders().size(), 2);
    EXPECT_TRUE(deck.isCommander(QStringLiteral("Thrasios, Triton Hero")));
    EXPECT_TRUE(deck.isCommander(QStringLiteral("Tymna the Weaver")));
    EXPECT_EQ(countIn(deck, DECK_ZONE_MAIN), 100);
    EXPECT_EQ(countIn(deck, DECK_ZONE_SIDE), 1);
    EXPECT_FALSE(hasCard(deck, DECK_ZONE_MAIN, QStringLiteral("Mana Crypt")));
}

TEST(CommanderTextImportTest, ArenaAboutBlockGivesTheDeckName)
{
    const DeckList deck = importText("About\n"
                                     "Name Krenko Goblins\n"
                                     "\n"
                                     "Commander\n"
                                     "1 Krenko, Mob Boss\n"
                                     "\n"
                                     "Deck\n"
                                     "99 Mountain\n");

    EXPECT_EQ(deck.getName(), QStringLiteral("Krenko Goblins"));
    ASSERT_EQ(deck.getCommanders().size(), 1);
    EXPECT_EQ(countIn(deck, DECK_ZONE_MAIN), 100);
}

TEST(CommanderTextImportTest, ListsWithoutCommanderHeaderReadAsBefore)
{
    const DeckList deck = importText("4 Lightning Bolt\n"
                                     "56 Mountain\n"
                                     "\n"
                                     "3 Smash to Smithereens\n");

    EXPECT_TRUE(deck.getCommanders().isEmpty());
    EXPECT_EQ(countIn(deck, DECK_ZONE_MAIN), 60);
    EXPECT_EQ(countIn(deck, DECK_ZONE_SIDE), 3);
}
