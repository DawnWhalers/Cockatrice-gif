#ifndef CUBE_ANALYTICS_H
#define CUBE_ANALYTICS_H

#include "draft_engine.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

/**
 * @brief Charts of a whole cube: color balance, curve by color, roles, sample
 * packs and pick history.
 *
 * Pure functions over card facts the client looks up in its card database, so
 * the desktop and web clients can show the same numbers and tests can check them.
 * The web client (webatrice cubeAnalytics.ts) follows the same rules; keep the two
 * in step.
 */
namespace CubeAnalytics
{
/** @brief What the charts need to know about one card of the cube. */
struct CardFacts
{
    QString name{};
    QString colors{};   ///< color letters of the card, from WUBRG; empty for colorless
    int manaValue = 0;  ///< mana value
    QString typeLine{}; ///< "Legendary Creature — Elf Druid"
    QString text{};     ///< rules text
    bool commander = false;
    bool known = true; ///< false when the card database has no such card
};

/** @brief The five colors in WUBRG order, then the other groups of the charts. */
inline const QStringList Colors = {"W", "U", "B", "R", "G"};
inline const QString Multicolor = QStringLiteral("Multicolor");
inline const QString Colorless = QStringLiteral("Colorless");
inline const QString Lands = QStringLiteral("Lands");
inline const QString Unknown = QStringLiteral("Unknown");

/** @brief Color letters in WUBRG order, upper case, each once. */
QString normaliseColors(const QString &colors);

bool isLand(const CardFacts &card);

/**
 * @brief The slot a card fills in the color balance: a color letter, a pair of
 * letters for a two-color card ("WU"), "3+" for three or more colors,
 * Colorless, Lands or Unknown.
 */
QString balanceSlot(const CardFacts &card);

/** @brief The guild name of a color pair ("WU" is Azorius), or the pair itself. */
QString pairName(const QString &pair);

/** @brief One row of the color balance. */
struct BalanceRow
{
    QString slot{};
    int count = 0;
    bool operator==(const BalanceRow &other) const = default;
};

/**
 * @brief Cards per slot: the five colors, then each two-color pair present,
 * then "3+", Colorless, Lands and Unknown when present. Commanders are left out.
 */
QList<BalanceRow> colorBalance(const QList<CardFacts> &cards);

/** @brief The color group of the curve and role charts: a color letter, Multicolor, Colorless, Lands or Unknown. */
QString colorGroup(const CardFacts &card);

/** @brief Highest mana value with its own column; higher ones share the last column. */
constexpr int CurveTop = 7;

/**
 * @brief Nonland cards of each color group by mana value, 0 to CurveTop or more.
 * Only groups with a card are in the map; each list has CurveTop + 1 counts.
 */
QMap<QString, QList<int>> curveByColor(const QList<CardFacts> &cards);

enum class Role
{
    Removal,
    Fixing,
    Ramp,
};

/**
 * @brief The roles a card plays, read roughly from its rules text and type line.
 *
 * Removal: destroys, exiles, bounces, shrinks, fights or deals damage to a
 * creature or permanent of an opponent, or counters a spell. Fixing: a land that
 * makes two or more colors, or a card that makes mana of any color, fetches a
 * land or makes a Treasure. Ramp: a nonland card that adds mana or puts lands
 * onto the battlefield.
 */
QList<Role> roles(const CardFacts &card);

/** @brief Cards of each role in each color group (lands are their own group). */
struct RoleRow
{
    QString group{};
    int removal = 0;
    int fixing = 0;
    int ramp = 0;
    bool operator==(const RoleRow &other) const = default;
};

/** @brief Role counts for the five colors, Multicolor, Colorless and Lands, in that order, when present. */
QList<RoleRow> roleCounts(const QList<CardFacts> &cards);

/** @brief How one card drafts, over the cube's recorded drafts. */
struct PickRow
{
    QString name{};
    int dealt = 0;
    int picked = 0;
    int firstPicks = 0;
    int randomPicks = 0;
    double averagePick = 0; ///< 0 when nobody chose it
    bool operator==(const PickRow &other) const = default;
};

/** @brief The pick history read for the charts. */
struct PickHistory
{
    int drafts = 0;
    QList<PickRow> rows;     ///< every card of the cube that was opened, earliest average pick first
    QStringList neverChosen; ///< opened, but only ever taken at random or left in the pack
    QStringList notOpened;   ///< in the cube, never opened in a recorded draft
};

/**
 * @brief Joins the server's pick sums with the cube's current list.
 *
 * Cards no longer in the cube are left out. Rows with a player's pick come
 * first, earliest average pick first; cards never chosen follow.
 */
PickHistory pickHistory(const QStringList &cubeCardNames, int drafts, const QList<DraftEngine::CardPickStat> &stats);
} // namespace CubeAnalytics

#endif
