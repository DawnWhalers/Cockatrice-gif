#include "player_target.h"

#include "../../client/settings/cache_settings.h"
#include "../../interface/ai_agent_marks.h"
#include "../../interface/pixel_map_generator.h"
#include "../../interface/theme_manager.h"
#include "../board/abstract_counter.h"
#include "../board/abstract_graphics_item.h"
#include "../board/arrow_target.h"
#include "../game_scene.h"
#include "libcockatrice/settings/interface_settings.h"
#include "user_level.h"

#include <QBrush>
#include <QColor>
#include <QFlag>
#include <QFlags>
#include <QFont>
#include <QFontMetrics>
#include <QObject>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmapCache>
#include <QPointF>
#include <QRadialGradient>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QTransform>
#include <QtGlobal>
#include <QtMath>
#include <libcockatrice/game/player/player_info.h>
#include <libcockatrice/game/player/player_logic.h>
#include <libcockatrice/protocol/pb/serverinfo_user.pb.h>
#include <qnamespace.h>
#include <qnumeric.h>
#include <string>
#include <sys/types.h>
#include <libcockatrice/protocol/user_display_name.h>

class CounterState;
class QGraphicsItem;

PlayerCounter::PlayerCounter(CounterState *state, PlayerLogic *player, QGraphicsItem *parent)
    : AbstractCounter(state, player, false, false, parent)
{
}

QRectF PlayerCounter::boundingRect() const
{
    return {0, 0, 50, 30};
}

void PlayerCounter::paint(QPainter *painter, const QStyleOptionGraphicsItem * /*option*/, QWidget * /*widget*/)
{
    const int radius = 15;
    const qreal border = 1.5;
    // The box is drawn with a border-wide stroke straddling the path, so the
    // visible outline spans [inset, inset + border]. Fills that must not cover
    // the outline (e.g. the life-change flash) use a path inset by `border`.
    const auto makePath = [](qreal inset) {
        QPainterPath path(QPointF(50 - inset, inset));
        path.lineTo(radius, inset);
        path.arcTo(inset, inset, 2 * radius, 2 * radius, 90, 90);
        path.lineTo(inset, 30 - inset);
        path.lineTo(50 - inset, 30 - inset);
        path.closeSubpath();
        return path;
    };
    QPainterPath path = makePath(border / 2);

    QPen pen(QColor(100, 100, 100));
    pen.setWidthF(border);
    painter->setPen(pen);
    painter->setBrush(hovered ? QColor(50, 50, 50, 160) : QColor(0, 0, 0, 160));

    painter->drawPath(path);

    QRectF translatedRect = path.controlPointRect();
    QSize translatedSize = translatedRect.size().toSize();
    QFont font = themeManager->cardTextFont();
    font.setWeight(QFont::Bold);
    font.setPixelSize(qMax(qRound(translatedSize.height() / 1.3), 9));
    painter->setFont(font);
    painter->setPen(Qt::white);
    painter->drawText(translatedRect, Qt::AlignCenter, QString::number(value));

    // Life-change flash: emerald on gain, red on loss, decaying over a few ticks.
    if (flashAlpha > 0) {
        painter->save();
        QColor flashColor = flashDelta > 0 ? QColor(52, 224, 122) : QColor(239, 68, 68);
        flashColor.setAlphaF(0.45 * flashAlpha);
        painter->setPen(Qt::NoPen);
        painter->setBrush(flashColor);
        painter->setOpacity(0.85);
        painter->drawPath(makePath(border));
        painter->restore();
    }
}

void PlayerCounter::onValueChanged(int oldValue, int newValue, bool skipDamageAnimation)
{
    flashDelta = newValue - oldValue;
    if (flashDelta == 0) {
        return;
    }

    if (!SettingsCache::instance().userInterface().getLifeCounterAnimationsEnabled()) {
        flashAlpha = 0.0;
        return;
    }

    if (skipDamageAnimation) {
        flashAlpha = 0.0;
        return;
    }

    flashAlpha = 1.0;
    flashClock.start();
    if (scene()) {
        static_cast<GameScene *>(scene())->registerAnimationItem(this);
    }
}

