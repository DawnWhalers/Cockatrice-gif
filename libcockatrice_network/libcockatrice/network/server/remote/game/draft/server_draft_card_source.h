#ifndef SERVER_DRAFT_CARD_SOURCE_H
#define SERVER_DRAFT_CARD_SOURCE_H

#include "draft_types.h"

#include <QObject>
#include <QString>
#include <functional>

/**
 * @brief Where a draft gets card lists it does not have locally.
 *
 * A draft table asks for a CubeCobra cube or the booster cards of a set when the
 * host starts the draft. Answers arrive later, on the thread of @p context, and
 * never after @p context is destroyed.
 */
class Server_DraftCardSource
{
public:
    virtual ~Server_DraftCardSource() = default;

    using CubeCallback = std::function<void(const DraftCubeList &cube, const QString &error)>;
    using SetCallback = std::function<void(const QList<DraftCardData> &cards, const QString &error)>;

    /** @brief Fetches a CubeCobra cube by its id. An empty error means success. */
    virtual void fetchCubeCobra(const QString &cubeId, QObject *context, CubeCallback callback) = 0;

    /** @brief Fetches the cards that appear in boosters of one set (lower case code). */
    virtual void fetchSet(const QString &setCode, QObject *context, SetCallback callback) = 0;
};

#endif
