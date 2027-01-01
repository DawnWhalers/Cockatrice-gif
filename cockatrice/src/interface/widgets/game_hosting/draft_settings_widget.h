/**
 * @file draft_settings_widget.h
 * @ingroup RoomWidgets
 */

#ifndef DRAFT_SETTINGS_WIDGET_H
#define DRAFT_SETTINGS_WIDGET_H

#include <QGroupBox>
#include <libcockatrice/protocol/pb/serverinfo_draft.pb.h>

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
 * The host picks a cube (from CubeCobra or a pasted list) or a set for each
 * pack, the pack sizes, an optional pick clock and the deck rules. The server
 * checks every value again, so these limits only keep the form honest.
 */
class DraftSettingsWidget : public QGroupBox
{
    Q_OBJECT
public:
    explicit DraftSettingsWidget(QWidget *parent = nullptr);

    /** @brief Whether the host asked for a draft table. */
    [[nodiscard]] bool isDraftEnabled() const;
    void setDraftEnabled(bool enabled);

    [[nodiscard]] ServerInfo_DraftSettings settings() const;
    void setSettings(const ServerInfo_DraftSettings &settings);

    /** @brief Why the settings cannot be used yet, or empty when they can. */
    [[nodiscard]] QString problem() const;

    void setReadOnly(bool readOnly);

signals:
    void draftEnabledChanged(bool enabled);

private slots:
    void formatChanged(int index);
    void cubeSourceChanged(int index);
    void loadCubeFile();
    void updateEnabled();

private:
    bool readOnly = false;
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
    QWidget *body;

    [[nodiscard]] bool isSetDraft() const;
};

#endif // DRAFT_SETTINGS_WIDGET_H
