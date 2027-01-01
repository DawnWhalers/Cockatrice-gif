#ifndef DRAFT_ENGINE_H
#define DRAFT_ENGINE_H

#include "draft_pack_builder.h"

#include <QList>
#include <QMap>

/**
 * @brief The rules of passing and picking, with no clocks and no network.
 *
 * Seats are kept in passing order. Each round every seat opens a pack; a seat
 * takes picksPerTurn cards from the pack in hand, then passes the rest to the
 * next seat (left in rounds 1, 3, ..., right in rounds 2, 4, ...). A seat can
 * hold several packs when its neighbour is quicker; it always picks from the
 * oldest. The round ends when every pack is empty, or when every seat has made
 * the round's picksPerSeat picks (the commander round). Then the next round is
 * opened, until the last round ends and the draft is finished.
 */
class DraftEngine
{
public:
    enum class PickResult
    {
        Ok,
        NotSeated,   ///< no seat for that player
        NoPack,      ///< the seat holds no pack right now
        UnknownCard, ///< the card is not in the pack in hand
        Finished,    ///< the draft is over
    };

    /** @brief One card taken from a pack, in the order the picks were made. */
    struct PickRecord
    {
        DraftCardData card;
        int round = 1;
        /// Where in its pack the card went, from 1 (the first pick of a fresh pack).
        int pickNumber = 1;
        bool random = false;
        bool commanderRound = false;
    };

    /** @brief How one card of a cube fared over one or more drafts, summed by card name. */
    struct CardPickStat
    {
        QString name{};
        int dealt = 0;       ///< copies opened in a pack
        int picked = 0;      ///< copies a player chose
        int pickSum = 0;     ///< sum of the pick numbers of those choices
        int firstPicks = 0;  ///< copies a player chose as the first pick of a pack
        int randomPicks = 0; ///< copies taken at random, when a clock ran out or a seat had left

        bool operator==(const CardPickStat &other) const = default;
    };

    struct Seat
    {
        int playerId = -1;
        QList<DraftPack> packs; ///< packs waiting, the one in hand first
        QList<DraftCard> pool;
        int picksMade = 0;
        int turnPicks = 0;  ///< picks made from the pack in hand
        int roundPicks = 0; ///< picks made this round
        int randomPicks = 0;
        bool left = false;
    };

    DraftEngine() = default;

    /** @brief Seats the players in passing order and opens the first round. */
    void start(const QList<int> &playerIdsInSeatOrder, const QList<DraftRound> &rounds);

    bool isStarted() const
    {
        return started;
    }
    bool isFinished() const
    {
        return started && roundIndex >= rounds.size();
    }
    /** @brief Round number from 1; past the last round once finished. */
    int getRound() const
    {
        return roundIndex + 1;
    }
    int getRoundCount() const
    {
        return static_cast<int>(rounds.size());
    }
    bool isCommanderRound() const
    {
        return !isFinished() && started && rounds.at(roundIndex).commander;
    }
    /** @brief Direction of the current round: left on odd rounds. */
    bool passesLeft() const
    {
        return roundIndex % 2 == 0;
    }
    int picksPerTurn() const
    {
        return isFinished() || !started ? 0 : rounds.at(roundIndex).picksPerTurn;
    }
    /** @brief Picks a seat makes over the whole draft. */
    int totalPicksPerSeat() const
    {
        return totalPicks;
    }

    const QList<Seat> &getSeats() const
    {
        return seats;
    }
    const Seat *seatOf(int playerId) const;

    /** @brief The pack the player picks from now, empty when none. */
    DraftPack packInHand(int playerId) const;

    /** @brief Whether the seat holds a pack it must pick from. */
    bool isPicking(int playerId) const;

    /** @brief Takes @p cardId from the player's pack in hand and passes the pack when the turn is done. */
    PickResult pick(int playerId, quint32 cardId, bool random = false);

    /**
     * @brief Takes a random card from the player's pack in hand.
     * @return the card taken, or an id of 0 when the seat had no pack
     */
    DraftCard pickRandom(int playerId, const DraftRandom &randomSource);

    /** @brief Every pick so far, oldest first. */
    const QList<PickRecord> &getPickLog() const
    {
        return pickLog;
    }

    /**
     * @brief The draft so far summed by card name, for the cube's pick history.
     *
     * Cards dealt and never taken (the rest of a commander pack, say) count as
     * dealt only.
     */
    QList<CardPickStat> pickStats() const;

    /** @brief Marks a seat as left; the controller then picks at random for it. */
    void setLeft(int playerId, bool left);

    /**
     * @brief A change counter, increased by every pick and pass.
     *
     * The controller uses it to know when a seat got a new pack in hand.
     */
    quint64 getVersion() const
    {
        return version;
    }

private:
    QList<Seat> seats;
    QList<DraftRound> rounds;
    QList<int> roundPackSizes;
    QList<PickRecord> pickLog;
    int roundIndex = 0;
    int totalPicks = 0;
    bool started = false;
    quint64 version = 0;

    Seat *mutableSeatOf(int playerId);
    int seatIndexOf(int playerId) const;
    void openRound();
    void passFrom(int seatIndex);
    bool roundOver() const;
    void advanceIfRoundOver();
};

#endif
