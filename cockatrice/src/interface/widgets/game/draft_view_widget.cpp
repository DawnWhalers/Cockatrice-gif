#include "draft_view_widget.h"

#include "../cards/card_info_picture_widget.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMap>
#include <QMouseEvent>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>
#include <functional>
#include <libcockatrice/card/database/card_database_manager.h>
#include <libcockatrice/card/database/card_database_querier.h>
#include <libcockatrice/deck_list/tree/inner_deck_list_node.h>
#include <libcockatrice/game/abstract_game.h>
#include <libcockatrice/game/game_event_handler.h>
#include <libcockatrice/game/game_state.h>
#include <libcockatrice/game/player/player_manager.h>
#include <libcockatrice/protocol/pb/command_draft.pb.h>

namespace
{
constexpr int PackColumns = 5;
constexpr int PackCardScale = 70;

CardRef refOf(const ServerInfo_DraftCard &card)
{
    return {QString::fromStdString(card.name()), QString::fromStdString(card.provider_id())};
}

/// A card of the pack: the picture, or the name when the card database lacks it.
class DraftPackCard : public QWidget
{
public:
    DraftPackCard(const ServerInfo_DraftCard &card, QWidget *parent) : QWidget(parent), cardId(card.id())
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(4, 4, 4, 4);
        const CardRef ref = refOf(card);
        ExactCard exact = CardDatabaseManager::query()->getCard(ref);
        if (!exact) {
            exact = CardDatabaseManager::query()->guessCard({ref.name});
        }
        if (exact) {
            picture = new CardInfoPictureWidget(this, true);
            picture->setScaleFactor(PackCardScale);
            picture->setCard(exact);
            picture->setAttribute(Qt::WA_TransparentForMouseEvents, false);
            layout->addWidget(picture);
        } else {
            auto *name = new QLabel(ref.name, this);
            name->setWordWrap(true);
            name->setAlignment(Qt::AlignCenter);
            name->setMinimumSize(CardInfoPictureWidget::sizeForScaleFactor(PackCardScale));
            name->setFrameShape(QFrame::Box);
            layout->addWidget(name);
        }
        setSelected(false);
    }

    quint32 cardId;
    CardInfoPictureWidget *picture = nullptr;
    std::function<void()> onSelect;
    std::function<void()> onPick;

    void setSelected(bool selected)
    {
        setAutoFillBackground(selected);
        QPalette p = palette();
        p.setColor(QPalette::Window, selected ? palette().color(QPalette::Highlight) : Qt::transparent);
        setPalette(p);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && onSelect) {
            onSelect();
        }
        QWidget::mousePressEvent(event);
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && onPick) {
            onPick();
        }
        QWidget::mouseDoubleClickEvent(event);
    }
};
} // namespace

