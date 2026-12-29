#include "display_name_rules.h"

#include <QRegularExpression>

namespace DisplayNameRules
{

QString normalize(const QString &raw)
{
    return raw.normalized(QString::NormalizationForm_C).simplified();
}

bool isValid(const QString &displayName, const Limits &limits, QString &error)
{
    const int minLength = qMax(1, limits.minLength);
    const int maxLength = qMax(minLength, limits.maxLength);

    if (displayName != normalize(displayName)) {
        error = QStringLiteral("Display names can't start or end with a space or have two spaces in a row.");
        return false;
    }
    if (displayName.length() < minLength || displayName.length() > maxLength) {
        error = QStringLiteral("Display names must be %1 to %2 characters long.").arg(minLength).arg(maxLength);
        return false;
    }

    const QString punctuation = QString::fromLatin1(allowedPunctuation);
    bool hasLetterOrNumber = false;
    for (const QChar c : displayName) {
        if (c.isLetterOrNumber()) {
            hasLetterOrNumber = true;
        } else if (c != QLatin1Char(' ') && !punctuation.contains(c)) {
            error = QStringLiteral("Display names can use letters, numbers, spaces and %1 only.").arg(punctuation);
            return false;
        }
    }
    if (!hasLetterOrNumber) {
        error = QStringLiteral("Display names need at least one letter or number.");
        return false;
    }

    if (looksLikeAiTag(displayName)) {
        error = QStringLiteral("Names can't look like the [AI] tag. The server adds that tag to AI agents itself.");
        return false;
    }

    if (displayName.compare(QStringLiteral("servatrice"), Qt::CaseInsensitive) == 0) {
        error = QStringLiteral("That display name is reserved.");
        return false;
    }
    for (const QString &word : limits.disallowedWords) {
        const QString trimmed = word.trimmed();
        if (!trimmed.isEmpty() && displayName.contains(trimmed, Qt::CaseInsensitive)) {
            error = QStringLiteral("That display name contains a word this server doesn't allow.");
            return false;
        }
    }
    return true;
}

namespace
{
/** Maps one character to the plain ASCII letter it can pass for, or returns it lower-cased. */
QChar foldLookAlike(QChar c)
{
    switch (c.unicode()) {
        case 0x0410: // Cyrillic A
        case 0x0430: // Cyrillic a
        case 0x0391: // Greek Alpha
        case 0x03B1: // Greek alpha
        case 0x1D00: // small capital A
            return QLatin1Char('a');
        case 0x0406: // Cyrillic I (Ukrainian)
        case 0x0456: // Cyrillic i (Ukrainian)
        case 0x04C0: // Cyrillic palochka
        case 0x04CF: // Cyrillic small palochka
        case 0x0399: // Greek Iota
        case 0x03B9: // Greek iota
        case 0x0131: // dotless i
        case 0x01C0: // dental click, a bar
        case 0x026A: // small capital I
        case 'l':
        case 'L':
        case '1':
        case '|':
        case '!':
            return QLatin1Char('i');
        default:
            return c.toLower();
    }
}

/** Width, accents and case folded, look-alikes mapped; keeps one character per character of the result. */
QString skeleton(const QString &name)
{
    const QString decomposed = name.normalized(QString::NormalizationForm_KD);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.category() == QChar::Mark_NonSpacing || c.category() == QChar::Mark_SpacingCombining ||
            c.category() == QChar::Mark_Enclosing) {
            continue;
        }
        out.append(foldLookAlike(c));
    }
    return out;
}
} // namespace

bool looksLikeAiTag(const QString &name)
{
    const QString folded = skeleton(name);

    // "AI" between brackets anywhere: "(AI) Bob", "Bob (A.I.)", "[ai]Bob", "{ A I }".
    static const QRegularExpression bracketed(QStringLiteral(R"([(\[{<]\s*a[\s._'\-]*i[\s._'\-]*[)\]}>])"), QRegularExpression::UseUnicodePropertiesOption);
    if (bracketed.match(folded).hasMatch()) {
        return true;
    }

    const QString plain = name.normalized(QString::NormalizationForm_KD);
    // Capital A then a second letter that isn't lower case: "AI", "A1", "AL", but not "Ai" or "Al".
    const bool capitals = plain.size() >= 2 && plain.at(0).isUpper() && !plain.at(1).isLower();

    // The whole name is just "AI": "AI", "A.I.", "a-i". The given names "Ai" and "Al" stay allowed.
    static const QRegularExpression alone(QStringLiteral(R"(^[\W_]*a[\W_]*i[\W_]*$)"), QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression twoLetters(QStringLiteral(R"(^a[a-z]$)"), QRegularExpression::UseUnicodePropertiesOption);
    if (alone.match(folded).hasMatch() && (capitals || !twoLetters.match(folded).hasMatch())) {
        return true;
    }

    // A leading "AI" set off by punctuation: "AI_Bob", "AI-Bob", "AI: Bob", "A.I. Bob", "AI. Bob".
    static const QRegularExpression leadingPunct(QStringLiteral(R"(^[\W_]*a[._'\-]*i\s*[^\w\s]|^[\W_]*a[._'\-]*i_)"), QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression dotted(QStringLiteral(R"(^[\W_]*a[._'\-]+i(?:[\W_]|$))"), QRegularExpression::UseUnicodePropertiesOption);
    if (leadingPunct.match(folded).hasMatch() || dotted.match(folded).hasMatch()) {
        return true;
    }

    // A leading "AI " in capitals, like the tag without its brackets ("AI Bob", "A1 Bob").
    // "Ai Tanaka" and "Al Bundy" (lower-case second letter) stay allowed.
    if (capitals && folded.size() >= 3 && folded.at(0) == QLatin1Char('a') && folded.at(1) == QLatin1Char('i') &&
        folded.at(2).isSpace()) {
        return true;
    }
    return false;
}

} // namespace DisplayNameRules
