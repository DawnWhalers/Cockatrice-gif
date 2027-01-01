#ifndef DRAFT_CARD_LISTS_H
#define DRAFT_CARD_LISTS_H

#include "draft_types.h"

#include <QByteArray>
#include <QString>

/**
 * @brief Readers for the card lists a draft is dealt from.
 *
 * All of them are pure functions, so they can be tested with stored samples.
 */
namespace DraftCardLists
{
/** @brief Longest pasted cube list read, in lines; the rest is ignored. */
constexpr int MaxCubeLines = 3000;
/** @brief Most copies of one line that a count may ask for. */
constexpr int MaxCopiesPerLine = 100;

/**
 * @brief Reads a pasted cube list.
 *
 * One card per line, "[count[x]] Name [(SET) [number]]". Empty lines and lines
 * starting with "//" or "#" are skipped. "[Commanders]", "Commanders:" or
 * "Commander" on a line of its own starts the commander section; any other
 * bracketed name such as "[Main]" goes back to the main section.
 */
DraftCubeList parseCubeText(const QString &text);

/**
 * @brief Reads CubeCobra's cube JSON (the cubeJSON API).
 *
 * Cards come from cards.mainboard. A card whose tags include "commander" or
 * "commanders", or that sits in a board whose name contains "commander", goes
 * to the commander list.
 * @param error set to a message when the JSON is not a cube
 */
DraftCubeList parseCubeCobraJson(const QByteArray &json, QString *error);

/**
 * @brief Writes a cube as pasted-list text that parseCubeText reads back:
 * one "1 Name (SET) number" line per card, then a [Commanders] section.
 */
QString cubeListToText(const DraftCubeList &cube);

/** @brief One page of a Scryfall card search. */
struct ScryfallPage
{
    QList<DraftCardData> cards;
    QString nextPage; ///< empty on the last page
};

/**
 * @brief Reads one page of a Scryfall /cards/search answer.
 * @param error set to a message when the JSON is not a search result
 */
ScryfallPage parseScryfallSearch(const QByteArray &json, QString *error);

/** @brief Normalises a CubeCobra id or a cube link to the bare id; empty when it is not one. */
QString cubeCobraIdFromInput(const QString &input);

/** @brief Normalises a set code ("dsk", " DSK ") to lower case; empty when it is not one. */
QString normaliseSetCode(const QString &code);
} // namespace DraftCardLists

#endif
