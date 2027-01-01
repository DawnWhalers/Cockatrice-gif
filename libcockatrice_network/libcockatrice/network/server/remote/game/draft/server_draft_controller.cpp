#include "server_draft_controller.h"

#include "../../server.h"
#include "../../server_database_interface.h"
#include "../../server_response_containers.h"
#include "../../server_room.h"
#include "../server_abstract_participant.h"
#include "../server_game.h"
#include "draft_card_lists.h"
#include "server_draft_card_source.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <algorithm>
#include <libcockatrice/deck_list/deck_list.h>
#include <libcockatrice/deck_list/tree/deck_list_card_node.h>
#include <libcockatrice/deck_list/tree/inner_deck_list_node.h>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>
#include <libcockatrice/rng/rng_abstract.h>

namespace
{
int clampInt(int value, int low, int high)
{
    return std::max(low, std::min(high, value));
}

QString limited(const std::string &text, int maxLength)
{
    return QString::fromStdString(text).left(maxLength);
}
} // namespace

Server_DraftController::Server_DraftController(Server_Game *_game, const ServerInfo_DraftSettings &_settings)
    : QObject(_game), game(_game), settings(_settings), clockTimer(new QTimer(this))
{
    sanitiseSettings(settings);
    clockTimer->setInterval(1000);
    connect(clockTimer, &QTimer::timeout, this, &Server_DraftController::tick);
    if (game->getRoom() && game->getRoom()->getServer()) {
        cardSource = game->getRoom()->getServer()->getDraftCardSource();
    }
}

Server_DraftController::~Server_DraftController() = default;

void Server_DraftController::sanitiseSettings(ServerInfo_DraftSettings &s)
{
    s.set_cube_name(limited(s.cube_name(), 100).toStdString());
    if (s.cube_list().size() > static_cast<size_t>(MaxCubeListBytes)) {
        s.set_cube_list(s.cube_list().substr(0, MaxCubeListBytes));
    }
    const QString cubeCobra = DraftCardLists::cubeCobraIdFromInput(limited(s.cubecobra_id(), 300));
    s.set_cubecobra_id(cubeCobra.toStdString());

    s.set_pack_count(static_cast<unsigned>(clampInt(static_cast<int>(s.pack_count()), 1, MaxPackCount)));
    s.set_pack_size(static_cast<unsigned>(clampInt(static_cast<int>(s.pack_size()), MinPackSize, MaxPackSize)));
    s.set_picks_per_turn(static_cast<unsigned>(
        clampInt(static_cast<int>(s.picks_per_turn()), 1, std::min<int>(MaxPicksPerTurn, s.pack_size()))));
    s.set_commander_pack_size(static_cast<unsigned>(clampInt(static_cast<int>(s.commander_pack_size()), 2, 10)));
    s.set_commander_picks(static_cast<unsigned>(
        clampInt(static_cast<int>(s.commander_picks()), 1, static_cast<int>(s.commander_pack_size()))));
    const int timer = static_cast<int>(s.pick_timer_seconds());
    s.set_pick_timer_seconds(timer <= 0 ? 0u
                                        : static_cast<unsigned>(clampInt(timer, MinTimerSeconds, MaxTimerSeconds)));
    if (s.pick_timer_seconds() == 0) {
        s.set_shrinking_timer(false);
    }
    s.set_deck_minimum(static_cast<unsigned>(clampInt(static_cast<int>(s.deck_minimum()), 0, 100)));

    QStringList codes;
    for (const auto &code : s.set_codes()) {
        const QString normal = DraftCardLists::normaliseSetCode(QString::fromStdString(code));
        if (!normal.isEmpty() && codes.size() < static_cast<int>(s.pack_count())) {
            codes.append(normal);
        }
    }
    s.clear_set_codes();
    if (s.mode() == ServerInfo_DraftSettings::SETS) {
        for (const QString &code : codes) {
            s.add_set_codes(code.toStdString());
        }
        s.clear_cube_list();
        s.clear_cubecobra_id();
        s.set_commander_pack(false);
    } else if (!s.cube_list().empty()) {
        s.clear_cubecobra_id();
    }
}

bool Server_DraftController::isSeated(int playerId) const
{
    return seatPlayerIds.contains(playerId);
}

void Server_DraftController::setClock(std::function<qint64()> newClock)
{
    clock = std::move(newClock);
}

