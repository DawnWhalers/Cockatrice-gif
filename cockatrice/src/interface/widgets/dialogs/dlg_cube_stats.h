/**
 * @file dlg_cube_stats.h
 * @ingroup Dialogs
 * @brief Charts of one saved cube.
 */

#ifndef DLG_CUBE_STATS_H
#define DLG_CUBE_STATS_H

#include <QDialog>
#include <libcockatrice/network/server/remote/game/draft/cube_analytics.h>
#include <libcockatrice/network/server/remote/game/draft/draft_types.h>
#include <libcockatrice/protocol/pb/serverinfo_draft.pb.h>

class AbstractClient;
class QLabel;
class QListWidget;
class QSpinBox;
class QTreeWidget;

/**
 * @brief Color balance, curve by color, removal/fixing/ramp counts, sample packs
 * and pick history for one cube.
 *
 * The first four read the card database; pick history comes from the server,
 * which keeps it for saved cubes drafted on it.
 */
class DlgCubeStats : public QDialog
{
    Q_OBJECT
public:
    DlgCubeStats(AbstractClient *client, const ServerInfo_Cube &cube, QWidget *parent = nullptr);

private slots:
    void dealSamplePack();

private:
    AbstractClient *client;
    ServerInfo_Cube cube;
    DraftCubeList list;
    QList<CubeAnalytics::CardFacts> facts;

    QSpinBox *packSizeSpin = nullptr;
    QListWidget *samplePack = nullptr;
    QListWidget *sampleCommanders = nullptr;
    QTreeWidget *pickTree = nullptr;
    QLabel *pickLabel = nullptr;

    QWidget *buildBalanceTab();
    QWidget *buildCurveTab();
    QWidget *buildRolesTab();
    QWidget *buildSamplePackTab();
    QWidget *buildPickHistoryTab();
    void requestPickHistory();
};

#endif
