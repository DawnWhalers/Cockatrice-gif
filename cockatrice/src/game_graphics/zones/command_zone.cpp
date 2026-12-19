#include "command_zone.h"

#include "../../interface/theme_manager.h"
#include "../board/card_drag_item.h"
#include "../board/card_item.h"
#include "../card_dimensions.h"

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QGraphicsItem>
#include <QList>
#include <QPainter>
#include <QPen>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <libcockatrice/game/player/player_actions.h>
#include <libcockatrice/game/player/player_logic.h>
#include <libcockatrice/game/zones/card_zone_logic.h>
#include <libcockatrice/game/zones/command_zone_logic.h>

namespace
{
// The card stack is centred vertically, so the label fits in the top padding.
constexpr qreal LABEL_HEIGHT = 12;
constexpr qreal PADDING = 8;
} // namespace

qreal CommandZone::defaultHeight()
{
    return CardDimensions::HEIGHT_F + LABEL_HEIGHT + 2 * PADDING;
}

CommandZone::CommandZone(CommandZoneLogic *_logic, qreal _zoneHeight, QGraphicsItem *parent)
    : SelectZone(_logic, parent), zoneHeight(_zoneHeight)
{
    connect(themeManager, &ThemeManager::themeChanged, this, &CommandZone::updateBg);
    updateBg();
    setCacheMode(DeviceCoordinateCache);
}

void CommandZone::updateBg()
{
    update();
}

QRectF CommandZone::boundingRect() const
{
    return {0, 0, CardDimensions::WIDTH_F * 1.5, zoneHeight};
}

void CommandZone::paint(QPainter *painter, const QStyleOptionGraphicsItem * /*option*/, QWidget * /*widget*/)
{
    const QRectF rect = boundingRect();
    if (playmatActive) {
        painter->fillRect(rect, QColor(0, 0, 0, 110));
    } else {
        // Same background as the stack, with a tint so the two sections read as separate.
        QBrush brush = themeManager->getExtraBgBrush(ThemeManager::Stack, getLogic()->getPlayer()->getZoneId());
        painter->fillRect(rect, brush);
        painter->fillRect(rect, QColor(90, 50, 140, 60));
    }

    // Divider between the command zone and the stack.
    painter->setPen(QPen(QColor(255, 255, 255, 140), 2));
    painter->drawLine(rect.bottomLeft(), rect.bottomRight());
    painter->drawLine(rect.topLeft(), rect.topRight());

    QFont font = painter->font();
    font.setPixelSize(10);
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(QColor(255, 255, 255, 170));
    painter->drawText(QRectF(0, 1, rect.width(), LABEL_HEIGHT), Qt::AlignCenter, tr("Command zone"));
}

void CommandZone::onPlaymatChanged(bool active)
{
    playmatActive = active;
    setCacheMode(active ? QGraphicsItem::NoCache : QGraphicsItem::DeviceCoordinateCache);
    update();
}

void CommandZone::handleDropEvent(const QList<CardDragItem *> &dragItems,
                                  CardZoneLogic *startZone,
                                  const QPoint &dropPoint)
{
    if (startZone == nullptr || startZone->getPlayer() == nullptr || dragItems.isEmpty()) {
        return;
    }

    bool sameZone = startZone == getLogic();
    int index = calcDropIndexFromY(dropPoint.y(), !sameZone, MIN_CARD_VISIBLE);
    if (sameZone) {
        const auto &cards = cardItems();
        if (!cards.isEmpty() && cards.at(index)->getId() == dragItems.at(0)->getId()) {
            return;
        }
    }

    QList<CardMoveRequest> cards;
    cards.reserve(dragItems.size());
    for (const CardDragItem *item : dragItems) {
        if (item) {
            cards.append(CardMoveRequest{item->getId(), item->isForceFaceDown()});
        }
    }

    getLogic()->getPlayer()->getPlayerActions()->moveCards(startZone, getLogic(), index, 0, cards);
}

void CommandZone::reorganizeCards()
{
    if (!cardItems().isEmpty()) {
        const auto params = buildStackParams(MIN_CARD_VISIBLE);
        layoutCardsVertically(params);
    }
    update();
}
