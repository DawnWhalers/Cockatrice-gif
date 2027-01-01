#ifndef SERVER_DRAFT_HTTP_CARD_SOURCE_H
#define SERVER_DRAFT_HTTP_CARD_SOURCE_H

#include <game/draft/server_draft_card_source.h>

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

/**
 * @brief Fetches cubes from CubeCobra and set lists from Scryfall over HTTPS.
 *
 * Lives on the thread that made it (the server's main thread); requests from
 * game threads are moved onto it. Set lists are kept for a day so a table that
 * drafts the same set again does not fetch it twice.
 */
class Server_DraftHttpCardSource : public QObject, public Server_DraftCardSource
{
    Q_OBJECT
public:
    explicit Server_DraftHttpCardSource(QObject *parent = nullptr);

    void fetchCubeCobra(const QString &cubeId, QObject *context, CubeCallback callback) override;
    void fetchSet(const QString &setCode, QObject *context, SetCallback callback) override;

    /** @brief Scryfall search address for the booster cards of @p setCode. */
    static QUrl setSearchUrl(const QString &setCode, bool boosterOnly);
    static QUrl cubeCobraUrl(const QString &cubeId);

private:
    struct CachedSet
    {
        QList<DraftCardData> cards;
        QDateTime fetched;
    };

    QNetworkAccessManager *network;
    QHash<QString, CachedSet> setCache;

    QNetworkReply *get(const QUrl &url);
    void fetchSetPage(const QString &setCode,
                      const QUrl &url,
                      bool boosterOnly,
                      QList<DraftCardData> soFar,
                      QObject *context,
                      SetCallback callback);
};

#endif
