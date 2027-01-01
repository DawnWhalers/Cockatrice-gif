#include "draft_engine.h"

#include <algorithm>

void DraftEngine::start(const QList<int> &playerIdsInSeatOrder, const QList<DraftRound> &_rounds)
{
    seats.clear();
    for (int playerId : playerIdsInSeatOrder) {
        Seat seat;
        seat.playerId = playerId;
        seats.append(seat);
    }
    rounds = _rounds;
    roundIndex = 0;
    totalPicks = 0;
    pickLog.clear();
    roundPackSizes.clear();
    for (const auto &round : rounds) {
        int largest = 0;
        for (const auto &pack : round.packs) {
            largest = std::max(largest, static_cast<int>(pack.size()));
        }
        roundPackSizes.append(largest);
    }
    for (const auto &round : rounds) {
        if (round.picksPerSeat > 0) {
            totalPicks += round.picksPerSeat;
        } else if (!round.packs.isEmpty()) {
            totalPicks += static_cast<int>(round.packs.first().size());
        }
    }
    started = true;
    ++version;
    openRound();
    advanceIfRoundOver();
}

int DraftEngine::seatIndexOf(int playerId) const
{
    for (int i = 0; i < seats.size(); ++i) {
        if (seats.at(i).playerId == playerId) {
            return i;
        }
    }
    return -1;
}

const DraftEngine::Seat *DraftEngine::seatOf(int playerId) const
{
    const int index = seatIndexOf(playerId);
    return index < 0 ? nullptr : &seats.at(index);
}

DraftEngine::Seat *DraftEngine::mutableSeatOf(int playerId)
{
    const int index = seatIndexOf(playerId);
    return index < 0 ? nullptr : &seats[index];
}

void DraftEngine::openRound()
{
    if (roundIndex >= rounds.size()) {
        return;
    }
    const auto &round = rounds.at(roundIndex);
    for (int i = 0; i < seats.size(); ++i) {
        auto &seat = seats[i];
        seat.packs.clear();
        seat.turnPicks = 0;
        seat.roundPicks = 0;
        if (i < round.packs.size() && !round.packs.at(i).isEmpty()) {
            seat.packs.append(round.packs.at(i));
        }
    }
}

bool DraftEngine::roundOver() const
{
    if (roundIndex >= rounds.size()) {
        return true;
    }
    const int limit = rounds.at(roundIndex).picksPerSeat;
    bool anyPack = false;
    bool allAtLimit = limit > 0;
    for (const auto &seat : seats) {
        if (!seat.packs.isEmpty()) {
            anyPack = true;
        }
        if (limit > 0 && seat.roundPicks < limit) {
            allAtLimit = false;
        }
    }
    return !anyPack || allAtLimit;
}

void DraftEngine::advanceIfRoundOver()
{
    while (roundIndex < rounds.size() && roundOver()) {
        ++roundIndex;
        ++version;
        openRound();
    }
}

bool DraftEngine::isPicking(int playerId) const
{
    const Seat *seat = seatOf(playerId);
    return seat != nullptr && !seat->packs.isEmpty() && !isFinished();
}

DraftPack DraftEngine::packInHand(int playerId) const
{
    if (!isPicking(playerId)) {
        return {};
    }
    return seatOf(playerId)->packs.first();
}

void DraftEngine::passFrom(int seatIndex)
{
    auto &seat = seats[seatIndex];
    DraftPack pack = seat.packs.takeFirst();
    seat.turnPicks = 0;
    if (pack.isEmpty() || seats.isEmpty()) {
        return;
    }
    const int count = static_cast<int>(seats.size());
    const int limit = rounds.at(roundIndex).picksPerSeat;
    // Skip seats that already have all their picks for this round; a pack that
    // comes back to where it started with nobody left to pick is discarded.
    int target = seatIndex;
    for (int step = 0; step < count; ++step) {
        target = passesLeft() ? (target + 1) % count : (target - 1 + count) % count;
        if (limit <= 0 || seats.at(target).roundPicks < limit) {
            seats[target].packs.append(pack);
            return;
        }
    }
}

DraftEngine::PickResult DraftEngine::pick(int playerId, quint32 cardId, bool random)
{
    if (isFinished()) {
        return PickResult::Finished;
    }
    const int index = seatIndexOf(playerId);
    if (index < 0) {
        return PickResult::NotSeated;
    }
    auto &seat = seats[index];
    if (seat.packs.isEmpty()) {
        return PickResult::NoPack;
    }
    auto &pack = seat.packs.first();
    int cardIndex = -1;
    for (int i = 0; i < pack.size(); ++i) {
        if (pack.at(i).id == cardId) {
            cardIndex = i;
            break;
        }
    }
    if (cardIndex < 0) {
        return PickResult::UnknownCard;
    }

    PickRecord record;
    record.card = pack.at(cardIndex).data;
    record.round = roundIndex + 1;
    record.pickNumber = std::max(1, roundPackSizes.value(roundIndex) - static_cast<int>(pack.size()) + 1);
    record.random = random;
    record.commanderRound = rounds.at(roundIndex).commander;
    pickLog.append(record);

    seat.pool.append(pack.takeAt(cardIndex));
    ++seat.picksMade;
    ++seat.turnPicks;
    ++seat.roundPicks;
    if (random) {
        ++seat.randomPicks;
    }
    ++version;

    const auto &round = rounds.at(roundIndex);
    const bool turnDone = seat.turnPicks >= round.picksPerTurn || pack.isEmpty() ||
                          (round.picksPerSeat > 0 && seat.roundPicks >= round.picksPerSeat);
    if (turnDone) {
        passFrom(index);
        // A seat at its round limit passes on anything still waiting for it.
        if (round.picksPerSeat > 0 && seats.at(index).roundPicks >= round.picksPerSeat) {
            while (!seats.at(index).packs.isEmpty()) {
                passFrom(index);
            }
        }
    }
    advanceIfRoundOver();
    return PickResult::Ok;
}

DraftCard DraftEngine::pickRandom(int playerId, const DraftRandom &randomSource)
{
    const DraftPack pack = packInHand(playerId);
    if (pack.isEmpty()) {
        return {};
    }
    const DraftCard card = pack.at(randomSource(0, static_cast<int>(pack.size()) - 1));
    pick(playerId, card.id, true);
    return card;
}

void DraftEngine::setLeft(int playerId, bool left)
{
    if (auto *seat = mutableSeatOf(playerId)) {
        seat->left = left;
        ++version;
    }
}

QList<DraftEngine::CardPickStat> DraftEngine::pickStats() const
{
    QList<CardPickStat> stats;
    QMap<QString, int> indexByName;
    const auto statFor = [&](const QString &name) -> CardPickStat & {
        const QString key = name.toLower();
        auto it = indexByName.constFind(key);
        if (it == indexByName.cend()) {
            CardPickStat stat;
            stat.name = name;
            stats.append(stat);
            it = indexByName.insert(key, static_cast<int>(stats.size()) - 1);
        }
        return stats[it.value()];
    };
    for (const auto &round : rounds) {
        for (const auto &pack : round.packs) {
            for (const auto &card : pack) {
                ++statFor(card.data.name).dealt;
            }
        }
    }
    for (const auto &record : pickLog) {
        CardPickStat &stat = statFor(record.card.name);
        if (record.random) {
            ++stat.randomPicks;
            continue;
        }
        ++stat.picked;
        stat.pickSum += record.pickNumber;
        if (record.pickNumber == 1) {
            ++stat.firstPicks;
        }
    }
    return stats;
}
