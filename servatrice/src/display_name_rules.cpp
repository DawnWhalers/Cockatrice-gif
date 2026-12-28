#include "display_name_rules.h"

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

} // namespace DisplayNameRules
