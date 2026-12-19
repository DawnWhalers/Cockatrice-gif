/**
 * @file command_zone.h
 * @ingroup GameGraphicsZones
 * @brief Graphical zone for the Commander command zone, drawn as a section split off the top of the stack column.
 */

#ifndef COMMANDZONE_H
#define COMMANDZONE_H

#include "select_zone.h"

#include <QtGlobal>
#include <qtmetamacros.h>

class QGraphicsItem;
class CommandZoneLogic;

class CommandZone : public SelectZone
{
    Q_OBJECT
private:
    qreal zoneHeight;
    bool playmatActive = false;
private slots:
    void updateBg();

public slots:
    void onPlaymatChanged(bool active);

public:
    /** @brief Height that fits one card plus the zone label and a little padding. */
    static qreal defaultHeight();

    CommandZone(CommandZoneLogic *_logic, qreal _zoneHeight, QGraphicsItem *parent);
    void
    handleDropEvent(const QList<CardDragItem *> &dragItems, CardZoneLogic *startZone, const QPoint &dropPoint) override;
    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    void reorganizeCards() override;
};

#endif
