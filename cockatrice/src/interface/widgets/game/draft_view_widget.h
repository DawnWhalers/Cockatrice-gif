/**
 * @file draft_view_widget.h
 * @ingroup GameWidgets
 */

#ifndef DRAFT_VIEW_WIDGET_H
#define DRAFT_VIEW_WIDGET_H

#include <QElapsedTimer>
#include <QWidget>
#include <libcockatrice/deck_list/loaded_deck.h>
#include <libcockatrice/protocol/pb/event_draft_state.pb.h>
#include <libcockatrice/utility/card_ref.h>

class AbstractGame;
class QGridLayout;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QTimer;

/**
 * @brief The draft table: the pack in hand, the seats, the clock and the pool.
 *
 * It only shows what the server sent this client (a spectator gets the seats
 * and nothing else) and sends picks back. A click selects a card and Pick
 * confirms it, so a stray click never takes a card.
 */
class DraftViewWidget : public QWidget
{
    Q_OBJECT
public:
    explicit DraftViewWidget(AbstractGame *game, QWidget *parent = nullptr);

    [[nodiscard]] bool hasState() const
    {
        return stateReceived;
    }
    [[nodiscard]] Event_DraftState::Status getStatus() const
    {
        return state.status();
    }
    /** @brief The drafted cards as a deck: commanders set, basics left for the player. */
    [[nodiscard]] LoadedDeck poolAsDeck() const;

public slots:
    void setState(const Event_DraftState &state);

signals:
    void cardHovered(const CardRef &card);
    void openDeckEditor(const LoadedDeck &deck);
    void showDeckLoading();

private slots:
    void actStartDraft();
    void actPause();
    void actPick();
    void tickClock();

private:
    AbstractGame *game;
    Event_DraftState state;
    bool stateReceived = false;
    quint32 selectedCardId = 0;
    QElapsedTimer sinceState;

    QLabel *titleLabel;
    QLabel *roundLabel;
    QLabel *clockLabel;
    QLabel *messageLabel;
    QProgressBar *progressBar;
    QPushButton *startButton;
    QPushButton *pauseButton;
    QPushButton *pickButton;
    QPushButton *editorButton;
    QPushButton *loadDeckButton;
    QListWidget *seatList;
    QListWidget *poolList;
    QLabel *poolLabel;
    QWidget *packWidget;
    QGridLayout *packLayout;
    QScrollArea *packScroll;
    QLabel *packEmptyLabel;
    QTimer *clockTimer;

    [[nodiscard]] bool isHost() const;
    [[nodiscard]] bool isSpectating() const;
    void rebuildPack();
    void rebuildSeats();
    void rebuildPool();
    void updateButtons();
    void updateClock();
    void selectCard(quint32 cardId);
    [[nodiscard]] QString statusText() const;
};

#endif // DRAFT_VIEW_WIDGET_H
