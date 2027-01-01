#include "dlg_cube_stats.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSet>
#include <QSpinBox>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <libcockatrice/card/database/card_database_manager.h>
#include <libcockatrice/card/database/card_database_querier.h>
#include <libcockatrice/network/client/abstract/abstract_client.h>
#include <libcockatrice/network/server/remote/game/draft/draft_card_lists.h>
#include <libcockatrice/protocol/pb/command_cube.pb.h>
#include <libcockatrice/protocol/pb/response.pb.h>
#include <libcockatrice/protocol/pb/response_cube.pb.h>
#include <libcockatrice/protocol/pb/session_commands.pb.h>
#include <libcockatrice/protocol/pending_command.h>

namespace
{
CubeAnalytics::CardFacts factsFor(const DraftCardData &card)
{
    CubeAnalytics::CardFacts facts;
    facts.name = card.name;
    facts.commander = card.commander;
    facts.typeLine = card.typeLine;
    const CardInfoPtr info = CardDatabaseManager::query()->getCardInfo(card.name);
    if (!info) {
        facts.known = !card.typeLine.isEmpty() && card.typeLine.contains("Land", Qt::CaseInsensitive);
        return facts;
    }
    facts.colors = info->getColors();
    facts.manaValue = qRound(info->getCmc().toDouble());
    facts.typeLine = info->getCardType();
    facts.text = info->getText();
    return facts;
}

QString groupLabel(const QString &group)
{
    static const QMap<QString, QString> names = {{"W", QObject::tr("White")},
                                                 {"U", QObject::tr("Blue")},
                                                 {"B", QObject::tr("Black")},
                                                 {"R", QObject::tr("Red")},
                                                 {"G", QObject::tr("Green")}};
    if (names.contains(group)) {
        return names.value(group);
    }
    if (group == "3+") {
        return QObject::tr("Three or more colors");
    }
    if (group.size() == 2 && group == CubeAnalytics::normaliseColors(group)) {
        return QString("%1 (%2)").arg(CubeAnalytics::pairName(group), group);
    }
    return group;
}

QTreeWidget *makeTree(const QStringList &headers)
{
    auto *tree = new QTreeWidget;
    tree->setHeaderLabels(headers);
    tree->setRootIsDecorated(false);
    tree->setUniformRowHeights(true);
    tree->setSelectionMode(QAbstractItemView::NoSelection);
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    return tree;
}

QWidget *withNote(QWidget *body, const QString &note)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *label = new QLabel(note);
    label->setWordWrap(true);
    layout->addWidget(label);
    layout->addWidget(body, 1);
    return page;
}
} // namespace

