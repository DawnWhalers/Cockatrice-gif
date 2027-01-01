#ifndef SERVER_DRAFT_CONTROLLER_H
#define SERVER_DRAFT_CONTROLLER_H

#include "draft_engine.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <functional>
#include <libcockatrice/protocol/pb/event_draft_state.pb.h>
#include <libcockatrice/protocol/pb/response.pb.h>
#include <libcockatrice/protocol/pb/serverinfo_draft.pb.h>

class DeckList;
class QTimer;
class ResponseContainer;
class Server_AbstractParticipant;
class Server_DraftCardSource;
class Server_Game;

/**
 * @brief Runs the draft of one table: settings, fetching cards, clocks and events.
 *
 * It belongs to its Server_Game and lives on the game's thread. Every entry
 * point takes the game's mutex, which is recursive, so it can be called both
 * from game commands (which already hold it) and from timers and fetches.
 *
 * The draft happens before the game starts. Once it is finished, each player
 * builds a deck from their pool, loads it and readies up as usual; the draft's
 * deck check makes sure the deck only uses drafted cards and basic lands.
 */
class Server_DraftController : public QObject
{
    Q_OBJECT
public:
    /// Hard limits the server holds every table to, whatever a client sends.
    static constexpr int MaxSeats = 8;
    static constexpr int MaxPackCount = 5;
    static constexpr int MinPackSize = 5;
    static constexpr int MaxPackSize = 20;
    static constexpr int MaxPicksPerTurn = 3;
    static constexpr int MinTimerSeconds = 10;
    static constexpr int MaxTimerSeconds = 600;
    static constexpr int DisconnectedSeconds = 15;
    static constexpr int MaxCubeListBytes = 256 * 1024;

    Server_DraftController(Server_Game *game, const ServerInfo_DraftSettings &settings);
    ~Server_DraftController() override;

    /** @brief Clamps every number to the server's limits and drops what the mode does not use. */
    static void sanitiseSettings(ServerInfo_DraftSettings &settings);

    const ServerInfo_DraftSettings &getSettings() const
    {
        return settings;
    }
    Event_DraftState::Status getStatus() const
    {
        return status;
    }
    /** @brief True until the draft is over: the game itself may not start before. */
    bool blocksGameStart() const
    {
        return status != Event_DraftState::FINISHED;
    }
    /** @brief Whether @p playerId holds a seat in this draft. */
    bool isSeated(int playerId) const;
    const DraftEngine &getEngine() const
    {
        return engine;
    }

    /**
     * @brief The host starts the draft, with new settings or the table's own.
     *
     * Seats every player now at the table in seat order. Fetching a CubeCobra
     * cube or set lists happens in the background; the answer to the command
     * only says whether the draft could begin.
     */
    Response::ResponseCode start(const ServerInfo_DraftSettings *newSettings);

    Response::ResponseCode pick(int playerId, quint32 cardId);
    Response::ResponseCode setPaused(bool paused);

    /** @brief Queues the draft state for a player who joined or came back. */
    void enqueueStateFor(Server_AbstractParticipant *participant, ResponseContainer &rc);

    /** @brief A player left the table for good: the server picks for them from now on. */
    void participantLeft(int playerId);

    /**
     * @brief Checks a deck against the player's pool.
     * @return RespOk, or RespContextError with @p reason when it uses other cards.
     */
    Response::ResponseCode validateDeck(int playerId, const DeckList *deck, QString *reason) const;

    /** @brief Replaces the clock, for tests. Milliseconds, only ever increasing. */
    void setClock(std::function<qint64()> clock);
    /** @brief Where CubeCobra and set lists come from; the server's own one by default. */
    void setCardSource(Server_DraftCardSource *source)
    {
        cardSource = source;
    }

public slots:
    /** @brief Runs out the clocks that have passed. Called each second while picking. */
    void tick();

private:
    Server_Game *game;
    ServerInfo_DraftSettings settings;
    Event_DraftState::Status status = Event_DraftState::NOT_STARTED;
    DraftEngine engine;
    QString message;
    QList<int> seatPlayerIds;
    QHash<int, QString> seatNames;
    QHash<int, qint64> deadlines;  ///< per seat, when its clock runs out
    QHash<int, qint64> pausedLeft; ///< per seat, time left when the host paused
    QSet<int> disconnected;        ///< seats seen without a connection at the last tick
    QHash<QString, QList<DraftCardData>> fetchedSets;
    int fetchesLeft = 0;
    quint64 attempt = 0; ///< increases with every start, so late answers to an old start are dropped
    QTimer *clockTimer;
    std::function<qint64()> clock;
    Server_DraftCardSource *cardSource = nullptr;

    qint64 now() const;
    DraftPackPlan packPlan() const;
    void fail(const QString &reason);
    void buildCube(const DraftCubeList &cube);
    void buildSets();
    void beginPicking(const QList<DraftRound> &rounds);
    void afterPicks();
    /** @brief Adds the finished draft to its saved cube's pick history. */
    void recordPickHistory();
    void refreshClocks(int pickedBy = -1);
    int clockSecondsFor(int playerId) const;
    bool isConnected(int playerId) const;
    void pickForAbsentSeats();
    void broadcast();
    Event_DraftState stateFor(const Server_AbstractParticipant *recipient) const;
    void fillSeat(ServerInfo_DraftSeat *out, const DraftEngine::Seat &seat) const;
    static void fillCard(ServerInfo_DraftCard *out, const DraftCard &card);
};

#endif
