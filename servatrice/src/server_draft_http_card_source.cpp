#include "server_draft_http_card_source.h"

#include <game/draft/draft_card_lists.h>

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>
#include <QUrlQuery>

namespace
{
constexpr qint64 MaxReplyBytes = 32 * 1024 * 1024;
constexpr int MaxSetPages = 10;
constexpr int RequestTimeoutMs = 20000;
constexpr qint64 SetCacheSeconds = 24 * 60 * 60;

/// Runs @p call on @p context's thread, unless @p context is gone by then.
template <typename F> void deliver(QObject *context, F call)
{
    QTimer::singleShot(0, context, std::move(call));
}
} // namespace

Server_DraftHttpCardSource::Server_DraftHttpCardSource(QObject *parent)
    : QObject(parent), network(new QNetworkAccessManager(this))
{
    network->setTransferTimeout(RequestTimeoutMs);
}

QUrl Server_DraftHttpCardSource::cubeCobraUrl(const QString &cubeId)
{
    return QUrl(QStringLiteral("https://cubecobra.com/cube/api/cubeJSON/") + QUrl::toPercentEncoding(cubeId));
}

QUrl Server_DraftHttpCardSource::setSearchUrl(const QString &setCode, bool boosterOnly)
{
    QUrl url(QStringLiteral("https://api.scryfall.com/cards/search"));
    QUrlQuery query;
    QString search = QStringLiteral("set:%1 game:paper -type:basic").arg(setCode);
    if (boosterOnly) {
        search += QStringLiteral(" is:booster");
    }
    query.addQueryItem(QStringLiteral("q"), search);
    query.addQueryItem(QStringLiteral("unique"), QStringLiteral("cards"));
    query.addQueryItem(QStringLiteral("order"), QStringLiteral("set"));
    url.setQuery(query);
    return url;
}

QNetworkReply *Server_DraftHttpCardSource::get(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Servatrice-Draft/1.0"));
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto *reply = network->get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > MaxReplyBytes) {
            reply->abort();
        }
    });
    return reply;
}

void Server_DraftHttpCardSource::fetchCubeCobra(const QString &cubeId, QObject *context, CubeCallback callback)
{
    QPointer<QObject> guard(context);
    QMetaObject::invokeMethod(this, [this, cubeId, guard, callback]() {
        QNetworkReply *reply = get(cubeCobraUrl(cubeId));
        connect(reply, &QNetworkReply::finished, this, [reply, guard, callback]() {
            reply->deleteLater();
            DraftCubeList cube;
            QString error;
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() != QNetworkReply::NoError && status != 404) {
                error = QStringLiteral("The server could not reach CubeCobra (%1).").arg(reply->errorString());
            } else if (status == 404) {
                error = QStringLiteral("CubeCobra has no cube with that id.");
            } else {
                cube = DraftCardLists::parseCubeCobraJson(reply->readAll(), &error);
            }
            if (guard) {
                deliver(guard.data(), [callback, cube, error]() { callback(cube, error); });
            }
        });
    });
}

void Server_DraftHttpCardSource::fetchSet(const QString &setCode, QObject *context, SetCallback callback)
{
    QPointer<QObject> guard(context);
    QMetaObject::invokeMethod(this, [this, setCode, guard, callback]() {
        const auto cached = setCache.constFind(setCode);
        if (cached != setCache.constEnd() &&
            cached->fetched.secsTo(QDateTime::currentDateTimeUtc()) < SetCacheSeconds) {
            const auto cards = cached->cards;
            if (guard) {
                deliver(guard.data(), [callback, cards]() { callback(cards, QString()); });
            }
            return;
        }
        fetchSetPage(setCode, setSearchUrl(setCode, true), true, {}, guard.data(), callback);
    });
}

void Server_DraftHttpCardSource::fetchSetPage(const QString &setCode,
                                              const QUrl &url,
                                              bool boosterOnly,
                                              QList<DraftCardData> soFar,
                                              QObject *context,
                                              SetCallback callback)
{
    QPointer<QObject> guard(context);
    QNetworkReply *reply = get(url);
    connect(reply, &QNetworkReply::finished, this, [this, reply, setCode, boosterOnly, soFar, guard, callback]() {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        auto finish = [guard, callback](const QList<DraftCardData> &cards, const QString &error) {
            if (guard) {
                deliver(guard.data(), [callback, cards, error]() { callback(cards, error); });
            }
        };

        if (status == 404 && soFar.isEmpty()) {
            // Scryfall answers 404 when nothing matches. Some old or odd sets have
            // no booster flag; try once more with every card of the set.
            if (boosterOnly) {
                fetchSetPage(setCode, setSearchUrl(setCode, false), false, {}, guard.data(), callback);
            } else {
                finish({}, QStringLiteral("Scryfall has no cards for the set %1.").arg(setCode.toUpper()));
            }
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            finish({}, QStringLiteral("The server could not reach Scryfall (%1).").arg(reply->errorString()));
            return;
        }
        QString error;
        const auto page = DraftCardLists::parseScryfallSearch(body, &error);
        if (!error.isEmpty()) {
            finish({}, error);
            return;
        }
        QList<DraftCardData> cards = soFar + page.cards;
        const int pages = static_cast<int>(cards.size() / 175) + 1;
        if (!page.nextPage.isEmpty() && pages < MaxSetPages) {
            const QUrl next(page.nextPage);
            if (next.scheme() == "https" && next.host() == "api.scryfall.com") {
                // Scryfall asks for a short pause between requests.
                QTimer::singleShot(100, this, [this, setCode, next, boosterOnly, cards, guard, callback]() {
                    fetchSetPage(setCode, next, boosterOnly, cards, guard.data(), callback);
                });
                return;
            }
        }
        setCache.insert(setCode, CachedSet{cards, QDateTime::currentDateTimeUtc()});
        finish(cards, QString());
    });
}
