#ifndef DISPLAY_NAME_RULES_H
#define DISPLAY_NAME_RULES_H

#include <QString>
#include <QStringList>

/**
 * Rules for the display name a player shows to others in games, chat and user
 * lists. The login name stays the account's identity; the display name is only
 * what people see. These checks need no database, so the uniqueness check lives
 * in the database interface instead.
 */
namespace DisplayNameRules
{
struct Limits
{
    int minLength = 2;
    int maxLength = 24;
    /** Words a display name may not contain, compared without case (the same list as for user names). */
    QStringList disallowedWords;
};

/** Punctuation allowed besides letters, digits and single spaces. */
inline constexpr const char *allowedPunctuation = "_-.'!?&()";

/** Trims the name and folds runs of whitespace into one space. An empty result means "no display name". */
QString normalize(const QString &raw);

/**
 * Checks an already normalized, non-empty display name. On failure @p error holds
 * one sentence the client can show as is.
 */
bool isValid(const QString &displayName, const Limits &limits, QString &error);

/**
 * Whether a name could pass for the "[AI] " tag the server adds to AI agents, such as
 * "(AI) Bob", "(Al) Bob" with a lower-case L, "A.I. Bob", "AI_Bob", "AI Bob" in capitals
 * or "Bob (ai)". Folds width, accents, case and look-alike letters (Cyrillic and Greek A
 * and I; l, 1, | and ! for I) first. Plain names that only start with the letters, like
 * "Aiden", "Ai Tanaka" or "Al Bundy", pass. isValid() refuses these for every account,
 * so humans can't fake the tag and agents can't add a second one.
 */
bool looksLikeAiTag(const QString &name);
} // namespace DisplayNameRules

#endif // DISPLAY_NAME_RULES_H