qint64 Server_DraftController::now() const
{
    if (clock) {
        return clock();
    }
    static QElapsedTimer monotonic;
    if (!monotonic.isValid()) {
        monotonic.start();
    }
    return monotonic.elapsed();
}

DraftPackPlan Server_DraftController::packPlan() const
{
    DraftPackPlan plan;
    plan.seats = static_cast<int>(seatPlayerIds.size());
    plan.packCount = static_cast<int>(settings.pack_count());
    plan.packSize = static_cast<int>(settings.pack_size());
    plan.picksPerTurn = static_cast<int>(settings.picks_per_turn());
    plan.commanderPack = settings.commander_pack();
    plan.commanderPackSize = static_cast<int>(settings.commander_pack_size());
    plan.commanderPicks = static_cast<int>(settings.commander_picks());
    for (const auto &code : settings.set_codes()) {
        plan.setCodes.append(QString::fromStdString(code));
    }
    return plan;
}

Response::ResponseCode Server_DraftController::start(const ServerInfo_DraftSettings *newSettings)
{
    QMutexLocker locker(&game->gameMutex);
    if (game->getGameStarted() || status == Event_DraftState::PREPARING || status == Event_DraftState::PICKING ||
        status == Event_DraftState::PAUSED || status == Event_DraftState::FINISHED) {
        return Response::RespContextError;
    }
    if (newSettings != nullptr) {
        settings = *newSettings;
        sanitiseSettings(settings);
    }

    seatPlayerIds.clear();
    seatNames.clear();
    const auto participants = game->getParticipants();
    for (int id : game->getSeatOrder()) {
        auto *participant = participants.value(id, nullptr);
        if (participant != nullptr && !participant->isSpectator()) {
            seatPlayerIds.append(id);
            seatNames.insert(id, QString::fromStdString(participant->getUserInfo()->name()));
        }
    }
    // Players the seat order does not list yet still get a seat.
    for (auto *participant : participants.values()) {
        if (!participant->isSpectator() && !seatPlayerIds.contains(participant->getPlayerId())) {
            seatPlayerIds.append(participant->getPlayerId());
            seatNames.insert(participant->getPlayerId(), QString::fromStdString(participant->getUserInfo()->name()));
        }
    }
    if (seatPlayerIds.isEmpty() || seatPlayerIds.size() > MaxSeats) {
        message = QStringLiteral("A draft needs 1 to %1 players at the table.").arg(MaxSeats);
        broadcast();
        return Response::RespContextError;
    }

    ++attempt;
    message.clear();
    fetchedSets.clear();
    fetchesLeft = 0;
    status = Event_DraftState::PREPARING;
    broadcast();

    const quint64 thisAttempt = attempt;
    if (settings.mode() == ServerInfo_DraftSettings::SETS) {
        if (settings.set_codes_size() == 0) {
            fail(QStringLiteral("Pick at least one set for the packs."));
            return Response::RespOk;
        }
        if (cardSource == nullptr) {
            fail(QStringLiteral("This server cannot look up sets."));
            return Response::RespOk;
        }
        QSet<QString> codes;
        for (const auto &code : settings.set_codes()) {
            codes.insert(QString::fromStdString(code));
        }
        fetchesLeft = static_cast<int>(codes.size());
        QPointer<Server_DraftController> self(this);
        for (const QString &code : codes) {
            cardSource->fetchSet(code, this,
                                 [self, thisAttempt, code](const QList<DraftCardData> &cards, const QString &error) {
                                     if (!self) {
                                         return;
                                     }
                                     QMutexLocker inner(&self->game->gameMutex);
                                     if (self->attempt != thisAttempt || self->status != Event_DraftState::PREPARING) {
                                         return;
                                     }
                                     if (!error.isEmpty()) {
                                         self->fail(error);
                                         return;
                                     }
                                     self->fetchedSets.insert(code, cards);
                                     if (--self->fetchesLeft == 0) {
                                         self->buildSets();
                                     }
                                 });
        }
        return Response::RespOk;
    }

    if (!settings.cube_list().empty()) {
        buildCube(DraftCardLists::parseCubeText(QString::fromStdString(settings.cube_list())));
        return Response::RespOk;
    }
    if (!settings.cubecobra_id().empty()) {
        if (cardSource == nullptr) {
            fail(QStringLiteral("This server cannot reach CubeCobra. Paste the cube list instead."));
            return Response::RespOk;
        }
        QPointer<Server_DraftController> self(this);
        cardSource->fetchCubeCobra(QString::fromStdString(settings.cubecobra_id()), this,
                                   [self, thisAttempt](const DraftCubeList &cube, const QString &error) {
                                       if (!self) {
                                           return;
                                       }
                                       QMutexLocker inner(&self->game->gameMutex);
                                       if (self->attempt != thisAttempt ||
                                           self->status != Event_DraftState::PREPARING) {
                                           return;
                                       }
                                       if (!error.isEmpty()) {
                                           self->fail(error);
                                       } else {
                                           self->buildCube(cube);
                                       }
                                   });
        return Response::RespOk;
    }
    fail(QStringLiteral("Add a cube list or a CubeCobra cube first."));
    return Response::RespOk;
}