DraftViewWidget::DraftViewWidget(AbstractGame *_game, QWidget *parent) : QWidget(parent), game(_game)
{
    setObjectName("draftView");

    titleLabel = new QLabel;
    QFont titleFont = titleLabel->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.3);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    roundLabel = new QLabel;
    clockLabel = new QLabel;
    QFont clockFont = clockLabel->font();
    clockFont.setBold(true);
    clockLabel->setFont(clockFont);
    messageLabel = new QLabel;
    messageLabel->setWordWrap(true);
    messageLabel->setVisible(false);
    progressBar = new QProgressBar;
    progressBar->setTextVisible(true);

    startButton = new QPushButton(tr("Start the draft"));
    connect(startButton, &QPushButton::clicked, this, &DraftViewWidget::actStartDraft);
    pauseButton = new QPushButton(tr("Pause"));
    connect(pauseButton, &QPushButton::clicked, this, &DraftViewWidget::actPause);
    pickButton = new QPushButton(tr("Pick"));
    pickButton->setDefault(true);
    connect(pickButton, &QPushButton::clicked, this, &DraftViewWidget::actPick);
    editorButton = new QPushButton(tr("Build a deck from my pool"));
    connect(editorButton, &QPushButton::clicked, this, [this]() { emit openDeckEditor(poolAsDeck()); });
    loadDeckButton = new QPushButton(tr("Load my deck"));
    connect(loadDeckButton, &QPushButton::clicked, this, &DraftViewWidget::showDeckLoading);

    auto *header = new QHBoxLayout;
    auto *headerText = new QVBoxLayout;
    headerText->addWidget(titleLabel);
    headerText->addWidget(roundLabel);
    header->addLayout(headerText, 1);
    header->addWidget(clockLabel);
    header->addWidget(startButton);
    header->addWidget(pauseButton);

    packWidget = new QWidget;
    packLayout = new QGridLayout(packWidget);
    packLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    packScroll = new QScrollArea;
    packScroll->setWidgetResizable(true);
    packScroll->setWidget(packWidget);
    packEmptyLabel = new QLabel;
    packEmptyLabel->setAlignment(Qt::AlignCenter);
    packEmptyLabel->setWordWrap(true);

    auto *packButtons = new QHBoxLayout;
    packButtons->addStretch();
    packButtons->addWidget(editorButton);
    packButtons->addWidget(loadDeckButton);
    packButtons->addWidget(pickButton);

    auto *packArea = new QWidget;
    auto *packAreaLayout = new QVBoxLayout(packArea);
    packAreaLayout->setContentsMargins(0, 0, 0, 0);
    packAreaLayout->addWidget(packEmptyLabel);
    packAreaLayout->addWidget(packScroll, 1);
    packAreaLayout->addLayout(packButtons);

    seatList = new QListWidget;
    seatList->setSelectionMode(QAbstractItemView::NoSelection);
    seatList->setFocusPolicy(Qt::NoFocus);
    poolLabel = new QLabel;
    poolList = new QListWidget;
    poolList->setMouseTracking(true);
    connect(poolList, &QListWidget::itemEntered, this, [this](QListWidgetItem *item) {
        emit cardHovered({item->data(Qt::UserRole).toString(), item->data(Qt::UserRole + 1).toString()});
    });

    auto *side = new QWidget;
    auto *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->addWidget(new QLabel(tr("Table")));
    sideLayout->addWidget(seatList, 1);
    sideLayout->addWidget(poolLabel);
    sideLayout->addWidget(poolList, 2);

    auto *splitter = new QSplitter;
    splitter->addWidget(packArea);
    splitter->addWidget(side);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(header);
    layout->addWidget(progressBar);
    layout->addWidget(messageLabel);
    layout->addWidget(splitter, 1);

    clockTimer = new QTimer(this);
    clockTimer->setInterval(250);
    connect(clockTimer, &QTimer::timeout, this, &DraftViewWidget::tickClock);

    setState(Event_DraftState());
    stateReceived = false;
}

bool DraftViewWidget::isHost() const
{
    return game->getGameState()->getHostId() == game->getPlayerManager()->getLocalPlayerId();
}

bool DraftViewWidget::isSpectating() const
{
    return game->getPlayerManager()->getSpectators().contains(game->getPlayerManager()->getLocalPlayerId());
}

void DraftViewWidget::setState(const Event_DraftState &newState)
{
    const bool packChanged = !stateReceived || newState.pack_size() != state.pack_size() ||
                             (newState.pack_size() > 0 && newState.pack(0).id() != state.pack(0).id()) ||
                             newState.status() != state.status();
    const bool poolChanged = newState.pool_size() != state.pool_size();
    state = newState;
    stateReceived = true;
    sinceState.restart();

    titleLabel->setText(statusText());
    if (!state.message().empty()) {
        messageLabel->setText(QString::fromStdString(state.message()));
        messageLabel->setVisible(true);
    } else {
        messageLabel->setVisible(false);
    }
    if (state.random_picks_size() > 0) {
        QStringList names;
        for (const auto &card : state.random_picks()) {
            names.append(QString::fromStdString(card.name()));
        }
        messageLabel->setText(tr("Time ran out, so the server picked %1 for you.").arg(names.join(", ")));
        messageLabel->setVisible(true);
    }

    if (state.round_count() > 0 && state.status() != Event_DraftState::FINISHED) {
        const QString direction = state.pass_left() ? tr("passing left") : tr("passing right");
        QString round = state.commander_round()
                            ? tr("Commander pack, %1").arg(direction)
                            : tr("Pack %1 of %2, %3").arg(state.round()).arg(state.round_count()).arg(direction);
        if (state.turn_picks() > 1) {
            round += tr(" (pick %1 of %2 from this pack)").arg(state.turn_pick() + 1).arg(state.turn_picks());
        }
        roundLabel->setText(round);
    } else {
        roundLabel->setText(QString());
    }

    const int picksMade = state.pool_size();
    progressBar->setVisible(state.picks_total() > 0 && !isSpectating());
    progressBar->setRange(0, static_cast<int>(state.picks_total()));
    progressBar->setValue(picksMade);
    progressBar->setFormat(tr("%1 of %2 picks").arg(picksMade).arg(state.picks_total()));

    if (packChanged) {
        selectedCardId = 0;
        rebuildPack();
    }
    if (poolChanged || packChanged) {
        rebuildPool();
    }
    rebuildSeats();
    updateButtons();
    updateClock();
    if (state.status() == Event_DraftState::PICKING && state.seconds_left() >= 0) {
        clockTimer->start();
    } else {
        clockTimer->stop();
    }
}

