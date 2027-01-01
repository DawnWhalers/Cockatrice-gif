#ifndef DRAFT_PACK_BUILDER_H
#define DRAFT_PACK_BUILDER_H

#include "draft_types.h"

#include <QHash>
#include <QString>

/** @brief The packs of one round: one pack per seat, and how that round is picked. */
struct DraftRound
{
    QList<DraftPack> packs;
    int picksPerTurn = 1;
    /// Picks each seat makes this round; 0 means until the packs are empty.
    int picksPerSeat = 0;
    bool commander = false;
};

/** @brief What the pack builder needs from the settings, free of protobuf. */
struct DraftPackPlan
{
    int seats = 2;
    int packCount = 3;
    int packSize = 15;
    int picksPerTurn = 1;
    bool commanderPack = false;
    int commanderPackSize = 5;
    int commanderPicks = 2;
    QStringList setCodes{}; ///< SETS mode: one code per pack, or one for all
};

/**
 * @brief Deals the packs of a draft.
 *
 * Card ids are numbered from 1 in dealing order, so every card of a draft has
 * its own id. Every random choice goes through the given random source.
 */
class DraftPackBuilder
{
public:
    explicit DraftPackBuilder(DraftRandom random) : random(std::move(random))
    {
    }

    /**
     * @brief Deals cube packs: an optional commander round, then the main rounds.
     * @return the rounds, or none with @p error set when the cube is too small.
     */
    QList<DraftRound> buildCube(const DraftCubeList &cube, const DraftPackPlan &plan, QString *error);

    /**
     * @brief Deals set boosters, one set per round.
     * @param sets the cards of each set, keyed by normalised set code
     */
    QList<DraftRound>
    buildSets(const QHash<QString, QList<DraftCardData>> &sets, const DraftPackPlan &plan, QString *error);

    /**
     * @brief Makes one booster of @p size cards from @p cards.
     *
     * A 15-card booster holds 1 rare or mythic (mythic about 1 time in 8 when the
     * set has mythics), 3 uncommons and 11 commons; other sizes scale the same
     * way. Basic lands are left out. A missing rarity is filled from the next one
     * down. Cards do not repeat within a booster unless the set is too small.
     */
    DraftPack makeBooster(const QList<DraftCardData> &cards, int size);

    /** @brief Fisher-Yates shuffle with the builder's random source. */
    template <typename T> void shuffle(QList<T> &list)
    {
        for (int i = static_cast<int>(list.size()) - 1; i > 0; --i) {
            list.swapItemsAt(i, random(0, i));
        }
    }

private:
    DraftRandom random;
    quint32 nextId = 1;

    DraftCard deal(const DraftCardData &data)
    {
        return DraftCard{nextId++, data};
    }
    QList<DraftCardData> takeRandom(QList<DraftCardData> pool, int count);
};

namespace DraftRules
{
/** @brief True for basic lands, which are free to add to a drafted deck and never dealt in boosters. */
bool isBasicLand(const QString &name, const QString &typeLine = QString());
} // namespace DraftRules

#endif