void Server_DraftController::fail(const QString &reason)
{
    status = Event_DraftState::NOT_STARTED;
    message = reason;
    seatPlayerIds.clear();
    broadcast();
}

void Server_DraftController::buildCube(const DraftCubeList &cube)
{
    QString error;
    DraftPackBuilder builder([this](int low, int high) { return game->getRng().rand(low, high); });
    const auto rounds = builder.buildCube(cube, packPlan(), &error);
    if (rounds.isEmpty()) {
        fail(error.isEmpty() ? QStringLiteral("The cube has no cards.") : error);
        return;
    }
    beginPicking(rounds);
}

void Server_DraftController::buildSets()
{
    QString error;
    DraftPackBuilder builder([this](int low, int high) { return game->getRng().rand(low, high); });
    const auto rounds = builder.buildSets(fetchedSets, packPlan(), &error);
    fetchedSets.clear();
    if (rounds.isEmpty()) {
        fail(error.isEmpty() ? QStringLiteral("The sets have no cards for boosters.") : error);
        return;
    }
    beginPicking(rounds);
}

void Server_DraftController::beginPicking(const QList<DraftRound> &rounds)
{
    engine = DraftEngine();
    engine.start(seatPlayerIds, rounds);
    status = Event_DraftState::PICKING;
    deadlines.clear();
    pausedLeft.clear();
    game->setMaxPlayersForDraft(static_cast<int>(seatPlayerIds.size()));
    // Seats whose player already left get their picks made for them.
    for (int id : seatPlayerIds) {
        if (!game->getParticipants().contains(id)) {
            engine.setLeft(id, true);
        }
    }
    clockTimer->start();
    afterPicks();
}

Response::ResponseCode Server_DraftController::pick(int playerId, quint32 cardId)
{
    QMutexLocker locker(&game->gameMutex);
    if (status == Event_DraftState::PAUSED) {
        return Response::RespContextError;
    }
    if (status != Event_DraftState::PICKING) {
        return Response::RespContextError;
    }
    switch (engine.pick(playerId, cardId)) {
        case DraftEngine::PickResult::Ok:
            break;
        case DraftEngine::PickResult::NotSeated:
            return Response::RespFunctionNotAllowed;
        case DraftEngine::PickResult::NoPack:
        case DraftEngine::PickResult::Finished:
            return Response::RespContextError;
        case DraftEngine::PickResult::UnknownCard:
            return Response::RespNameNotFound;
    }
    deadlines.remove(playerId);
    afterPicks();
    return Response::RespOk;
}

Response::ResponseCode Server_DraftController::setPaused(bool paused)
{
    QMutexLocker locker(&game->gameMutex);
    if (paused && status == Event_DraftState::PICKING) {
        const qint64 at = now();
        pausedLeft.clear();
        for (auto it = deadlines.constBegin(); it != deadlines.constEnd(); ++it) {
            pausedLeft.insert(it.key(), std::max<qint64>(0, it.value() - at));
        }
        deadlines.clear();
        status = Event_DraftState::PAUSED;
        clockTimer->stop();
        broadcast();
        return Response::RespOk;
    }
    if (!paused && status == Event_DraftState::PAUSED) {
        const qint64 at = now();
        for (auto it = pausedLeft.constBegin(); it != pausedLeft.constEnd(); ++it) {
            deadlines.insert(it.key(), at + it.value());
        }
        pausedLeft.clear();
        status = Event_DraftState::PICKING;
        clockTimer->start();
        afterPicks();
        return Response::RespOk;
    }
    return Response::RespContextError;
}

void Server_DraftController::afterPicks()
{
    pickForAbsentSeats();
    if (engine.isFinished()) {
        if (status != Event_DraftState::FINISHED) {
            recordPickHistory();
        }
        status = Event_DraftState::FINISHED;
        deadlines.clear();
        clockTimer->stop();
    } else {
        refreshClocks();
    }
    broadcast();
}