DlgCubeStats::DlgCubeStats(AbstractClient *_client, const ServerInfo_Cube &_cube, QWidget *parent)
    : QDialog(parent), client(_client), cube(_cube)
{
    setWindowTitle(tr("Charts for %1").arg(QString::fromStdString(cube.name())));
    list = DraftCardLists::parseCubeText(QString::fromStdString(cube.cube_list()));
    for (const auto &card : list.main) {
        facts.append(factsFor(card));
    }
    for (const auto &card : list.commanders) {
        auto commander = card;
        commander.commander = true;
        facts.append(factsFor(commander));
    }

    auto *tabs = new QTabWidget;
    tabs->addTab(buildBalanceTab(), tr("Color balance"));
    tabs->addTab(buildCurveTab(), tr("Curve by color"));
    tabs->addTab(buildRolesTab(), tr("Removal, fixing, ramp"));
    tabs->addTab(buildSamplePackTab(), tr("Sample packs"));
    tabs->addTab(buildPickHistoryTab(), tr("Pick history"));

    auto *closeBox = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(closeBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(tabs);
    layout->addWidget(closeBox);
    resize(760, 520);

    requestPickHistory();
}

QWidget *DlgCubeStats::buildBalanceTab()
{
    const auto rows = CubeAnalytics::colorBalance(facts);
    int total = 0;
    int largest = 1;
    for (const auto &row : rows) {
        total += row.count;
        largest = qMax(largest, row.count);
    }
    auto *tree = makeTree({tr("Colors"), tr("Cards"), tr("Share"), QString()});
    for (const auto &row : rows) {
        auto *item = new QTreeWidgetItem(tree);
        item->setText(0, groupLabel(row.slot));
        item->setText(1, QString::number(row.count));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setText(2, total > 0 ? QString("%1%").arg(100.0 * row.count / total, 0, 'f', 1) : QString());
        item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        auto *bar = new QProgressBar;
        bar->setRange(0, largest);
        bar->setValue(row.count);
        bar->setTextVisible(false);
        bar->setMaximumHeight(12);
        tree->setItemWidget(item, 3, bar);
    }
    tree->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    QString note = tr("%n card(s) outside the command zone, by color identity of the card itself.", "", total);
    if (!list.commanders.isEmpty()) {
        note += " " + tr("The %n commander(s) are left out.", "", list.commanders.size());
    }
    note += " " + tr("Unknown means the card database has no card by that name.");
    return withNote(tree, note);
}

QWidget *DlgCubeStats::buildCurveTab()
{
    const auto curves = CubeAnalytics::curveByColor(facts);
    QStringList headers = {tr("Colors")};
    for (int mv = 0; mv < CubeAnalytics::CurveTop; ++mv) {
        headers << QString::number(mv);
    }
    headers << QString("%1+").arg(CubeAnalytics::CurveTop) << tr("Total") << tr("Average");
    auto *tree = makeTree(headers);
    QStringList order = CubeAnalytics::Colors;
    order << CubeAnalytics::Multicolor << CubeAnalytics::Colorless;
    QList<int> all(CubeAnalytics::CurveTop + 1, 0);
    auto addRow = [tree](const QString &label, const QList<int> &curve, bool bold) {
        auto *item = new QTreeWidgetItem(tree);
        item->setText(0, label);
        int total = 0;
        int weighted = 0;
        for (int i = 0; i < curve.size(); ++i) {
            item->setText(i + 1, curve[i] ? QString::number(curve[i]) : QString("·"));
            item->setTextAlignment(i + 1, Qt::AlignCenter);
            total += curve[i];
            weighted += curve[i] * i;
        }
        item->setText(curve.size() + 1, QString::number(total));
        item->setText(curve.size() + 2, total ? QString::number(double(weighted) / total, 'f', 2) : QString());
        if (bold) {
            QFont font = item->font(0);
            font.setBold(true);
            for (int c = 0; c < curve.size() + 3; ++c) {
                item->setFont(c, font);
            }
        }
    };
    for (const QString &group : order) {
        if (!curves.contains(group)) {
            continue;
        }
        const auto &curve = curves.value(group);
        for (int i = 0; i < curve.size(); ++i) {
            all[i] += curve[i];
        }
        addRow(groupLabel(group), curve, false);
    }
    addRow(tr("All spells"), all, true);
    return withNote(tree,
                    tr("Nonland cards by mana value. The average counts %1+ as %1.").arg(CubeAnalytics::CurveTop));
}

QWidget *DlgCubeStats::buildRolesTab()
{
    const auto rows = CubeAnalytics::roleCounts(facts);
    auto *tree = makeTree({tr("Colors"), tr("Removal"), tr("Fixing"), tr("Ramp")});
    CubeAnalytics::RoleRow total;
    for (const auto &row : rows) {
        auto *item = new QTreeWidgetItem(tree);
        item->setText(0, groupLabel(row.group));
        item->setText(1, QString::number(row.removal));
        item->setText(2, QString::number(row.fixing));
        item->setText(3, QString::number(row.ramp));
        for (int c = 1; c < 4; ++c) {
            item->setTextAlignment(c, Qt::AlignCenter);
        }
        total.removal += row.removal;
        total.fixing += row.fixing;
        total.ramp += row.ramp;
    }
    auto *item = new QTreeWidgetItem(tree);
    item->setText(0, tr("Whole cube"));
    item->setText(1, QString::number(total.removal));
    item->setText(2, QString::number(total.fixing));
    item->setText(3, QString::number(total.ramp));
    QFont font = item->font(0);
    font.setBold(true);
    for (int c = 0; c < 4; ++c) {
        item->setFont(c, font);
        if (c > 0) {
            item->setTextAlignment(c, Qt::AlignCenter);
        }
    }
    return withNote(tree, tr("Read from each card's rules text, so these are rough counts. Removal covers kill, "
                             "exile, damage, shrink, bounce, fight, edicts and counterspells. Fixing is lands and "
                             "spells that make two or more colors, fetch lands or make Treasure. Ramp is nonland "
                             "cards that add mana or put lands onto the battlefield."));
}

QWidget *DlgCubeStats::buildSamplePackTab()
{
    auto *page = new QWidget;
    packSizeSpin = new QSpinBox;
    packSizeSpin->setRange(1, 30);
    packSizeSpin->setValue(cube.format() == ServerInfo_DraftSettings::COMMANDER_CUBE ? 20 : 15);
    auto *dealButton = new QPushButton(tr("Deal a pack"));
    connect(dealButton, &QPushButton::clicked, this, &DlgCubeStats::dealSamplePack);

    auto *controls = new QHBoxLayout;
    controls->addWidget(new QLabel(tr("Cards in a pack:")));
    controls->addWidget(packSizeSpin);
    controls->addWidget(dealButton);
    controls->addStretch();

    samplePack = new QListWidget;
    sampleCommanders = new QListWidget;
    sampleCommanders->setMaximumHeight(110);

    auto *layout = new QVBoxLayout(page);
    layout->addLayout(controls);
    layout->addWidget(samplePack, 1);
    if (!list.commanders.isEmpty()) {
        layout->addWidget(new QLabel(tr("Commanders dealt with it:")));
        layout->addWidget(sampleCommanders);
    } else {
        sampleCommanders->hide();
    }
    dealSamplePack();
    return page;
}

void DlgCubeStats::dealSamplePack()
{
    auto deal = [](const QList<DraftCardData> &cards, int count) {
        QList<int> order;
        for (int i = 0; i < cards.size(); ++i) {
            order.append(i);
        }
        for (int i = static_cast<int>(order.size()) - 1; i > 0; --i) {
            order.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
        }
        QList<DraftCardData> pack;
        for (int i = 0; i < qMin(count, static_cast<int>(order.size())); ++i) {
            pack.append(cards[order[i]]);
        }
        return pack;
    };
    samplePack->clear();
    for (const auto &card : deal(list.main, packSizeSpin->value())) {
        QString label = card.name;
        const auto fact = factsFor(card);
        const QString group = CubeAnalytics::colorGroup(fact);
        if (group != CubeAnalytics::Unknown) {
            label += QString("  —  %1").arg(groupLabel(group));
            if (!CubeAnalytics::isLand(fact)) {
                label += QString(", %1").arg(fact.manaValue);
            }
        }
        samplePack->addItem(label);
    }
    sampleCommanders->clear();
    // Commander cubes deal two commanders with each pack, as the draft does.
    for (const auto &card : deal(list.commanders, 2)) {
        sampleCommanders->addItem(card.name);
    }
}

QWidget *DlgCubeStats::buildPickHistoryTab()
{
    pickLabel = new QLabel(tr("Asking the server for this cube's pick history..."));
    pickLabel->setWordWrap(true);
    pickTree = makeTree(
        {tr("Card"), tr("Average pick"), tr("Chosen"), tr("Opened"), tr("First picks"), tr("Taken at random")});
    pickTree->setSortingEnabled(false);
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->addWidget(pickLabel);
    layout->addWidget(pickTree, 1);
    return page;
}

void DlgCubeStats::requestPickHistory()
{
    if (!client || cube.id() == 0) {
        pickLabel->setText(tr("Pick history is kept only for cubes saved on the server."));
        return;
    }
    Command_CubePickStats cmd;
    cmd.set_cube_id(cube.id());
    PendingCommand *pend = client->prepareSessionCommand(cmd);
    QPointer<DlgCubeStats> guard(this);
    connect(pend, &PendingCommand::finished, this,
            [this, guard](const Response &response, const CommandContainer &, const QVariant &) {
                if (guard.isNull()) {
                    return;
                }
                if (response.response_code() != Response::RespOk) {
                    pickLabel->setText(tr("The server didn't send the pick history (error %1). It may be an older "
                                          "server that doesn't keep one.")
                                           .arg(response.response_code()));
                    return;
                }
                const auto &answer = response.GetExtension(Response_CubePickStats::ext);
                QList<DraftEngine::CardPickStat> stats;
                for (const auto &card : answer.cards()) {
                    stats.append({QString::fromStdString(card.name()), static_cast<int>(card.dealt()),
                                  static_cast<int>(card.picked()), static_cast<int>(card.pick_sum()),
                                  static_cast<int>(card.first_picks()), static_cast<int>(card.random_picks())});
                }
                QStringList names;
                for (const auto &card : list.main) {
                    names.append(card.name);
                }
                for (const auto &card : list.commanders) {
                    names.append(card.name);
                }
                const auto history = CubeAnalytics::pickHistory(names, static_cast<int>(answer.drafts()), stats);
                if (history.drafts == 0) {
                    pickLabel->setText(tr("Nobody has finished a draft of this cube on the server yet. Its pick "
                                          "history starts with the first one."));
                    return;
                }
                QString text =
                    tr("From %n finished draft(s) on this server. Earliest picks first.", "", history.drafts);
                if (!history.neverChosen.isEmpty()) {
                    text += " " +
                            tr("%n card(s) were opened but never chosen by a player.", "", history.neverChosen.size());
                }
                if (!history.notOpened.isEmpty()) {
                    text += " " + tr("%n card(s) haven't been opened yet, often because they were added after "
                                     "the last draft: %1.",
                                     "", history.notOpened.size())
                                      .arg(history.notOpened.mid(0, 12).join(", ") +
                                           (history.notOpened.size() > 12 ? ", ..." : ""));
                }
                pickLabel->setText(text);
                pickTree->clear();
                for (const auto &row : history.rows) {
                    auto *item = new QTreeWidgetItem(pickTree);
                    item->setText(0, row.name);
                    item->setText(1, row.picked ? QString::number(row.averagePick, 'f', 1) : tr("never chosen"));
                    item->setText(2, QString::number(row.picked));
                    item->setText(3, QString::number(row.dealt));
                    item->setText(4, QString::number(row.firstPicks));
                    item->setText(5, QString::number(row.randomPicks));
                    for (int c = 1; c < 6; ++c) {
                        item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
                    }
                }
            });
    client->sendCommand(pend);
}
