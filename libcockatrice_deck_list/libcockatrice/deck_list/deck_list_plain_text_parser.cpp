#include "deck_list_plain_text_parser.h"

#include "deck_list_node_tree.h"
#include "libcockatrice/deck_list/deck_list.h"
#include "tree/inner_deck_list_node.h"

#include <QChar>
#include <QList>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QtGlobal>
#include <algorithm>
#include <qnamespace.h>

namespace DeckListPlainText
{

namespace
{
enum class Section
{
    None,
    Commander,
    Main,
    Side,
    Skip
};

/**
 * @brief Reads a section header such as "Commander", "Deck" or "Sideboard (15)".
 *
 * Deck sites (Moxfield, Archidekt, MTG Arena) export Commander decks with the commander
 * under its own header, so a list that names one is read section by section.
 */
Section sectionHeader(const QString &line)
{
    static const QRegularExpression reHeader(
        R"(^\s*(?://\s*)?(commanders?|deck|main ?deck|mainboard|sideboard|maybeboard|considering|companions?|about)\s*(?:\(\d+\))?\s*:?\s*$)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = reHeader.match(line);
    if (!match.hasMatch()) {
        return Section::None;
    }
    const QString word = match.captured(1).toLower().remove(' ');
    if (word.startsWith("commander")) {
        return Section::Commander;
    }
    if (word == "sideboard" || word.startsWith("companion")) {
        return Section::Side;
    }
    if (word == "maybeboard" || word == "considering" || word == "about") {
        return Section::Skip;
    }
    return Section::Main;
}

struct ParsedLine
{
    QString name;
    int amount = 1;
    QString setCode;
    QString collectorNumber;
    bool sideboardMark = false; ///< The line started with "SB:"
};

/**
 * @brief Reads one card line: amount, name, an "SB:" mark, and a set code and collector number.
 */
ParsedLine parseCardLine(const QString &rawLine)
{
    static const QRegularExpression reSBMark("^\\s*sb:\\s*(.+)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reMultiplier(R"(^[xX\(\[]*(\d+)[xX\*\)\]]* ?(.+))");
    static const QRegularExpression reTabQuantity(R"(^\d+[xX]?$)");
    // Set code and collector number with attached symbols: (PLST) LRW-123 or (PLST) 2094
    static const QRegularExpression reHyphenFormat(R"(\((\w{3,})\)\s+(\w{3,})-(\d+[^\w\s]*))");
    static const QRegularExpression reRegularFormat(R"(\((\w{3,})\)\s+(\d+[^\w\s]*))");

    ParsedLine parsed;
    QString cardName = rawLine.simplified();

    // Card names never contain tab characters, so a leading numeric field
    // marks a tabular record emitted by third-party deck tools (e.g. Delver
    // Lens "2\tCard Name\tSet Name"). The first two columns are the quantity
    // and the card name; any further columns are printer/set metadata and
    // are discarded.
    bool hasTabQuantity = false;
    const auto tabFields = rawLine.split('\t');
    int firstField = 0;
    while (firstField < tabFields.size() && tabFields.at(firstField).trimmed().isEmpty()) {
        ++firstField;
    }
    if (firstField + 1 < tabFields.size()) {
        const QString quantity = tabFields.at(firstField).trimmed();
        if (reTabQuantity.match(quantity).hasMatch()) {
            hasTabQuantity = true;
            QString digits = quantity;
            if (digits.endsWith('x') || digits.endsWith('X')) {
                digits.chop(1);
            }
            parsed.amount = digits.toInt();
            cardName = tabFields.at(firstField + 1).simplified();
        }
    }

    auto match = reSBMark.match(cardName);
    if (match.hasMatch()) {
        parsed.sideboardMark = true;
        cardName = match.captured(1);
    }

    // Check for foil status at the end of the card name
    if (cardName.endsWith("*F*", Qt::CaseInsensitive)) {
        cardName.chop(3); // Remove the "*F*" from the card name
    }

    // Attempt to match the hyphen-separated format (PLST-2094)
    match = reHyphenFormat.match(cardName);
    if (match.hasMatch()) {
        parsed.setCode = match.captured(2).toUpper();
        parsed.collectorNumber = match.captured(3);
        cardName = cardName.left(match.capturedStart()).trimmed();
    } else {
        // Attempt to match the regular format (PLST) 2094
        match = reRegularFormat.match(cardName);
        if (match.hasMatch()) {
            parsed.setCode = match.captured(1).toUpper();
            parsed.collectorNumber = match.captured(2);
            cardName = cardName.left(match.capturedStart()).trimmed();
        }
    }

    // check if a specific amount is mentioned
    if (!hasTabQuantity) {
        match = reMultiplier.match(cardName);
        if (match.hasMatch()) {
            parsed.amount = match.captured(1).toInt();
            cardName = match.captured(2);
        }
    }

    parsed.name = cardName.trimmed();
    return parsed;
}

/**
 * @brief Parses a list that is split by section headers, one of them "Commander".
 */
bool parseSections(const QStringList &lines,
                   const std::function<QString(const QString &)> &cardNameNormalizer,
                   DeckList::Metadata &metadata,
                   DecklistNodeTree &tree)
{
    static const QRegularExpression reCardLine(R"(^\s*[\w\[\(\{].*$)", QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression reArenaName(R"(^\s*name\s+(.+)$)", QRegularExpression::CaseInsensitiveOption);

    // Lines before the first header that are not cards may hold the deck's name.
    Section section = Section::Main;
    bool seenHeader = false;
    QList<CardRef> commanders;

    for (const QString &line : lines) {
        const Section header = sectionHeader(line);
        if (header != Section::None) {
            section = header;
            seenHeader = true;
            continue;
        }
        if (!reCardLine.match(line).hasMatch()) {
            continue;
        }
        if (section == Section::Skip) {
            const auto nameMatch = reArenaName.match(line);
            if (nameMatch.hasMatch() && metadata.name.isEmpty()) {
                metadata.name = nameMatch.captured(1).trimmed();
            }
            continue;
        }

        const ParsedLine parsed = parseCardLine(line);
        if (parsed.name.isEmpty() || parsed.amount <= 0) {
            continue;
        }
        if (!seenHeader && !parsed.sideboardMark && !QChar(line.trimmed().front()).isDigit()) {
            // A title line above the first header, such as the deck's name.
            if (metadata.name.isEmpty()) {
                metadata.name = line.trimmed();
            }
            continue;
        }

        const QString name = cardNameNormalizer(parsed.name);
        const bool sideboard = section == Section::Side || parsed.sideboardMark;
        PrintingRef printing{.setCode = parsed.setCode, .collectorNumber = parsed.collectorNumber};
        tree.addCard(name, parsed.amount, sideboard ? DECK_ZONE_SIDE : DECK_ZONE_MAIN, -1, printing);

        if (section == Section::Commander && !sideboard) {
            const CardRef commander{name, QString()};
            if (!commanders.contains(commander)) {
                commanders.append(commander);
            }
        }
    }

    metadata.commanders = commanders;
    return true;
}
} // namespace

bool parse(QTextStream &in,
           const std::function<QString(const QString &)> &cardNameNormalizer,
           DeckList::Metadata &metadata,
           DecklistNodeTree &tree)
{
    tree.clear();

    // A list with a "Commander" header (Moxfield, Archidekt and MTG Arena exports) is read
    // section by section: its commander joins the main deck and is marked as the commander.
    const QString text = in.readAll();
    {
        const auto lines = text.split('\n');
        const bool hasCommanderSection = std::any_of(lines.cbegin(), lines.cend(), [](const QString &line) {
            return sectionHeader(line) == Section::Commander;
        });
        if (hasCommanderSection) {
            return parseSections(lines, cardNameNormalizer, metadata, tree);
        }
    }

    static const QRegularExpression reCardLine(R"(^\s*[\w\[\(\{].*$)", QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression reEmpty("^\\s*$");
    static const QRegularExpression reComment(R"([\w\[\(\{].*$)", QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression reSBMark("^\\s*sb:\\s*(.+)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reSBComment("^sideboard\\b.*$", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reDeckComment("^((main)?deck(list)?|mainboard)\\b",
                                                  QRegularExpression::CaseInsensitiveOption);

    auto inputs = text.trimmed().split('\n');
    auto max_line = inputs.size();

    // Start at the first empty line before the first card line
    auto deckStart = inputs.indexOf(reCardLine);
    if (deckStart == -1) {
        if (inputs.indexOf(reComment) == -1) {
            return false; // Input is empty
        }
        deckStart = max_line;
    } else {
        deckStart = inputs.lastIndexOf(reEmpty, deckStart);
        if (deckStart == -1) {
            deckStart = 0;
        }
    }

    // find sideboard position, if marks are used this won't be needed
    int sBStart = -1;
    if (inputs.indexOf(reSBMark, deckStart) == -1) {
        sBStart = inputs.indexOf(reSBComment, deckStart);
        if (sBStart == -1) {
            sBStart = inputs.indexOf(reEmpty, deckStart + 1);
            if (sBStart == -1) {
                sBStart = max_line;
            }
            auto nextCard = inputs.indexOf(reCardLine, sBStart + 1);
            if (inputs.indexOf(reEmpty, nextCard + 1) != -1) {
                sBStart = max_line;
            }
        }
    }

    int index = 0;
    QRegularExpressionMatch match;

    // Parse name and comments
    while (index < deckStart) {
        const auto &current = inputs.at(index++);
        if (!current.contains(reEmpty)) {
            match = reComment.match(current);
            metadata.name = match.captured();
            break;
        }
    }
    while (index < deckStart) {
        const auto &current = inputs.at(index++);
        if (!current.contains(reEmpty)) {
            match = reComment.match(current);
            metadata.comments += match.captured() + '\n';
        }
    }
    metadata.comments.chop(1);

    // Discard empty lines
    while (index < max_line && inputs.at(index).contains(reEmpty)) {
        ++index;
    }

    // Discard line if it starts with deck or mainboard, all cards until the sideboard starts are in the mainboard
    if (inputs.at(index).contains(reDeckComment)) {
        ++index;
    }

    // Parse decklist
    for (; index < max_line; ++index) {
        // check if line is a card
        match = reCardLine.match(inputs.at(index));
        if (!match.hasMatch()) {
            continue;
        }

        const ParsedLine parsed = parseCardLine(match.captured());
        bool sideboard = false;

        // Sideboard detection
        if (sBStart < 0) {
            sideboard = parsed.sideboardMark;
        } else {
            if (index == sBStart) {
                continue;
            }
            sideboard = index > sBStart;
        }

        // Determine the zone (mainboard/sideboard)
        QString zoneName = sideboard ? DECK_ZONE_SIDE : DECK_ZONE_MAIN;

        // make new entry in decklist
        PrintingRef printing{.setCode = parsed.setCode, .collectorNumber = parsed.collectorNumber};
        tree.addCard(cardNameNormalizer(parsed.name), parsed.amount, zoneName, -1, printing);
    }

    return true;
}

} // namespace DeckListPlainText