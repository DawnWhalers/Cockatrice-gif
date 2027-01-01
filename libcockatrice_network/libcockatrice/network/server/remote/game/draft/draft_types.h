#ifndef DRAFT_TYPES_H
#define DRAFT_TYPES_H

#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

/**
 * @brief One card as a cube list or a set list describes it, before it is dealt.
 */
struct DraftCardData
{
    QString name{};
    QString setCode{};
    QString collectorNumber{};
    QString rarity{}; ///< common, uncommon, rare, mythic; empty when unknown
    QString typeLine{};
    QString providerId{}; ///< Scryfall id of the printing, when known
    bool commander = false;

    bool operator==(const DraftCardData &other) const = default;
};

/** @brief A dealt card: the data plus an id unique within one draft. */
struct DraftCard
{
    quint32 id = 0;
    DraftCardData data;
};

using DraftPack = QList<DraftCard>;

/** @brief Returns a random integer in [min, max], both ends included. */
using DraftRandom = std::function<int(int min, int max)>;

/** @brief A card list read from a cube: main cards and the commander section. */
struct DraftCubeList
{
    QList<DraftCardData> main;
    QList<DraftCardData> commanders;
    QStringList errors; ///< lines that could not be read, as "line N: text"
    QString name{};     ///< the cube's own name, when its source has one (CubeCobra)
};

#endif