void Server_DraftController::recordPickHistory()
{
    // Only a cube saved on the server keeps a pick history.
    const int cubeId = static_cast<int>(settings.cube_id());
    if (cubeId == 0 || settings.mode() != ServerInfo_DraftSettings::CUBE || game->getRoom() == nullptr) {
        return;
    }
    Server *server = game->getRoom()->getServer();
    if (server == nullptr) {
        return;
    }
    const QList<DraftEngine::CardPickStat> stats = engine.pickStats();
    // The database belongs to the server's own thread; write there, without waiting.
    QMetaObject::invokeMethod(
        server,
        [server, cubeId, stats]() {
            if (Server_DatabaseInterface *db = server->getDatabaseInterface()) {
                db->recordCubeDraft(cubeId, stats);
            }
        },
        Qt::QueuedConnection);
}

void Server_DraftController::pickForAbsentSeats()
{
    // A seat whose player left never waits: take a random card each time it
    // holds a pack. Each pick moves the draft on, so loop until nothing changes.
    const auto random = [this](int low, int high) { return game->getRng().rand(low, high); };
    bool changed = true;
    int guard = 0;
    while (changed && !engine.isFinished() && guard++ < 10000) {
        changed = false;
        for (const auto &seat : engine.getSeats()) {
            if (seat.left && engine.isPicking(seat.playerId)) {
                if (engine.pickRandom(seat.playerId, random).id != 0) {
                    changed = true;
                }
                break; // seats changed; read them again
            }
        }
    }
}

int Server_DraftController::clockSecondsFor(int playerId) const
{
    int seconds = static_cast<int>(settings.pick_timer_seconds());
    if (seconds > 0 && settings.shrinking_timer()) {
        const int cards = static_cast<int>(engine.packInHand(playerId).size());
        const int full = engine.isCommanderRound() ? static_cast<int>(settings.commander_pack_size())
                                                   : static_cast<int>(settings.pack_size());
        const int floor = std::min(10, seconds);
        const int scaled = (seconds * cards + full - 1) / std::max(1, full);
        seconds = std::max(floor, std::min(seconds, scaled));
    }
    if (!isConnected(playerId)) {
        seconds = seconds > 0 ? std::min(seconds, static_cast<int>(DisconnectedSeconds)) : DisconnectedSeconds;
    }
    return seconds;
}

bool Server_DraftController::isConnected(int playerId) const
{
    auto *participant = game->getParticipants().value(playerId, nullptr);
    return participant != nullptr && participant->getUserInterface() != nullptr;
}

void Server_DraftController::refreshClocks(int /*pickedBy*/)
{
    const qint64 at = now();
    for (const auto &seat : engine.getSeats()) {
        const int id = seat.playerId;
        if (seat.left || !engine.isPicking(id)) {
            deadlines.remove(id);
            continue;
        }
        const int seconds = clockSecondsFor(id);
        if (seconds <= 0) {
            deadlines.remove(id);
            continue;
        }
        const qint64 limit = at + static_cast<qint64>(seconds) * 1000;
        if (!deadlines.contains(id)) {
            deadlines.insert(id, limit);
        } else if (deadlines.value(id) > limit) {
            // A seat that lost its connection gets the shorter clock at once.
            deadlines.insert(id, limit);
        }
    }
}

void Server_DraftController::tick()
{
    QMutexLocker locker(&game->gameMutex);
    if (status != Event_DraftState::PICKING) {
        return;
    }

    bool changed = false;
    // Notice seats that lost or got back their connection.
    QSet<int> nowDisconnected;
    for (int id : seatPlayerIds) {
        if (!isConnected(id)) {
            nowDisconnected.insert(id);
        }
    }
    if (nowDisconnected != disconnected) {
        // A seat that came back keeps its current clock; a seat that dropped
        // gets the short one.
        disconnected = nowDisconnected;
        refreshClocks();
        changed = true;
    }

    const qint64 at = now();
    const auto random = [this](int low, int high) { return game->getRng().rand(low, high); };
    const QList<int> due = [&]() {
        QList<int> ids;
        for (auto it = deadlines.constBegin(); it != deadlines.constEnd(); ++it) {
            if (it.value() <= at) {
                ids.append(it.key());
            }
        }
        std::sort(ids.begin(), ids.end());
        return ids;
    }();
    for (int id : due) {
        deadlines.remove(id);
        // Time ran out: every pick still owed this turn is taken at random.
        const auto *seat = engine.seatOf(id);
        if (seat == nullptr) {
            continue;
        }
        const int owed = std::max(1, engine.picksPerTurn() - seat->turnPicks);
        for (int i = 0; i < owed && engine.isPicking(id); ++i) {
            if (engine.pickRandom(id, random).id == 0) {
                break;
            }
        }
        changed = true;
    }

    if (changed) {
        afterPicks();
    }
}

