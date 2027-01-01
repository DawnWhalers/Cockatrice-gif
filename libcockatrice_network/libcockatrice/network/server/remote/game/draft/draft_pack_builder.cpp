#include "draft_pack_builder.h"

#include <QSet>

namespace DraftRules
{
bool isBasicLand(const QString &name, const QString &typeLine)
{
    if (typeLine.contains(QStringLiteral("Basic"), Qt::CaseInsensitive) &&
        typeLine.contains(QStringLiteral("Land"), Qt::CaseInsensitive)) {
        return true;
    }
    static const QSet<QString> basics = {
        "plains",           "island",           "swamp",           "mountain",           "forest",         "wastes",
        "snow-covered plains", "snow-covered island", "snow-covered swamp", "snow-covered mountain",
        "snow-covered forest", "snow-covered wastes"};
    return basics.contains(name.trimmed().toLower());
}
} // namespace DraftRules

QList<DraftCardData> DraftPackBuilder::takeRandom(QList<DraftCardData> pool, int count)
{
    QList<DraftCardData> taken;
    if (pool.isEmpty()) {
        return taken;
    }
    QList<DraftCardData> remaining = pool;
    while (taken.size() < count) {
        if (remaining.isEmpty()) {
            remaining = pool; // a set too small for the booster repeats cards
        }
        const int index = random(0, static_cast<int>(remaining.size()) - 1);
        taken.append(remaining.takeAt(index));
    }
    return taken;
}

DraftPack DraftPackBuilder::makeBooster(const QList<DraftCardData> &cards, int size)
{
    QList<DraftCardData> commons, uncommons, rares, mythics;
    for (const auto &card : cards) {
        if (DraftRules::isBasicLand(card.name, card.typeLine)) {
            continue;
        }
        const QString rarity = card.rarity.toLower();
        if (rarity == "mythic") {
            mythics.append(card);
        } else if (rarity == "rare" || rarity == "special") {
            rares.append(card);
        } else if (rarity == "uncommon") {
            uncommons.append(card);
        } else if (rarity != "bonus") {
            commons.append(card);
        }
    }

    int rareSlots = size >= 8 ? qMax(1, (size + 7) / 15) : 0;
    int uncommonSlots = size >= 8 ? (size * 3 + 7) / 15 : 0;
    if (size >= 8 && uncommonSlots < 1) {
        uncommonSlots = 1;
    }
    int commonSlots = size - rareSlots - uncommonSlots;

    QList<DraftCardData> picked;
    for (int slot = 0; slot < rareSlots; ++slot) {
        const bool mythic = !mythics.isEmpty() && (rares.isEmpty() || random(0, 7) == 0);
        if (mythic) {
            picked.append(takeRandom(mythics, 1));
        } else if (!rares.isEmpty()) {
            picked.append(takeRandom(rares, 1));
        } else {
            ++uncommonSlots; // no rares in this set
        }
    }
    if (uncommons.isEmpty()) {
        commonSlots += uncommonSlots;
        uncommonSlots = 0;
    }
    picked.append(takeRandom(uncommons, uncommonSlots));
    QList<DraftCardData> commonPool = commons.isEmpty() ? uncommons : commons;
    if (commonPool.isEmpty()) {
        commonPool = rares + mythics;
    }
    picked.append(takeRandom(commonPool, commonSlots));

    // Rarest first, as a booster is usually laid out.
    DraftPack pack;
    for (const auto &card : picked) {
        pack.append(deal(card));
    }
    return pack;
}

QList<DraftRound> DraftPackBuilder::buildCube(const DraftCubeList &cube, const DraftPackPlan &plan, QString *error)
{
    QList<DraftRound> rounds;
    if (plan.seats < 1 || plan.packCount < 1 || plan.packSize < 1) {
        if (error) {
            *error = QStringLiteral("The draft needs at least one seat, one pack and one card per pack.");
        }
        return rounds;
    }

    QList<DraftCardData> main = cube.main;
    QList<DraftCardData> commanders = cube.commanders;
    if (plan.commanderPack) {
        const int needed = plan.seats * plan.commanderPackSize;
        if (commanders.size() < needed) {
            if (error) {
                *error = QStringLiteral("The cube has %1 commanders, and %2 seats with commander packs of %3 need %4.")
                             .arg(commanders.size())
                             .arg(plan.seats)
                             .arg(plan.commanderPackSize)
                             .arg(needed);
            }
            return rounds;
        }
    } else {
        main.append(commanders); // commanders are ordinary cards without a commander round
    }

    const int needed = plan.seats * plan.packCount * plan.packSize;
    if (main.size() < needed) {
        if (error) {
            *error = QStringLiteral("The cube has %1 cards, and %2 seats with %3 packs of %4 need %5.")
                         .arg(main.size())
                         .arg(plan.seats)
                         .arg(plan.packCount)
                         .arg(plan.packSize)
                         .arg(needed);
        }
        return rounds;
    }

    if (plan.commanderPack) {
        shuffle(commanders);
        DraftRound round;
        round.commander = true;
        round.picksPerTurn = 1;
        round.picksPerSeat = qBound(1, plan.commanderPicks, plan.commanderPackSize);
        for (int seat = 0; seat < plan.seats; ++seat) {
            DraftPack pack;
            for (int i = 0; i < plan.commanderPackSize; ++i) {
                DraftCardData data = commanders.takeFirst();
                data.commander = true;
                pack.append(deal(data));
            }
            round.packs.append(pack);
        }
        rounds.append(round);
    }

    shuffle(main);
    for (int r = 0; r < plan.packCount; ++r) {
        DraftRound round;
        round.picksPerTurn = qMax(1, plan.picksPerTurn);
        for (int seat = 0; seat < plan.seats; ++seat) {
            DraftPack pack;
            for (int i = 0; i < plan.packSize; ++i) {
                pack.append(deal(main.takeFirst()));
            }
            round.packs.append(pack);
        }
        rounds.append(round);
    }
    return rounds;
}

QList<DraftRound> DraftPackBuilder::buildSets(const QHash<QString, QList<DraftCardData>> &sets,
                                               const DraftPackPlan &plan,
                                               QString *error)
{
    QList<DraftRound> rounds;
    if (plan.seats < 1 || plan.packCount < 1 || plan.packSize < 1 || plan.setCodes.isEmpty()) {
        if (error) {
            *error = QStringLiteral("Choose a set for the packs.");
        }
        return rounds;
    }
    for (int r = 0; r < plan.packCount; ++r) {
        const QString code = plan.setCodes.value(r, plan.setCodes.last());
        const auto cards = sets.value(code);
        if (cards.isEmpty()) {
            if (error) {
                *error = QStringLiteral("No booster cards were found for the set %1.").arg(code.toUpper());
            }
            return {};
        }
        DraftRound round;
        round.picksPerTurn = qMax(1, plan.picksPerTurn);
        for (int seat = 0; seat < plan.seats; ++seat) {
            round.packs.append(makeBooster(cards, plan.packSize));
        }
        rounds.append(round);
    }
    return rounds;
}