QString DraftViewWidget::statusText() const
{
    const QString name = QString::fromStdString(state.settings().cube_name());
    switch (state.status()) {
        case Event_DraftState::NOT_STARTED:
            return isHost() ? tr("Start the draft when everyone has joined") : tr("Waiting for the host to start the draft");
        case Event_DraftState::PREPARING:
            return tr("Getting the cards ready...");
        case Event_DraftState::PICKING:
            return name.isEmpty() ? tr("Drafting") : tr("Drafting %1").arg(name);
        case Event_DraftState::PAUSED:
            return tr("The host paused the draft");
        case Event_DraftState::FINISHED:
            return tr("The draft is over: build a deck from your pool and load it");
    }
    return {};
}

void DraftViewWidget::rebuildPack()
{
    while (QLayoutItem *item = packLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (int i = 0; i < state.pack_size(); ++i) {
        const auto &card = state.pack(i);
        auto *cardWidget = new DraftPackCard(card, packWidget);
        packLayout->addWidget(cardWidget, i / PackColumns, i % PackColumns);
        const quint32 id = card.id();
        const CardRef ref = refOf(card);
        if (cardWidget->picture) {
            connect(cardWidget->picture, &CardInfoPictureWidget::cardClicked, this,
                    [this, id](QMouseEvent *event, const ExactCard &) {
                        if (event->button() == Qt::LeftButton) {
                            selectCard(id);
                        }
                    });
            connect(cardWidget->picture, &CardInfoPictureWidget::hoveredOnCard, this,
                    [this, ref](const ExactCard &) { emit cardHovered(ref); });
        }
        cardWidget->onSelect = [this, id]() { selectCard(id); };
        cardWidget->onPick = [this, id]() {
            selectCard(id);
            actPick();
        };
    }

    packScroll->setVisible(state.pack_size() > 0);
    packEmptyLabel->setVisible(state.pack_size() == 0);
    if (isSpectating()) {
        packEmptyLabel->setText(tr("You are watching this draft. Players' packs stay hidden."));
    } else if (state.status() == Event_DraftState::PICKING) {
        packEmptyLabel->setText(tr("Waiting for the next pack..."));
    } else if (state.status() == Event_DraftState::FINISHED) {
        packEmptyLabel->setText(tr("Open your pool in the deck editor, add basic lands and save the deck. Then load it "
                                   "here and get ready. The server only takes cards from your pool and basic lands."));
    } else {
        packEmptyLabel->setText(QString());
    }
}

void DraftViewWidget::selectCard(quint32 cardId)
{
    if (state.status() != Event_DraftState::PICKING) {
        return;
    }
    selectedCardId = cardId;
    for (int i = 0; i < packLayout->count(); ++i) {
        if (auto *cardWidget = static_cast<DraftPackCard *>(packLayout->itemAt(i)->widget())) {
            cardWidget->setSelected(cardWidget->cardId == cardId);
        }
    }
    updateButtons();
}

void DraftViewWidget::rebuildSeats()
{
    seatList->clear();
    for (const auto &seat : state.seats()) {
        QString line = QString::fromStdString(seat.name());
        QStringList notes;
        if (state.status() == Event_DraftState::PICKING || state.status() == Event_DraftState::PAUSED) {
            notes.append(tr("%n pick(s)", "", static_cast<int>(seat.picks_made())));
            if (seat.packs_waiting() > 1) {
                notes.append(tr("%n packs waiting", "", static_cast<int>(seat.packs_waiting())));
            } else if (seat.packs_waiting() == 0) {
                notes.append(tr("waiting"));
            }
            if (seat.seconds_left() >= 0 && seat.packs_waiting() > 0) {
                notes.append(tr("%1 s").arg(seat.seconds_left()));
            }
        }
        if (seat.left()) {
            notes.append(tr("left, picking at random"));
        } else if (!seat.connected()) {
            notes.append(tr("disconnected"));
        }
        if (seat.random_picks() > 0) {
            notes.append(tr("%n random pick(s)", "", static_cast<int>(seat.random_picks())));
        }
        if (!notes.isEmpty()) {
            line += "  ·  " + notes.join(", ");
        }
        seatList->addItem(line);
    }
    if (state.seats_size() == 0) {
        seatList->addItem(tr("Seats are set when the host starts the draft."));
    }
}

void DraftViewWidget::rebuildPool()
{
    QMap<QString, QPair<int, QString>> counts; // name -> (copies, provider id)
    int commanders = 0;
    for (const auto &card : state.pool()) {
        const QString name = QString::fromStdString(card.name());
        auto &entry = counts[name];
        ++entry.first;
        entry.second = QString::fromStdString(card.provider_id());
        commanders += card.commander() ? 1 : 0;
    }
    poolList->clear();
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        auto *item = new QListWidgetItem(QStringLiteral("%1 %2").arg(it.value().first).arg(it.key()));
        item->setData(Qt::UserRole, it.key());
        item->setData(Qt::UserRole + 1, it.value().second);
        poolList->addItem(item);
    }
    poolLabel->setText(commanders > 0 ? tr("My pool (%1 cards, %2 commanders)").arg(state.pool_size()).arg(commanders)
                                      : tr("My pool (%1 cards)").arg(state.pool_size()));
    poolLabel->setVisible(!isSpectating());
    poolList->setVisible(!isSpectating());
}

