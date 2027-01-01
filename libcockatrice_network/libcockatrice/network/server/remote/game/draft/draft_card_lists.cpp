#include "draft_card_lists.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

namespace DraftCardLists
{
namespace
{
enum class Section
{
    Main,
    Commanders,
};

bool isCommanderHeader(const QString &word)
{
    const QString lower = word.trimmed().toLower();
    return lower == "commander" || lower == "commanders" || lower == "command zone";
}

/// Returns true and sets @p section when @p line is a section header.
bool readSectionHeader(const QString &line, Section &section)
{
    static const QRegularExpression bracketed(QStringLiteral("^\\[([^\\]]*)\\]$"));
    const auto match = bracketed.match(line);
    if (match.hasMatch()) {
        section = match.captured(1).toLower().contains("commander") ? Section::Commanders : Section::Main;
        return true;
    }
    if (line.endsWith(':')) {
        const QString name = line.left(line.size() - 1);
        if (isCommanderHeader(name)) {
            section = Section::Commanders;
            return true;
        }
        const QString lower = name.trimmed().toLower();
        if (lower == "main" || lower == "mainboard" || lower == "deck" || lower == "cube") {
            section = Section::Main;
            return true;
        }
    }
    if (isCommanderHeader(line)) {
        section = Section::Commanders;
        return true;
    }
    return false;
}

QString jsonString(const QJsonObject &object, const char *key)
{
    const QJsonValue value = object.value(QLatin1String(key));
    return value.isString() ? value.toString() : QString();
}

bool tagsNameCommander(const QJsonValue &tags)
{
    if (!tags.isArray()) {
        return false;
    }
    for (const auto &tag : tags.toArray()) {
        const QString lower = tag.toString().trimmed().toLower();
        if (lower == "commander" || lower == "commanders" || lower == "cmdr") {
            return true;
        }
    }
    return false;
}

DraftCardData cubeCobraCard(const QJsonObject &card)
{
    const QJsonObject details = card.value("details").toObject();
    DraftCardData data;
    data.name = jsonString(details, "name");
    data.setCode = jsonString(details, "set").toLower();
    data.collectorNumber = jsonString(details, "collector_number");
    data.providerId = jsonString(details, "scryfall_id");
    data.rarity = jsonString(card, "rarity");
    if (data.rarity.isEmpty()) {
        data.rarity = jsonString(details, "rarity");
    }
    data.rarity = data.rarity.toLower();
    data.typeLine = jsonString(card, "type_line");
    if (data.typeLine.isEmpty()) {
        data.typeLine = jsonString(details, "type");
    }
    return data;
}
} // namespace

DraftCubeList parseCubeText(const QString &text)
{
    static const QRegularExpression cardLine(
        QStringLiteral("^(?:(\\d+)\\s*[xX]?\\s+)?(.+?)(?:\\s+[\\(\\[]([A-Za-z0-9]{2,6})[\\)\\]](?:\\s+(\\S+))?)?$"));
    static const QRegularExpression trailingMarks(QStringLiteral("(\\s+\\*[A-Za-z]+\\*)+$"));

    DraftCubeList result;
    Section section = Section::Main;
    const QStringList lines = text.split('\n');
    const int lineCount = qMin<int>(lines.size(), MaxCubeLines);
    for (int i = 0; i < lineCount; ++i) {
        QString line = lines.at(i).trimmed();
        if (line.isEmpty() || line.startsWith("//") || line.startsWith('#')) {
            continue;
        }
        if (readSectionHeader(line, section)) {
            continue;
        }
        line.remove(trailingMarks);
        const auto match = cardLine.match(line);
        if (!match.hasMatch() || match.captured(2).trimmed().isEmpty()) {
            result.errors.append(QStringLiteral("line %1: %2").arg(i + 1).arg(line));
            continue;
        }
        int count = match.captured(1).isEmpty() ? 1 : match.captured(1).toInt();
        if (count <= 0) {
            continue;
        }
        count = qMin(count, MaxCopiesPerLine);
        DraftCardData data;
        data.name = match.captured(2).trimmed();
        data.setCode = match.captured(3).toLower();
        data.collectorNumber = match.captured(4);
        data.commander = section == Section::Commanders;
        auto &target = section == Section::Commanders ? result.commanders : result.main;
        for (int copy = 0; copy < count; ++copy) {
            target.append(data);
        }
    }
    return result;
}

DraftCubeList parseCubeCobraJson(const QByteArray &json, QString *error)
{
    DraftCubeList result;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = QStringLiteral("CubeCobra did not send a cube.");
        }
        return result;
    }
    result.name = document.object().value("name").toString().trimmed().left(60);
    const QJsonObject cards = document.object().value("cards").toObject();
    if (!cards.value("mainboard").isArray()) {
        if (error) {
            *error = QStringLiteral("CubeCobra's cube has no main list.");
        }
        return result;
    }
    for (auto board = cards.constBegin(); board != cards.constEnd(); ++board) {
        const QString boardName = board.key().toLower();
        const bool commanderBoard = boardName.contains("commander");
        if (boardName != "mainboard" && !commanderBoard) {
            continue; // maybeboard and the like are not dealt
        }
        for (const auto &value : board.value().toArray()) {
            const QJsonObject card = value.toObject();
            DraftCardData data = cubeCobraCard(card);
            if (data.name.isEmpty()) {
                continue;
            }
            data.commander = commanderBoard || tagsNameCommander(card.value("tags"));
            (data.commander ? result.commanders : result.main).append(data);
        }
    }
    if (result.main.isEmpty() && result.commanders.isEmpty() && error) {
        *error = QStringLiteral("CubeCobra's cube is empty.");
    }
    return result;
}

