/**
 * @file command_zone_logic.h
 * @ingroup GameLogicZones
 * @brief Logic layer for the command zone, used in the Commander format.
 */

#ifndef COCKATRICE_COMMAND_ZONE_LOGIC_H
#define COCKATRICE_COMMAND_ZONE_LOGIC_H
#include "card_zone_logic.h"

#include <QString>
#include <qtmetamacros.h>

class PlayerLogic;
class QObject;

/**
 * @class CommandZoneLogic
 * @brief Ordered, public list of cards that live outside the library, such as a commander.
 *
 * Behaves like the stack: cards keep the order they are put in, and new cards go
 * to the given index or the end. The server creates the zone and moves the deck's
 * commanders into it when a game starts.
 */
class CommandZoneLogic : public CardZoneLogic
{
    Q_OBJECT
public:
    CommandZoneLogic(PlayerLogic *_player,
                     const QString &_name,
                     bool _hasCardAttr,
                     bool _isShufflable,
                     bool _contentsKnown,
                     QObject *parent = nullptr);

protected:
    void addCardImpl(CardState *card, int x, int y) override;
};

#endif // COCKATRICE_COMMAND_ZONE_LOGIC_H
