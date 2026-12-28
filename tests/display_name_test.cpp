#include "display_name_rules.h"

#include <gtest/gtest.h>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>
#include <libcockatrice/protocol/user_display_name.h>

namespace
{
bool valid(const QString &name, const DisplayNameRules::Limits &limits = {})
{
    QString error;
    return DisplayNameRules::isValid(name, limits, error);
}

TEST(DisplayNameRulesTest, NormalizeTrimsAndFoldsSpaces)
{
    EXPECT_EQ(DisplayNameRules::normalize("  Ada   the  Great "), QString("Ada the Great"));
    EXPECT_TRUE(DisplayNameRules::normalize("   ").isEmpty());
}

TEST(DisplayNameRulesTest, NormalizeComposesAccents)
{
    // "e" followed by a combining acute accent becomes one character.
    const QString decomposed = QString("Jos") + QChar('e') + QChar(0x0301);
    EXPECT_EQ(DisplayNameRules::normalize(decomposed), QString("Jos") + QChar(0x00E9));
    EXPECT_TRUE(valid(DisplayNameRules::normalize(decomposed)));
}

TEST(DisplayNameRulesTest, AcceptsOrdinaryNames)
{
    EXPECT_TRUE(valid("Andy"));
    EXPECT_TRUE(valid("Dawn Whaler"));
    EXPECT_TRUE(valid("Mr. Spike (Rakdos)"));
    EXPECT_TRUE(valid("O'Brien & Co!"));
    EXPECT_TRUE(valid(QString::fromUtf8("Zoë")));
    EXPECT_TRUE(valid(QString::fromUtf8("東京")));
}

TEST(DisplayNameRulesTest, RejectsBadCharactersAndSpacing)
{
    EXPECT_FALSE(valid("bad<tag>"));
    EXPECT_FALSE(valid("@everyone"));
    EXPECT_FALSE(valid("two  spaces"));
    EXPECT_FALSE(valid(" leading"));
    EXPECT_FALSE(valid("tab\there"));
    EXPECT_FALSE(valid(QString::fromUtf8("smile \xF0\x9F\x98\x80")));
    EXPECT_FALSE(valid("..."));
}

TEST(DisplayNameRulesTest, RespectsLengthLimits)
{
    DisplayNameRules::Limits limits;
    EXPECT_FALSE(valid("A", limits));
    EXPECT_TRUE(valid("Ab", limits));
    EXPECT_TRUE(valid(QString(24, 'a'), limits));
    EXPECT_FALSE(valid(QString(25, 'a'), limits));

    limits.minLength = 4;
    limits.maxLength = 6;
    EXPECT_FALSE(valid("abc", limits));
    EXPECT_TRUE(valid("abcdef", limits));
    EXPECT_FALSE(valid("abcdefg", limits));
}

TEST(DisplayNameRulesTest, RejectsReservedAndDisallowedWords)
{
    DisplayNameRules::Limits limits;
    limits.disallowedWords = {"admin", " mod "};
    EXPECT_FALSE(valid("Servatrice", limits));
    EXPECT_FALSE(valid("The Admin", limits));
    EXPECT_FALSE(valid("MODERATOR", limits));
    EXPECT_TRUE(valid("Player One", limits));
}

TEST(DisplayNameRulesTest, ErrorIsASentence)
{
    QString error;
    EXPECT_FALSE(DisplayNameRules::isValid("x", {}, error));
    EXPECT_EQ(error, QString("Display names must be 2 to 24 characters long."));
}

TEST(UserDisplayNameTest, FallsBackToUserName)
{
    ServerInfo_User user;
    user.set_name("dawnwhalers");
    EXPECT_EQ(userDisplayName(user), QString("dawnwhalers"));
    EXPECT_FALSE(userHasDisplayName(user));

    user.set_display_name("");
    EXPECT_EQ(userDisplayName(user), QString("dawnwhalers"));
    EXPECT_FALSE(userHasDisplayName(user));
}

TEST(UserDisplayNameTest, UsesDisplayNameWhenSet)
{
    ServerInfo_User user;
    user.set_name("dawnwhalers");
    user.set_display_name(QString::fromUtf8("Andy the Brave").toStdString());
    EXPECT_EQ(userDisplayName(user), QString("Andy the Brave"));
    EXPECT_TRUE(userHasDisplayName(user));

    user.set_display_name("dawnwhalers");
    EXPECT_FALSE(userHasDisplayName(user));
}

TEST(UserDisplayNameTest, OldMessagesWithoutTheFieldStillParse)
{
    // A user record written by an old server has no display_name field at all.
    ServerInfo_User oldUser;
    oldUser.set_name("olduser");
    std::string wire;
    ASSERT_TRUE(oldUser.SerializeToString(&wire));

    ServerInfo_User parsed;
    ASSERT_TRUE(parsed.ParseFromString(wire));
    EXPECT_FALSE(parsed.has_display_name());
    EXPECT_EQ(userDisplayName(parsed), QString("olduser"));
}
} // namespace