QString cubeListToText(const DraftCubeList &cube)
{
    auto line = [](const DraftCardData &card) {
        QString text = QStringLiteral("1 ") + card.name;
        if (!card.setCode.isEmpty()) {
            text += QStringLiteral(" (") + card.setCode.toUpper() + QStringLiteral(")");
            if (!card.collectorNumber.isEmpty()) {
                text += QStringLiteral(" ") + card.collectorNumber;
            }
        }
        return text;
    };
    QStringList lines;
    for (const auto &card : cube.main) {
        lines.append(line(card));
    }
    if (!cube.commanders.isEmpty()) {
        lines.append(QString());
        lines.append(QStringLiteral("[Commanders]"));
        for (const auto &card : cube.commanders) {
            lines.append(line(card));
        }
    }
    return lines.join(QStringLiteral("\n"));
}

ScryfallPage parseScryfallSearch(const QByteArray &json, QString *error)
{
    ScryfallPage page;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = QStringLiteral("Scryfall did not send a card list.");
        }
        return page;
    }
    const QJsonObject root = document.object();
    if (jsonString(root, "object") == "error") {
        if (error) {
            *error = jsonString(root, "details");
            if (error->isEmpty()) {
                *error = QStringLiteral("Scryfall could not find that set.");
            }
        }
        return page;
    }
    for (const auto &value : root.value("data").toArray()) {
        const QJsonObject card = value.toObject();
        DraftCardData data;
        data.name = jsonString(card, "name");
        data.setCode = jsonString(card, "set").toLower();
        data.collectorNumber = jsonString(card, "collector_number");
        data.rarity = jsonString(card, "rarity").toLower();
        data.typeLine = jsonString(card, "type_line");
        data.providerId = jsonString(card, "id");
        if (!data.name.isEmpty()) {
            page.cards.append(data);
        }
    }
    if (root.value("has_more").toBool()) {
        page.nextPage = jsonString(root, "next_page");
    }
    return page;
}

QString cubeCobraIdFromInput(const QString &input)
{
    QString id = input.trimmed();
    static const QRegularExpression inLink(QStringLiteral("cubecobra\\.com/cube/[a-z]+/([A-Za-z0-9_-]+)"));
    const auto match = inLink.match(id);
    if (match.hasMatch()) {
        id = match.captured(1);
    }
    static const QRegularExpression bare(QStringLiteral("^[A-Za-z0-9_-]{1,64}$"));
    return bare.match(id).hasMatch() ? id : QString();
}

QString normaliseSetCode(const QString &code)
{
    const QString lower = code.trimmed().toLower();
    static const QRegularExpression setCode(QStringLiteral("^[a-z0-9]{2,6}$"));
    return setCode.match(lower).hasMatch() ? lower : QString();
}
} // namespace DraftCardLists