bool PlayerCounter::animationEvent()
{
    flashAlpha = 1.0 - flashClock.elapsed() / flashDurationMs;
    if (flashAlpha <= 0.0) {
        flashAlpha = 0.0;
        return false;
    }
    update();
    return true;
}

PlayerTarget::PlayerTarget(PlayerLogic *_owner, QGraphicsItem *parentItem)
    : ArrowTarget(_owner, parentItem), playerCounter(nullptr)
{
    setCacheMode(DeviceCoordinateCache);

    const std::string &bmp = _owner->getPlayerInfo().userInfo.avatar_bmp();
    if (!fullPixmap.loadFromData((const uchar *)bmp.data(), static_cast<uint>(bmp.size()))) {
        fullPixmap = QPixmap();
    }
    if (AiAgentMarks::isAiAgent(_owner->getPlayerInfo().userInfo)) {
        setToolTip(AiAgentMarks::tooltip(_owner->getPlayerInfo().userInfo));
    }
}

PlayerTarget::~PlayerTarget()
{
    // Explicit deletion is necessary in spite of parent/child relationship
    // as we need this object to be alive to receive the destroyed() signal.
    delete playerCounter;
}

QRectF PlayerTarget::boundingRect() const
{
    return {0, 0, 160, 64};
}

void PlayerTarget::paint(QPainter *painter, const QStyleOptionGraphicsItem * /*option*/, QWidget * /*widget*/)
{
    const ServerInfo_User &info = owner->getPlayerInfo().userInfo;

    const qreal border = 2;

    QRectF avatarBoundingRect = boundingRect().adjusted(border, border, -border, -border);
    QRectF translatedRect = painter->combinedTransform().mapRect(avatarBoundingRect);
    QSize translatedSize = translatedRect.size().toSize();
    QPixmap cachedPixmap;
    // The key must cover everything the generated pawn depends on: the rendered
    // size, the user level, and the pixmap being drawn. fullPixmap.cacheKey() is
    // 0 for every null pixmap, so the default-pawn branch additionally needs the
    // pawn's privlevel (lowercased, matching UserLevelPixmapGenerator) and colors
    // in the key — otherwise two players without a custom avatar (and the same
    // user level) would share one cached pawn.
    const QString cacheKey = "avatar" + QString::number(translatedSize.width()) + "_" +
                             QString::number(translatedSize.height()) + "_" + QString::number(info.user_level()) + "_" +
                             QString::number(fullPixmap.cacheKey()) + "_" +
                             QString::fromStdString(info.privlevel()).toLower() + "_" +
                             QString::fromStdString(info.pawn_colors().left_side()) + "_" +
                             QString::fromStdString(info.pawn_colors().right_side()) + "_" +
                             QString::number(AiAgentMarks::isAiAgent(info));
    if (!QPixmapCache::find(cacheKey, &cachedPixmap)) {
        cachedPixmap = QPixmap(translatedSize.width(), translatedSize.height());

        QPainter tempPainter(&cachedPixmap);
        // pow(foo, 0.5) equals to sqrt(foo), but using sqrt(foo) in this context will produce a compile error with
        // MSVC++
        QRadialGradient grad(translatedRect.center(), qPow(translatedSize.width() * translatedSize.width() +
                                                               translatedSize.height() * translatedSize.height(),
                                                           0.5) /
                                                          2);
        grad.setColorAt(1, Qt::black);
        grad.setColorAt(0, QColor(180, 180, 180));
        tempPainter.fillRect(QRectF(0, 0, translatedSize.width(), translatedSize.height()), grad);

        if (fullPixmap.isNull()) {
            int sideLength = translatedSize.height();
            QPixmap tempPixmap =
                AiAgentMarks::isAiAgent(info)
                    ? AiAgentPixmapGenerator::generatePixmap(sideLength)
                    : UserLevelPixmapGenerator::generatePixmap(sideLength, UserLevelFlags(info.user_level()),
                                                               info.pawn_colors(), false,
                                                               QString::fromStdString(info.privlevel()));
            int x = (translatedSize.width() - sideLength) / 2;
            int y = 0;
            tempPainter.drawPixmap(x, y, tempPixmap);
        } else {
            QPixmap tempPixmap = fullPixmap.scaled(translatedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            int x = (translatedSize.width() - tempPixmap.width()) / 2;
            int y = (translatedSize.height() - tempPixmap.height()) / 2;
            tempPainter.drawPixmap(x, y, tempPixmap);
        }

        if (!fullPixmap.isNull() && AiAgentMarks::isAiAgent(info)) {
            // An agent's own picture keeps a small robot in the corner, so a photo can't hide that it's an agent.
            const int badgeSize = qMax(12, translatedSize.height() / 3);
            tempPainter.drawPixmap(QRect(4, 4, badgeSize, badgeSize),
                                   AiAgentPixmapGenerator::generatePixmap(badgeSize));
        }

        QPixmapCache::insert(cacheKey, cachedPixmap);
    }

    painter->save();
    resetPainterTransform(painter);
    painter->translate((translatedSize.width() - cachedPixmap.width()) / 2.0, 0);
    painter->drawPixmap(translatedRect, cachedPixmap, cachedPixmap.rect());
    painter->restore();

    QRectF nameRect = QRectF(0, boundingRect().height() - 20, 110, 20);
    painter->fillRect(nameRect, QColor(0, 0, 0, 160));
    QRectF translatedNameRect = painter->combinedTransform().mapRect(nameRect);

    painter->save();
    resetPainterTransform(painter);

    QString name = userDisplayName(info);
    QFont font = themeManager->appFont(AppFont::CardText);
    font.setPixelSize(qMax(qRound(translatedNameRect.height() / 1.5), 9));
    painter->setFont(font);
    if (AiAgentMarks::isAiAgent(info)) {
        // Shorten only the part the agent picked, so the "[AI]" tag always stays on the plate.
        const QFontMetrics metrics(font);
        const QString tag = AiAgentTag::tag();
        const int room = qRound(translatedNameRect.width()) - metrics.horizontalAdvance("  " + tag) - 2;
        name = tag + metrics.elidedText(AiAgentTag::withoutTag(name), Qt::ElideRight, qMax(0, room));
        painter->setPen(QColor(165, 243, 252)); // light cyan, readable on the dark plate
    } else {
        if (name.size() > 13) {
            name = name.mid(0, 10) + "...";
        }
        painter->setPen(Qt::white);
    }
    painter->drawText(translatedNameRect, Qt::AlignVCenter | Qt::AlignLeft, "  " + name);
    painter->restore();

    QPen pen(QColor(100, 100, 100));
    pen.setWidth(border);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->drawRect(boundingRect().adjusted(border / 2, border / 2, -border / 2, -border / 2));

    if (getBeingPointedAt()) {
        painter->fillRect(boundingRect(), QBrush(QColor(255, 0, 0, 100)));
    }
}

AbstractCounter *PlayerTarget::addCounter(CounterState *state)
{
    if (playerCounter) {
        disconnect(playerCounter, nullptr, this, nullptr);
        playerCounter->delCounter();
    }
    playerCounter = new PlayerCounter(state, owner, this);
    playerCounter->setPos(boundingRect().width() - playerCounter->boundingRect().width(),
                          boundingRect().height() - playerCounter->boundingRect().height());
    connect(playerCounter, &PlayerCounter::destroyed, this, &PlayerTarget::counterDeleted);
    return playerCounter;
}

void PlayerTarget::counterDeleted()
{
    playerCounter = nullptr;
}
