#include "gtest/gtest.h"
#include <QString>
#include <libcockatrice/deck_list/deck_list.h>

namespace
{
const QString kCommanderDeck = QStringLiteral(R"(<?xml version="1.0"?><cockatrice_deck version="1">)"
                                              R"(<deckname>Atraxa</deckname>)"
                                              R"(<commanders>)"
                                              R"(<commander providerId="abc-123">Atraxa, Praetors' Voice</commander>)"
                                              R"(<commander providerId="">Thrasios, Triton Hero</commander>)"
                                              R"(</commanders>)"
                                              R"(<comments></comments>)"
                                              R"(<zone name="main">)"
                                              R"(<card number="1" name="Atraxa, Praetors' Voice"/>)"
                                              R"(<card number="1" name="Thrasios, Triton Hero"/>)"
                                              R"(<card number="98" name="Forest"/>)"
                                              R"(</zone>)"
                                              R"(</cockatrice_deck>)");

const QString kPlainDeck = QStringLiteral(R"(<?xml version="1.0"?><cockatrice_deck version="1">)"
                                          R"(<deckname>Burn</deckname><comments></comments>)"
                                          R"(<zone name="main"><card number="4" name="Lightning Bolt"/></zone>)"
                                          R"(</cockatrice_deck>)");
} // namespace

TEST(CommanderDeckFileTest, ReadsCommandersInOrder)
{
    DeckList deck;
    ASSERT_TRUE(deck.loadFromString_Native(kCommanderDeck));

    const auto commanders = deck.getCommanders();
    ASSERT_EQ(commanders.size(), 2);
    EXPECT_EQ(commanders[0].name, QStringLiteral("Atraxa, Praetors' Voice"));
    EXPECT_EQ(commanders[0].providerId, QStringLiteral("abc-123"));
    EXPECT_EQ(commanders[1].name, QStringLiteral("Thrasios, Triton Hero"));
    EXPECT_TRUE(deck.isCommander(QStringLiteral("Thrasios, Triton Hero")));
    EXPECT_FALSE(deck.isCommander(QStringLiteral("Forest")));

    // Commanders stay in the main deck, so a Commander deck still counts 100 cards.
    EXPECT_EQ(deck.getCardList({DECK_ZONE_MAIN}).size(), 3);
}

TEST(CommanderDeckFileTest, RoundTripsThroughNativeFormat)
{
    DeckList original;
    ASSERT_TRUE(original.loadFromString_Native(kCommanderDeck));

    DeckList reloaded;
    ASSERT_TRUE(reloaded.loadFromString_Native(original.writeToString_Native()));

    EXPECT_EQ(reloaded.getCommanders(), original.getCommanders());
    EXPECT_EQ(reloaded.writeToString_Native(), original.writeToString_Native());
    EXPECT_EQ(reloaded.getDeckHash(), original.getDeckHash());
}

TEST(CommanderDeckFileTest, SetAndClearCommanders)
{
    DeckList deck;
    ASSERT_TRUE(deck.loadFromString_Native(kPlainDeck));
    deck.setCommanders({{QStringLiteral("Lightning Bolt"), QString()}});

    DeckList reloaded;
    ASSERT_TRUE(reloaded.loadFromString_Native(deck.writeToString_Native()));
    ASSERT_EQ(reloaded.getCommanders().size(), 1);

    reloaded.setCommanders({});
    EXPECT_FALSE(reloaded.writeToString_Native().contains(QStringLiteral("commanders")));
}

TEST(CommanderDeckFileTest, DecksWithoutCommandersSerialiseAsBefore)
{
    DeckList deck;
    ASSERT_TRUE(deck.loadFromString_Native(kPlainDeck));
    EXPECT_TRUE(deck.getCommanders().isEmpty());
    EXPECT_FALSE(deck.writeToString_Native().contains(QStringLiteral("commander")));
}

TEST(CommanderDeckFileTest, CommandersAloneMakeDeckNonBlank)
{
    DeckList deck;
    deck.setCommanders({{QStringLiteral("Atraxa, Praetors' Voice"), QString()}});
    EXPECT_FALSE(deck.getMetadata().isEmpty());
}

TEST(CommanderDeckFileTest, IgnoresUnknownChildrenAndDuplicates)
{
    const QString deckText = QStringLiteral(R"(<?xml version="1.0"?><cockatrice_deck version="1">)"
                                            R"(<commanders><foo>bar</foo>)"
                                            R"(<commander>Atraxa, Praetors' Voice</commander>)"
                                            R"(<commander>Atraxa, Praetors' Voice</commander>)"
                                            R"(<commander></commander></commanders>)"
                                            R"(<zone name="main"><card number="1" name="Atraxa, Praetors' Voice"/></zone>)"
                                            R"(</cockatrice_deck>)");
    DeckList deck;
    ASSERT_TRUE(deck.loadFromString_Native(deckText));
    ASSERT_EQ(deck.getCommanders().size(), 1);
    EXPECT_EQ(deck.getCardList({DECK_ZONE_MAIN}).size(), 1);
}