void Server_DraftController::participantLeft(int playerId)
{
    QMutexLocker locker(&game->gameMutex);
    if (!seatPlayerIds.contains(playerId)) {
        return;
    }
    if (status == Event_DraftState::PICKING || status == Event_DraftState::PAUSED) {
        engine.setLeft(playerId, true);
        deadlines.remove(playerId);
        pausedLeft.remove(playerId);
        if (status == Event_DraftState::PICKING) {
            afterPicks();
        } else {
            broadcast();
        }
    } else if (status == Event_DraftState::PREPARING) {
        // The packs are not made yet: make them without this player.
        seatPlayerIds.removeAll(playerId);
        if (seatPlayerIds.isEmpty()) {
            ++attempt;
            fail(QString());
        }
    }
}

void Server_DraftController::fillCard(ServerInfo_DraftCard *out, const DraftCard &card)
{
    out->set_id(card.id);
    out->set_name(card.data.name.toStdString());
    if (!card.data.setCode.isEmpty()) {
        out->set_set_code(card.data.setCode.toStdString());
    }
    if (!card.data.collectorNumber.isEmpty()) {
        out->set_collector_number(card.data.collectorNumber.toStdString());
    }
    if (!card.data.rarity.isEmpty()) {
        out->set_rarity(card.data.rarity.toStdString());
    }
    if (!card.data.typeLine.isEmpty()) {
        out->set_type_line(card.data.typeLine.toStdString());
    }
    if (!card.data.providerId.isEmpty()) {
        out->set_provider_id(card.data.providerId.toStdString());
    }
    if (card.data.commander) {
        out->set_commander(true);
    }
}

void Server_DraftController::fillSeat(ServerInfo_DraftSeat *out, const DraftEngine::Seat &seat) const
{
    out->set_player_id(seat.playerId);
    out->set_name(seatNames.value(seat.playerId).toStdString());
    out->set_seat(static_cast<unsigned>(seatPlayerIds.indexOf(seat.playerId) + 1));
    out->set_picks_made(static_cast<unsigned>(seat.picksMade));
    out->set_packs_waiting(static_cast<unsigned>(seat.packs.size()));
    if (deadlines.contains(seat.playerId)) {
        const qint64 left = deadlines.value(seat.playerId) - now();
        out->set_seconds_left(static_cast<int>(std::max<qint64>(0, (left + 999) / 1000)));
    } else if (pausedLeft.contains(seat.playerId)) {
        out->set_seconds_left(static_cast<int>((pausedLeft.value(seat.playerId) + 999) / 1000));
    }
    out->set_connected(isConnected(seat.playerId));
    out->set_left(seat.left);
    out->set_random_picks(static_cast<unsigned>(seat.randomPicks));
}

