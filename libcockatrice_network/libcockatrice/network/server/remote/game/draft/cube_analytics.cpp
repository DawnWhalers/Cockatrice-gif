#include "cube_analytics.h"

#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace CubeAnalytics
{
namespace
{
const QMap<QString, QString> &pairNames()
{
    static const QMap<QString, QString> names = {
        {"WU", "Azorius"}, {"UB", "Dimir"}, {"BR", "Rakdos"},  {"RG", "Gruul"}, {"WG", "Selesnya"},
        {"WB", "Orzhov"},  {"UR", "Izzet"}, {"BG", "Golgari"}, {"WR", "Boros"}, {"UG", "Simic"},
    };
    return names;
}

/** @brief The rules text in lower case, with the card's own name read as "this". */
QString readableText(const CardFacts &card)
{
    QString text = card.text.toLower();
    if (!card.name.isEmpty()) {
        text.replace(card.name.toLower(), QStringLiteral("this"));
    }
    return text;
}

/** @brief Colors of mana the text adds ("add {w} or {u}", "mana of any color"). */
QSet<QChar> addedColors(const QString &text)
{
    QSet<QChar> colors;
    static const QRegularExpression addClause(QStringLiteral("\\badd ([^.]*)"));
    static const QRegularExpression symbol(QStringLiteral("\\{([wubrg])(?:/[wubrgp])?\\}"));
    auto clauses = addClause.globalMatch(text);
    while (clauses.hasNext()) {
        const QString clause = clauses.next().captured(1);
        if (clause.contains(QStringLiteral("any color")) || clause.contains(QStringLiteral("any one color")) ||
            clause.contains(QStringLiteral("any combination of colors")) ||
            clause.contains(QStringLiteral("any type"))) {
            for (const QChar c : QStringLiteral("WUBRG")) {
                colors.insert(c);
            }
        }
        auto symbols = symbol.globalMatch(clause);
        while (symbols.hasNext()) {
            colors.insert(symbols.next().captured(1).at(0).toUpper());
        }
    }
    return colors;
}

QSet<QChar> basicTypeColors(const QString &typeLine)
{
    QSet<QChar> colors;
    const QString type = typeLine.toLower();
    const QList<QPair<QString, QChar>> basics = {
        {"plains", 'W'}, {"island", 'U'}, {"swamp", 'B'}, {"mountain", 'R'}, {"forest", 'G'}};
    for (const auto &[name, color] : basics) {
        if (type.contains(QRegularExpression(QStringLiteral("\\b%1\\b").arg(name)))) {
            colors.insert(color);
        }
    }
    return colors;
}

bool matchesAny(const QString &text, const QList<QRegularExpression> &patterns)
{
    return std::any_of(patterns.cbegin(), patterns.cend(),
                       [&text](const QRegularExpression &pattern) { return pattern.match(text).hasMatch(); });
}

bool isRemoval(const QString &text)
{
    static const QList<QRegularExpression> patterns = {
        // destroy or exile a creature or permanent, not a card in a graveyard
        QRegularExpression(QStringLiteral("\\b(destroy|exile) (target|each|all|another target|up to \\w+ "
                                          "(other )?target)[^.]*?\\b(creature|permanent|artifact|enchantment|"
                                          "planeswalker)s?\\b(?! cards?)")),
        // damage to a creature, a planeswalker or any target
        QRegularExpression(QStringLiteral("\\bdeals? [^.]*damage to (any target|[^.]*\\bcreatures?\\b|"
                                          "[^.]*\\bplaneswalkers?\\b)")),
        // shrinking
        QRegularExpression(QStringLiteral("\\bgets? -(\\d+|x)/-(\\d+|x)")),
        // bouncing
        QRegularExpression(QStringLiteral("\\breturn (target|up to \\w+ target|each|all)[^.]*\\b(creature|"
                                          "nonland permanent|permanent)s?\\b[^.]*\\bto (its|their) owners?'?s? "
                                          "hands?")),
        QRegularExpression(QStringLiteral("\\bfights? (target|another target|up to one target)")),
        QRegularExpression(QStringLiteral("\\bcounter target [^.]*spell")),
        QRegularExpression(QStringLiteral("\\b(target|each) (player|opponent) sacrifices")),
    };
    return matchesAny(text, patterns);
}

bool isRamp(const QString &text)
{
    static const QList<QRegularExpression> patterns = {
        QRegularExpression(QStringLiteral("\\badd (\\{|one mana|two mana|three mana|x mana|mana|an amount)")),
        QRegularExpression(QStringLiteral("\\bsearch your library for [^.]*\\blands? cards?[^.]*onto the "
                                          "battlefield")),
        QRegularExpression(QStringLiteral("\\bput (a|an|up to \\w+) (basic )?land cards? from your hand onto the "
                                          "battlefield")),
        QRegularExpression(QStringLiteral("\\bplay (an|\\w+) additional lands?")),
        QRegularExpression(QStringLiteral("\\btreasure tokens?\\b|\\bcreate (a|an|\\w+) treasure")),
    };
    return matchesAny(text, patterns);
}

bool isFixingSpell(const QString &text)
{
    static const QList<QRegularExpression> patterns = {
        QRegularExpression(QStringLiteral("\\bsearch your library for [^.]*\\blands? cards?")),
        QRegularExpression(QStringLiteral("\\btreasure tokens?\\b|\\bcreate (a|an|\\w+) treasure")),
    };
    return addedColors(text).size() >= 2 || matchesAny(text, patterns);
}
} // namespace

QString normaliseColors(const QString &colors)
{
    QString result;
    const QString upper = colors.toUpper();
    for (const QString &color : Colors) {
        if (upper.contains(color)) {
            result += color;
        }
    }
    return result;
}

bool isLand(const CardFacts &card)
{
    return card.typeLine.contains(
        QRegularExpression(QStringLiteral("\\bland\\b"), QRegularExpression::CaseInsensitiveOption));
}

QString pairName(const QString &pair)
{
    return pairNames().value(pair, pair);
}

QString balanceSlot(const CardFacts &card)
{
    if (!card.known) {
        return Unknown;
    }
    if (isLand(card)) {
        return Lands;
    }
    const QString colors = normaliseColors(card.colors);
    if (colors.isEmpty()) {
        return Colorless;
    }
    if (colors.size() >= 3) {
        return QStringLiteral("3+");
    }
    return colors;
}

QList<BalanceRow> colorBalance(const QList<CardFacts> &cards)
{
    QMap<QString, int> counts;
    for (const auto &card : cards) {
        if (!card.commander) {
            ++counts[balanceSlot(card)];
        }
    }
    QList<BalanceRow> rows;
    for (const QString &color : Colors) {
        rows.append({color, counts.value(color)});
    }
    // Pairs in the usual order: the allied pairs, then the enemy pairs.
    for (const QString pair : {"WU", "UB", "BR", "RG", "WG", "WB", "UR", "BG", "WR", "UG"}) {
        if (counts.value(pair) > 0) {
            rows.append({pair, counts.value(pair)});
        }
    }
    for (const QString &slot : {QStringLiteral("3+"), Colorless, Lands, Unknown}) {
        if (counts.value(slot) > 0) {
            rows.append({slot, counts.value(slot)});
        }
    }
    return rows;
}

QString colorGroup(const CardFacts &card)
{
    if (!card.known) {
        return Unknown;
    }
    if (isLand(card)) {
        return Lands;
    }
    const QString colors = normaliseColors(card.colors);
    if (colors.isEmpty()) {
        return Colorless;
    }
    return colors.size() == 1 ? colors : Multicolor;
}

QMap<QString, QList<int>> curveByColor(const QList<CardFacts> &cards)
{
    QMap<QString, QList<int>> curves;
    for (const auto &card : cards) {
        const QString group = colorGroup(card);
        if (group == Lands || group == Unknown || card.commander) {
            continue;
        }
        auto &curve = curves[group];
        if (curve.isEmpty()) {
            curve = QList<int>(CurveTop + 1, 0);
        }
        ++curve[std::clamp(card.manaValue, 0, CurveTop)];
    }
    return curves;
}

QList<Role> roles(const CardFacts &card)
{
    QList<Role> result;
    if (!card.known) {
        return result;
    }
    const QString text = readableText(card);
    if (isLand(card)) {
        QSet<QChar> colors = addedColors(text) + basicTypeColors(card.typeLine);
        const bool fetches = text.contains(QRegularExpression(QStringLiteral("\\bsearch your library for")));
        if (colors.size() >= 2 || fetches) {
            result.append(Role::Fixing);
        }
        return result;
    }
    if (isRemoval(text)) {
        result.append(Role::Removal);
    }
    if (isFixingSpell(text)) {
        result.append(Role::Fixing);
    }
    if (isRamp(text)) {
        result.append(Role::Ramp);
    }
    return result;
}

QList<RoleRow> roleCounts(const QList<CardFacts> &cards)
{
    QMap<QString, RoleRow> rows;
    for (const auto &card : cards) {
        const QString group = colorGroup(card);
        if (group == Unknown) {
            continue;
        }
        RoleRow &row = rows[group];
        row.group = group;
        for (const Role role : roles(card)) {
            switch (role) {
                case Role::Removal:
                    ++row.removal;
                    break;
                case Role::Fixing:
                    ++row.fixing;
                    break;
                case Role::Ramp:
                    ++row.ramp;
                    break;
            }
        }
    }
    QList<RoleRow> ordered;
    QStringList order = Colors;
    order << Multicolor << Colorless << Lands;
    for (const QString &group : order) {
        if (rows.contains(group)) {
            ordered.append(rows.value(group));
        }
    }
    return ordered;
}

PickHistory pickHistory(const QStringList &cubeCardNames, int drafts, const QList<DraftEngine::CardPickStat> &stats)
{
    PickHistory history;
    history.drafts = drafts;
    QMap<QString, DraftEngine::CardPickStat> byName;
    for (const auto &stat : stats) {
        byName.insert(stat.name.toLower(), stat);
    }
    QSet<QString> seen;
    for (const QString &name : cubeCardNames) {
        const QString key = name.toLower();
        if (seen.contains(key)) {
            continue;
        }
        seen.insert(key);
        const auto it = byName.constFind(key);
        if (it == byName.cend() || it->dealt == 0) {
            history.notOpened.append(name);
            continue;
        }
        PickRow row;
        row.name = name;
        row.dealt = it->dealt;
        row.picked = it->picked;
        row.firstPicks = it->firstPicks;
        row.randomPicks = it->randomPicks;
        row.averagePick = it->picked > 0 ? static_cast<double>(it->pickSum) / it->picked : 0;
        if (it->picked == 0) {
            history.neverChosen.append(name);
        }
        history.rows.append(row);
    }
    std::stable_sort(history.rows.begin(), history.rows.end(), [](const PickRow &a, const PickRow &b) {
        if ((a.picked > 0) != (b.picked > 0)) {
            return a.picked > 0;
        }
        if (a.averagePick != b.averagePick) {
            return a.averagePick < b.averagePick;
        }
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return history;
}
} // namespace CubeAnalytics
