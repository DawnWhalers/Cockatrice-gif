/**
 * @file draft_settings_widget.h
 * @ingroup RoomWidgets
 */

#ifndef DRAFT_SETTINGS_WIDGET_H
#define DRAFT_SETTINGS_WIDGET_H

#include <QGroupBox>
#include <libcockatrice/protocol/pb/serverinfo_draft.pb.h>

class AbstractClient;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;

/**
 * @brief The draft part of the create-game form.
 *
 * Shown when the host picks a draft game type; the game type fixes the format.
 * The host picks a cube (saved on the server, from CubeCobra or a pasted list)
 * or a set for each pack, the pack sizes, an optional pick clock and the deck
 * rules. The server checks every value again, so these limits only keep the
 * form honest.
 */
class DraftSettingsWidget : public QGroupBox
{
    Q_OBJECT
public:
    explicit DraftSettingsWidget(QWidget *parent = nullptr);

    /** @brief Fixes the format to the draft game type's, resetting the pack values when it changes. */
    void setLockedFormat(int format);
    /** @brief Lets the host pick and manage cubes saved on the server. */
    void setClient(AbstractClient *client);

    [[nodiscard]] ServerInfo_DraftSettings settings() const;
    void setSettings(const ServerInfo_DraftSettings &settings);

    /** @brief Why the settings cannot be used yet, or empty when they can. */
    [[nodiscard]] QString problem() const;

    void setReadOnly(bool readOnly);

private slots:
    void formatChanged(int index);
    void cubeSourceChanged(int index);
    void loadCubeFile();
    void updateEnabled();
    void requestSavedCubes();
    void manageCubes();

private:
    bool readOnly = false;
    bool formatLocked = false;
    AbstractClient *client = nullptr;
    /** Saved cube to select once the list arrives. */
    quint32 pendingCubeId = 0;
    QComboBox *savedCubeCombo;
    QPushButton *manageCubesButton;
    QWidget *savedPage;
    QComboBox *formatCombo;
    QComboBox *cubeSourceCombo;
    QStackedWidget *cubeSourceStack;
    QLineEdit *cubeCobraEdit;
    QPlainTextEdit *cubeListEdit;
    QPushButton *loadCubeFileButton;
    QLineEdit *cubeNameEdit;
    QLineEdit *setCodesEdit;
    QLabel *cubeSourceLabel;
    QLabel *cubeNameLabel;
    QLabel *setCodesLabel;
    QSpinBox *packCountEdit;
    QSpinBox *packSizeEdit;
    QSpinBox *picksPerTurnEdit;
    QCheckBox *commanderPackCheckBox;
    QSpinBox *commanderPackSizeEdit;
    QSpinBox *commanderPicksEdit;
    QSpinBox *pickTimerEdit;
    QCheckBox *shrinkingTimerCheckBox;
    QSpinBox *deckMinimumEdit;
    QCheckBox *singletonCheckBox;

    [[nodiscard]] bool isSetDraft() const;
};

#endif // DRAFT_SETTINGS_WIDGET_H