void DraftViewWidget::updateButtons()
{
    const auto status = state.status();
    startButton->setVisible(isHost() && status == Event_DraftState::NOT_STARTED);
    pauseButton->setVisible(isHost() && (status == Event_DraftState::PICKING || status == Event_DraftState::PAUSED));
    pauseButton->setText(status == Event_DraftState::PAUSED ? tr("Resume") : tr("Pause"));
    pickButton->setVisible(status == Event_DraftState::PICKING && state.pack_size() > 0);
    pickButton->setEnabled(selectedCardId != 0);
    const bool finished = status == Event_DraftState::FINISHED && !isSpectating();
    editorButton->setVisible(finished);
    loadDeckButton->setVisible(finished);
}

void DraftViewWidget::updateClock()
{
    if (state.status() != Event_DraftState::PICKING || state.seconds_left() < 0 || state.pack_size() == 0) {
        clockLabel->setText(QString());
        return;
    }
    const qint64 left = std::max<qint64>(0, state.seconds_left() - sinceState.elapsed() / 1000);
    clockLabel->setText(tr("%1 s to pick").arg(left));
    clockLabel->setStyleSheet(left <= 5 ? "color: #d33;" : "");
}

void DraftViewWidget::tickClock()
{
    updateClock();
}

void DraftViewWidget::actStartDraft()
{
    Command_DraftStart cmd;
    game->getGameEventHandler()->sendGameCommand(cmd);
    startButton->setEnabled(false);
    QTimer::singleShot(3000, startButton, [this]() { startButton->setEnabled(true); });
}

void DraftViewWidget::actPause()
{
    Command_DraftPause cmd;
    cmd.set_paused(state.status() != Event_DraftState::PAUSED);
    game->getGameEventHandler()->sendGameCommand(cmd);
}

void DraftViewWidget::actPick()
{
    if (selectedCardId == 0 || state.status() != Event_DraftState::PICKING) {
        return;
    }
    Command_DraftPick cmd;
    cmd.set_card_id(selectedCardId);
    game->getGameEventHandler()->sendGameCommand(cmd);
    selectedCardId = 0;
    pickButton->setEnabled(false);
}

LoadedDeck DraftViewWidget::poolAsDeck() const
{
    LoadedDeck deck;
    deck.deckList.setName(tr("Draft pool"));
    QList<CardRef> commanders;
    QMap<QString, int> counts;
    for (const auto &card : state.pool()) {
        const QString name = QString::fromStdString(card.name());
        ++counts[name];
        if (card.commander()) {
            commanders.append(refOf(card));
        }
    }
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        deck.deckList.addCards(it.key(), it.value(), DECK_ZONE_MAIN);
    }
    // Only one commander can be chosen for now; the player picks it in the editor.
    Q_UNUSED(commanders);
    return deck;
}