Event_DraftState Server_DraftController::stateFor(const Server_AbstractParticipant *recipient) const
{
    Event_DraftState event;
    event.set_status(status);
    auto *shared = event.mutable_settings();
    shared->CopyFrom(settings);
    shared->clear_cube_list(); // can be large; the host already has it
    if (!message.isEmpty()) {
        event.set_message(message.toStdString());
    }

    const bool running = status == Event_DraftState::PICKING || status == Event_DraftState::PAUSED ||
                         status == Event_DraftState::FINISHED;
    if (!running) {
        for (int id : seatPlayerIds) {
            auto *seat = event.add_seats();
            seat->set_player_id(id);
            seat->set_name(seatNames.value(id).toStdString());
            seat->set_seat(static_cast<unsigned>(seatPlayerIds.indexOf(id) + 1));
            seat->set_connected(isConnected(id));
        }
        return event;
    }

    event.set_round(static_cast<unsigned>(std::min(engine.getRound(), engine.getRoundCount())));
    event.set_round_count(static_cast<unsigned>(engine.getRoundCount()));
    event.set_commander_round(engine.isCommanderRound());
    event.set_pass_left(engine.passesLeft());
    event.set_picks_total(static_cast<unsigned>(engine.totalPicksPerSeat()));
    for (const auto &seat : engine.getSeats()) {
        fillSeat(event.add_seats(), seat);
    }

    if (recipient == nullptr || recipient->isSpectator()) {
        return event;
    }
    const auto *own = engine.seatOf(recipient->getPlayerId());
    if (own == nullptr) {
        return event;
    }
    for (const auto &card : engine.packInHand(own->playerId)) {
        fillCard(event.add_pack(), card);
    }
    if (engine.isPicking(own->playerId)) {
        event.set_turn_pick(static_cast<unsigned>(own->turnPicks + 1));
        event.set_turn_picks(static_cast<unsigned>(engine.picksPerTurn()));
    }
    for (const auto &card : own->pool) {
        fillCard(event.add_pool(), card);
    }
    if (deadlines.contains(own->playerId)) {
        const qint64 left = deadlines.value(own->playerId) - now();
        event.set_seconds_left(static_cast<int>(std::max<qint64>(0, (left + 999) / 1000)));
    } else if (pausedLeft.contains(own->playerId)) {
        event.set_seconds_left(static_cast<int>((pausedLeft.value(own->playerId) + 999) / 1000));
    }
    return event;
}

void Server_DraftController::broadcast()
{
    QMutexLocker locker(&game->gameMutex);
    for (auto *participant : game->getParticipants().values()) {
        GameEventContainer *cont = game->prepareGameEvent(stateFor(participant), -1);
        participant->sendGameEvent(*cont);
        delete cont;
    }
}

void Server_DraftController::enqueueStateFor(Server_AbstractParticipant *participant, ResponseContainer &rc)
{
    QMutexLocker locker(&game->gameMutex);
    rc.enqueuePostResponseItem(ServerMessage::GAME_EVENT_CONTAINER, game->prepareGameEvent(stateFor(participant), -1));
}

Response::ResponseCode Server_DraftController::validateDeck(int playerId, const DeckList *deck, QString *reason) const
{
    QMutexLocker locker(&game->gameMutex);
    if (status != Event_DraftState::FINISHED) {
        if (reason) {
            *reason = QStringLiteral("Decks can be loaded once the draft is over.");
        }
        return Response::RespContextError;
    }
    const auto *seat = engine.seatOf(playerId);
    if (seat == nullptr) {
        if (reason) {
            *reason = QStringLiteral("You did not draft at this table.");
        }
        return Response::RespContextError;
    }

    QHash<QString, int> drafted;
    for (const auto &card : seat->pool) {
        ++drafted[card.data.name];
    }
    QHash<QString, int> used;
    int mainCount = 0;
    for (const auto *node : deck->getCardNodes({DECK_ZONE_MAIN, DECK_ZONE_SIDE})) {
        const QString name = node->getName();
        const bool basic = DraftRules::isBasicLand(name);
        if (!basic) {
            used[name] += node->getNumber();
        }
    }
    QHash<QString, int> inMain;
    for (const auto *node : deck->getCardNodes({DECK_ZONE_MAIN})) {
        mainCount += node->getNumber();
        if (!DraftRules::isBasicLand(node->getName())) {
            inMain[node->getName()] += node->getNumber();
        }
    }
    if (settings.singleton()) {
        for (auto it = inMain.constBegin(); it != inMain.constEnd(); ++it) {
            if (it.value() > 1) {
                if (reason) {
                    *reason =
                        QStringLiteral("This draft is singleton: %1 is in the deck more than once.").arg(it.key());
                }
                return Response::RespContextError;
            }
        }
    }
    for (auto it = used.constBegin(); it != used.constEnd(); ++it) {
        if (it.value() > drafted.value(it.key())) {
            if (reason) {
                *reason = drafted.contains(it.key())
                              ? QStringLiteral("You drafted %1 copies of %2, and the deck has %3.")
                                    .arg(drafted.value(it.key()))
                                    .arg(it.key())
                                    .arg(it.value())
                              : QStringLiteral("%1 is not in your draft pool.").arg(it.key());
            }
            return Response::RespContextError;
        }
    }
    if (mainCount < static_cast<int>(settings.deck_minimum())) {
        if (reason) {
            *reason = QStringLiteral("The deck has %1 cards; this draft needs at least %2.")
                          .arg(mainCount)
                          .arg(settings.deck_minimum());
        }
        return Response::RespContextError;
    }
    return Response::RespOk;
}
