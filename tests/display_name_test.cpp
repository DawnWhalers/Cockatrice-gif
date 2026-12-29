#include "avatar_rules.h"
#include "display_name_rules.h"

#include <gtest/gtest.h>
#include <libcockatrice/protocol/ai_agent_tag.h>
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
TEST(AiTagLookAlikeTest, RejectsTheTagAndItsLookAlikes)
{
    for (const QString &name : {QString("[AI] Bob"), QString("[ai]Bob"), QString("Bob [AI]"), QString("(AI) Bob"),
                                QString("{ A I } Bob"), QString("<A.I.> Bob"), QString("[A-I] Bob"), QString("AI"),
                                QString("A.I."), QString("a-i"), QString("AI_Bob"), QString("AI-Bob"),
                                QString("AI: Bob"), QString("A.I. Bob"), QString("AI Bob"), QString("[Al] Bob"),
                                QString("[A1] Bob"), QString("[A|] Bob"),
                                // Cyrillic A and Ukrainian I, full-width brackets
                                QString::fromUtf8("[\u0410\u0406] Bob"), QString::fromUtf8("\uFF3BAI\uFF3D Bob")}) {
        EXPECT_TRUE(DisplayNameRules::looksLikeAiTag(name)) << name.toStdString();
        EXPECT_FALSE(valid(name)) << name.toStdString();
    }
}

TEST(AiTagLookAlikeTest, KeepsOrdinaryNames)
{
    for (const QString &name : {QString("Ai"), QString("Al"), QString("Ai Tanaka"), QString("Al Bundy"),
                                QString("Alice"), QString("Aiden"), QString("Ali"), QString("Alan Turing"),
                                QString("Daisy"), QString("Kai"), QString("Mr. Spike (Rakdos)"),
                                QString("Plain Jane"), QString("Claude")}) {
        EXPECT_FALSE(DisplayNameRules::looksLikeAiTag(name)) << name.toStdString();
    }
}

TEST(AiTagLookAlikeTest, ErrorExplainsTheTag)
{
    QString error;
    EXPECT_FALSE(DisplayNameRules::isValid("AI Bob", {}, error));
    EXPECT_EQ(error, QString("Names can't look like the [AI] tag. The server adds that tag to AI agents itself."));
}

TEST(AiAgentTagTest, AddsTheTagInFrontOfTheChosenName)
{
    EXPECT_EQ(AiAgentTag::taggedName("Claudette", "ClaudeBot"), QString("[AI] Claudette"));
    // With no name picked, the login name shows behind the tag.
    EXPECT_EQ(AiAgentTag::taggedName("", "ClaudeBot"), QString("[AI] ClaudeBot"));
    EXPECT_EQ(AiAgentTag::withoutTag("[AI] Claudette"), QString("Claudette"));
    EXPECT_EQ(AiAgentTag::withoutTag("Claudette"), QString("Claudette"));
}

TEST(AiAgentTagTest, TagIsCountedOutsideTheNameLimit)
{
    // A 24-character chosen name is fine; the shown name is longer because of the tag.
    const QString chosen = QString(24, QChar('x'));
    EXPECT_TRUE(valid(chosen));
    EXPECT_EQ(AiAgentTag::taggedName(chosen, "ClaudeBot").size(), 29);
}

TEST(AiAgentTagTest, FlagSurvivesTheWireAndOldMessagesLackIt)
{
    ServerInfo_User agent;
    agent.set_name("ClaudeBot");
    agent.set_display_name("[AI] Claudette");
    agent.set_is_ai_agent(true);
    agent.set_ai_operator("Andy");
    std::string wire;
    ASSERT_TRUE(agent.SerializeToString(&wire));
    ServerInfo_User parsed;
    ASSERT_TRUE(parsed.ParseFromString(wire));
    EXPECT_TRUE(AiAgentTag::isAiAgent(parsed));
    EXPECT_EQ(parsed.ai_operator(), "Andy");
    EXPECT_EQ(userDisplayName(parsed), QString("[AI] Claudette"));

    ServerInfo_User human;
    human.set_name("dawnwhalers");
    EXPECT_FALSE(AiAgentTag::isAiAgent(human));
}

TEST(AvatarRulesTest, TakesPictureFormatsOnly)
{
    EXPECT_TRUE(AvatarRules::isAcceptedImage(QByteArray()));
    EXPECT_TRUE(AvatarRules::isAcceptedImage(QByteArray("\x89PNG\r\n\x1a\nrest", 12)));
    EXPECT_TRUE(AvatarRules::isAcceptedImage(QByteArray("\xff\xd8\xff\xe0rest", 8)));
    EXPECT_TRUE(AvatarRules::isAcceptedImage(QByteArray("GIF89a....")));
    EXPECT_TRUE(AvatarRules::isAcceptedImage(QByteArray("RIFF\x10\0\0\0WEBPVP8 ", 16)));
    EXPECT_FALSE(AvatarRules::isAcceptedImage(QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\"/>")));
    EXPECT_FALSE(AvatarRules::isAcceptedImage(QByteArray("hello")));
}
} // namespace
