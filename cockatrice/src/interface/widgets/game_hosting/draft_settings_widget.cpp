#include "draft_settings_widget.h"

#include "../dialogs/dlg_cubes.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <libcockatrice/network/client/abstract/abstract_client.h>
#include <libcockatrice/protocol/pb/command_cube.pb.h>
#include <libcockatrice/protocol/pb/response.pb.h>
#include <libcockatrice/protocol/pb/response_cube.pb.h>
#include <libcockatrice/protocol/pb/session_commands.pb.h>
#include <libcockatrice/protocol/pending_command.h>

namespace
{
// Same limits as the server's Server_DraftController.
constexpr int MaxCubeListBytes = 256 * 1024;

enum FormatIndex
{
    RegularCube = 0,
    CommanderCube = 1,
    SetDraft = 2,
    CommanderDraft = 3,
};

enum CubeSourceIndex
{
    FromSaved = 0,
    FromCubeCobra = 1,
    FromList = 2,
};

QStringList setCodesFrom(const QString &text)
{
    QStringList codes;
    for (const QString &part : text.split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts)) {
        codes.append(part.trimmed().toLower());
    }
    return codes;
}
} // namespace

DraftSettingsWidget::DraftSettingsWidget(QWidget *parent) : QGroupBox(parent)
{
    setObjectName("draftSettings");
    setTitle(tr("Draft"));

    formatCombo = new QComboBox;
    formatCombo->addItem(tr("Cube"));
    formatCombo->addItem(tr("Commander cube"));
    formatCombo->addItem(tr("Set draft (boosters)"));
    formatCombo->addItem(tr("Commander draft (boosters)"));

    cubeSourceCombo = new QComboBox;
    cubeSourceCombo->addItem(tr("A cube saved on this server"));
    cubeSourceCombo->addItem(tr("From CubeCobra"));
    cubeSourceCombo->addItem(tr("From a card list"));

    savedCubeCombo = new QComboBox;
    savedCubeCombo->setMinimumContentsLength(30);
    savedCubeCombo->setPlaceholderText(tr("No saved cubes yet"));
    manageCubesButton = new QPushButton(tr("Manage cubes..."));
    connect(manageCubesButton, &QPushButton::clicked, this, &DraftSettingsWidget::manageCubes);
    savedPage = new QWidget;
    auto *savedLayout = new QHBoxLayout(savedPage);
    savedLayout->setContentsMargins(0, 0, 0, 0);
    savedLayout->addWidget(savedCubeCombo, 1);
    savedLayout->addWidget(manageCubesButton);

    cubeCobraEdit = new QLineEdit;
    cubeCobraEdit->setPlaceholderText(tr("Cube id or link, like cubecobra.com/cube/overview/..."));
    cubeCobraEdit->setMaxLength(200);

    cubeListEdit = new QPlainTextEdit;
    cubeListEdit->setPlaceholderText(tr("One card per line, like \"1 Sol Ring\".\n"
                                        "Put commanders under a line that says [Commanders]."));
    cubeListEdit->setMinimumHeight(90);
    loadCubeFileButton = new QPushButton(tr("Load from file..."));
    connect(loadCubeFileButton, &QPushButton::clicked, this, &DraftSettingsWidget::loadCubeFile);
    auto *listPage = new QWidget;
    auto *listLayout = new QVBoxLayout(listPage);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->addWidget(cubeListEdit);
    listLayout->addWidget(loadCubeFileButton, 0, Qt::AlignLeft);

    cubeSourceStack = new QStackedWidget;
    cubeSourceStack->addWidget(savedPage);
    cubeSourceStack->addWidget(cubeCobraEdit);
    cubeSourceStack->addWidget(listPage);
    connect(cubeSourceCombo, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &DraftSettingsWidget::cubeSourceChanged);

    cubeNameEdit = new QLineEdit;
    cubeNameEdit->setMaxLength(100);
    cubeNameEdit->setPlaceholderText(tr("Shown to the table"));

    setCodesEdit = new QLineEdit;
    setCodesEdit->setPlaceholderText(tr("Set code for each pack, like DSK, DSK, BLB"));
    setCodesEdit->setMaxLength(100);

    packCountEdit = new QSpinBox;
    packCountEdit->setRange(1, 5);
    packCountEdit->setValue(3);
    packSizeEdit = new QSpinBox;
    packSizeEdit->setRange(5, 20);
    packSizeEdit->setValue(15);
    picksPerTurnEdit = new QSpinBox;
    picksPerTurnEdit->setRange(1, 3);
    picksPerTurnEdit->setValue(1);

    commanderPackCheckBox = new QCheckBox(tr("Open a commander pack first"));
    commanderPackSizeEdit = new QSpinBox;
    commanderPackSizeEdit->setRange(2, 10);
    commanderPackSizeEdit->setValue(5);
    commanderPicksEdit = new QSpinBox;
    commanderPicksEdit->setRange(1, 10);
    commanderPicksEdit->setValue(2);
    connect(commanderPackCheckBox, &QCheckBox::toggled, this, &DraftSettingsWidget::updateEnabled);
    auto *commanderRow = new QHBoxLayout;
    commanderRow->addWidget(commanderPackCheckBox);
    commanderRow->addWidget(new QLabel(tr("cards:")));
    commanderRow->addWidget(commanderPackSizeEdit);
    commanderRow->addWidget(new QLabel(tr("picks:")));
    commanderRow->addWidget(commanderPicksEdit);
    commanderRow->addStretch();

    pickTimerEdit = new QSpinBox;
    pickTimerEdit->setRange(0, 600);
    pickTimerEdit->setSingleStep(5);
    pickTimerEdit->setSpecialValueText(tr("Off"));
    pickTimerEdit->setSuffix(tr(" seconds"));
    pickTimerEdit->setToolTip(tr("When the time runs out, the server picks a random card from the pack."));
    connect(pickTimerEdit, qOverload<int>(&QSpinBox::valueChanged), this, &DraftSettingsWidget::updateEnabled);
    shrinkingTimerCheckBox = new QCheckBox(tr("Less time as packs get smaller"));
    auto *timerRow = new QHBoxLayout;
    timerRow->addWidget(pickTimerEdit);
    timerRow->addWidget(shrinkingTimerCheckBox);
    timerRow->addStretch();

    deckMinimumEdit = new QSpinBox;
    deckMinimumEdit->setRange(20, 100);
    deckMinimumEdit->setValue(40);
    singletonCheckBox = new QCheckBox(tr("One copy of each card (basic lands aside)"));

    cubeSourceLabel = new QLabel(tr("Cube:"));
    cubeNameLabel = new QLabel(tr("Cube name:"));
    setCodesLabel = new QLabel(tr("Sets:"));

    auto *form = new QFormLayout;
    form->addRow(tr("Format:"), formatCombo);
    form->addRow(cubeSourceLabel, cubeSourceCombo);
    form->addRow(QString(), cubeSourceStack);
    form->addRow(cubeNameLabel, cubeNameEdit);
    form->addRow(setCodesLabel, setCodesEdit);
    auto *packRow = new QHBoxLayout;
    packRow->addWidget(packCountEdit);
    packRow->addWidget(new QLabel(tr("packs of")));
    packRow->addWidget(packSizeEdit);
    packRow->addWidget(new QLabel(tr("cards,")));
    packRow->addWidget(picksPerTurnEdit);
    packRow->addWidget(new QLabel(tr("pick(s) per turn")));
    packRow->addStretch();
    form->addRow(tr("Packs:"), packRow);
    form->addRow(QString(), commanderRow);
    form->addRow(tr("Pick timer:"), timerRow);
    form->addRow(tr("Smallest deck:"), deckMinimumEdit);
    form->addRow(QString(), singletonCheckBox);

    setLayout(form);

    connect(formatCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &DraftSettingsWidget::formatChanged);
    // Until a client is set there is no server to keep cubes on.
    cubeSourceCombo->setCurrentIndex(FromCubeCobra);
    formatChanged(RegularCube);
}

bool DraftSettingsWidget::isSetDraft() const
{
    return formatCombo->currentIndex() == SetDraft || formatCombo->currentIndex() == CommanderDraft;
}

void DraftSettingsWidget::formatChanged(int index)
{
    // Sensible starting values for each format; the host can change any of them.
    switch (index) {
        case CommanderCube:
            packCountEdit->setValue(3);
            packSizeEdit->setValue(15);
            picksPerTurnEdit->setValue(1);
            commanderPackCheckBox->setChecked(true);
            deckMinimumEdit->setValue(60);
            singletonCheckBox->setChecked(true);
            break;
        case SetDraft:
            packCountEdit->setValue(3);
            packSizeEdit->setValue(14);
            picksPerTurnEdit->setValue(1);
            commanderPackCheckBox->setChecked(false);
            deckMinimumEdit->setValue(40);
            singletonCheckBox->setChecked(false);
            break;
        case CommanderDraft:
            // Wizards' Commander Draft: 3 packs of 20, 2 picks at a time, 60-card singleton decks.
            packCountEdit->setValue(3);
            packSizeEdit->setValue(20);
            picksPerTurnEdit->setValue(2);
            commanderPackCheckBox->setChecked(false);
            deckMinimumEdit->setValue(60);
            singletonCheckBox->setChecked(true);
            break;
        default:
            packCountEdit->setValue(3);
            packSizeEdit->setValue(15);
            picksPerTurnEdit->setValue(1);
            commanderPackCheckBox->setChecked(false);
            deckMinimumEdit->setValue(40);
            singletonCheckBox->setChecked(false);
            break;
    }
    updateEnabled();
}

void DraftSettingsWidget::cubeSourceChanged(int index)
{
    cubeSourceStack->setCurrentIndex(index);
    updateEnabled();
}

void DraftSettingsWidget::setLockedFormat(int format)
{
    int index = RegularCube;
    switch (format) {
        case ServerInfo_DraftSettings::COMMANDER_CUBE:
            index = CommanderCube;
            break;
        case ServerInfo_DraftSettings::SET_DRAFT:
            index = SetDraft;
            break;
        case ServerInfo_DraftSettings::COMMANDER_DRAFT:
            index = CommanderDraft;
            break;
        default:
            break;
    }
    formatLocked = true;
    if (formatCombo->currentIndex() != index) {
        formatCombo->setCurrentIndex(index);
    } else {
        updateEnabled();
    }
}

void DraftSettingsWidget::setClient(AbstractClient *_client)
{
    client = _client;
    if (client != nullptr && cubeSourceCombo->currentIndex() == FromCubeCobra && cubeCobraEdit->text().isEmpty()) {
        cubeSourceCombo->setCurrentIndex(FromSaved);
    }
    requestSavedCubes();
    updateEnabled();
}

void DraftSettingsWidget::requestSavedCubes()
{
    if (client == nullptr) {
        return;
    }
    PendingCommand *pend = client->prepareSessionCommand(Command_CubeList());
    connect(pend, &PendingCommand::finished, this,
            [this](const Response &response, const CommandContainer &, const QVariant &) {
                if (response.response_code() != Response::RespOk) {
                    return;
                }
                const auto &list = response.GetExtension(Response_CubeList::ext);
                const quint32 keep = pendingCubeId != 0 ? pendingCubeId : savedCubeCombo->currentData().toUInt();
                savedCubeCombo->clear();
                for (const ServerInfo_Cube &cube : list.cubes()) {
                    QString label = tr("%1 (%n card(s))", "", static_cast<int>(cube.card_count()))
                                        .arg(QString::fromStdString(cube.name()));
                    if (cube.format() == ServerInfo_DraftSettings::COMMANDER_CUBE) {
                        label += tr(", commander");
                    }
                    if (!cube.mine()) {
                        label += tr(", by %1").arg(QString::fromStdString(cube.owner_name()));
                    }
                    savedCubeCombo->addItem(label, cube.id());
                    savedCubeCombo->setItemData(savedCubeCombo->count() - 1, QString::fromStdString(cube.name()),
                                                Qt::UserRole + 1);
                }
                const int index = savedCubeCombo->findData(keep);
                if (index >= 0) {
                    savedCubeCombo->setCurrentIndex(index);
                    pendingCubeId = 0;
                }
            });
    client->sendCommand(pend);
}

void DraftSettingsWidget::manageCubes()
{
    if (client == nullptr) {
        return;
    }
    auto *dialog = new DlgCubes(client, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::finished, this, &DraftSettingsWidget::requestSavedCubes);
    dialog->show();
}

void DraftSettingsWidget::loadCubeFile()
{
    const QString fileName = QFileDialog::getOpenFileName(this, tr("Load cube list"), QString(),
                                                          tr("Card lists (*.txt *.dec *.cod);;All files (*)"));
    if (fileName.isEmpty()) {
        return;
    }
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray bytes = file.read(MaxCubeListBytes);
    cubeListEdit->setPlainText(QString::fromUtf8(bytes));
    if (cubeNameEdit->text().isEmpty()) {
        cubeNameEdit->setText(QFileInfo(fileName).completeBaseName().left(100));
    }
}

void DraftSettingsWidget::updateEnabled()
{
    const bool setDraft = isSetDraft();
    const bool saved = cubeSourceCombo->currentIndex() == FromSaved;
    cubeSourceLabel->setVisible(!setDraft);
    cubeSourceCombo->setVisible(!setDraft);
    cubeSourceStack->setVisible(!setDraft);
    // A saved cube brings its own name.
    cubeNameLabel->setVisible(!setDraft && !saved);
    cubeNameEdit->setVisible(!setDraft && !saved);
    setCodesLabel->setVisible(setDraft);
    setCodesEdit->setVisible(setDraft);
    commanderPackCheckBox->setVisible(!setDraft);
    commanderPackSizeEdit->setVisible(!setDraft);
    commanderPicksEdit->setVisible(!setDraft);

    const bool editable = !readOnly;
    for (QWidget *widget : std::initializer_list<QWidget *>{
             cubeSourceCombo, savedCubeCombo, cubeCobraEdit, cubeListEdit, loadCubeFileButton, cubeNameEdit,
             setCodesEdit, packCountEdit, packSizeEdit, picksPerTurnEdit, commanderPackCheckBox, pickTimerEdit,
             deckMinimumEdit, singletonCheckBox}) {
        widget->setEnabled(editable);
    }
    formatCombo->setEnabled(editable && !formatLocked);
    manageCubesButton->setEnabled(editable && client != nullptr);
    commanderPackSizeEdit->setEnabled(editable && commanderPackCheckBox->isChecked());
    commanderPicksEdit->setEnabled(editable && commanderPackCheckBox->isChecked());
    shrinkingTimerCheckBox->setEnabled(editable && pickTimerEdit->value() > 0);
}

ServerInfo_DraftSettings DraftSettingsWidget::settings() const
{
    ServerInfo_DraftSettings s;
    const bool setDraft = isSetDraft();
    s.set_mode(setDraft ? ServerInfo_DraftSettings::SETS : ServerInfo_DraftSettings::CUBE);
    switch (formatCombo->currentIndex()) {
        case CommanderCube:
            s.set_format(ServerInfo_DraftSettings::COMMANDER_CUBE);
            break;
        case SetDraft:
            s.set_format(ServerInfo_DraftSettings::SET_DRAFT);
            break;
        case CommanderDraft:
            s.set_format(ServerInfo_DraftSettings::COMMANDER_DRAFT);
            break;
        default:
            s.set_format(ServerInfo_DraftSettings::REGULAR_CUBE);
            break;
    }
    if (setDraft) {
        for (const QString &code : setCodesFrom(setCodesEdit->text())) {
            s.add_set_codes(code.toStdString());
        }
    } else {
        if (cubeSourceCombo->currentIndex() == FromSaved) {
            s.set_cube_id(savedCubeCombo->currentData().toUInt());
            s.set_cube_name(savedCubeCombo->currentData(Qt::UserRole + 1).toString().toStdString());
        } else if (cubeSourceCombo->currentIndex() == FromCubeCobra) {
            s.set_cube_name(cubeNameEdit->text().trimmed().toStdString());
            s.set_cubecobra_id(cubeCobraEdit->text().trimmed().toStdString());
        } else {
            s.set_cube_name(cubeNameEdit->text().trimmed().toStdString());
            s.set_cube_list(cubeListEdit->toPlainText().toUtf8().left(MaxCubeListBytes).toStdString());
        }
        s.set_commander_pack(commanderPackCheckBox->isChecked());
        s.set_commander_pack_size(commanderPackSizeEdit->value());
        s.set_commander_picks(commanderPicksEdit->value());
    }
    s.set_pack_count(packCountEdit->value());
    s.set_pack_size(packSizeEdit->value());
    s.set_picks_per_turn(picksPerTurnEdit->value());
    s.set_pick_timer_seconds(pickTimerEdit->value());
    s.set_shrinking_timer(pickTimerEdit->value() > 0 && shrinkingTimerCheckBox->isChecked());
    s.set_deck_minimum(deckMinimumEdit->value());
    s.set_singleton(singletonCheckBox->isChecked());
    return s;
}

void DraftSettingsWidget::setSettings(const ServerInfo_DraftSettings &s)
{
    const QSignalBlocker blocker(formatCombo);
    switch (s.format()) {
        case ServerInfo_DraftSettings::COMMANDER_CUBE:
            formatCombo->setCurrentIndex(CommanderCube);
            break;
        case ServerInfo_DraftSettings::COMMANDER_DRAFT:
            formatCombo->setCurrentIndex(CommanderDraft);
            break;
        case ServerInfo_DraftSettings::SET_DRAFT:
            formatCombo->setCurrentIndex(SetDraft);
            break;
        default:
            formatCombo->setCurrentIndex(s.mode() == ServerInfo_DraftSettings::SETS ? SetDraft : RegularCube);
            break;
    }
    QStringList codes;
    for (const auto &code : s.set_codes()) {
        codes.append(QString::fromStdString(code).toUpper());
    }
    setCodesEdit->setText(codes.join(", "));
    cubeNameEdit->setText(QString::fromStdString(s.cube_name()));
    if (s.cube_id() != 0) {
        cubeSourceCombo->setCurrentIndex(FromSaved);
        const int index = savedCubeCombo->findData(s.cube_id());
        if (index >= 0) {
            savedCubeCombo->setCurrentIndex(index);
        } else {
            pendingCubeId = s.cube_id();
            if (client == nullptr && savedCubeCombo->count() == 0) {
                // Someone else's table: show the cube by name only.
                savedCubeCombo->addItem(QString::fromStdString(s.cube_name()), s.cube_id());
            }
        }
    } else if (s.has_cubecobra_id() || !s.has_cube_list()) {
        cubeSourceCombo->setCurrentIndex(FromCubeCobra);
        cubeCobraEdit->setText(QString::fromStdString(s.cubecobra_id()));
    } else {
        cubeSourceCombo->setCurrentIndex(FromList);
        cubeListEdit->setPlainText(QString::fromStdString(s.cube_list()));
    }
    packCountEdit->setValue(static_cast<int>(s.pack_count()));
    packSizeEdit->setValue(static_cast<int>(s.pack_size()));
    picksPerTurnEdit->setValue(static_cast<int>(s.picks_per_turn()));
    commanderPackCheckBox->setChecked(s.commander_pack());
    commanderPackSizeEdit->setValue(static_cast<int>(s.commander_pack_size()));
    commanderPicksEdit->setValue(static_cast<int>(s.commander_picks()));
    pickTimerEdit->setValue(static_cast<int>(s.pick_timer_seconds()));
    shrinkingTimerCheckBox->setChecked(s.shrinking_timer());
    deckMinimumEdit->setValue(static_cast<int>(s.deck_minimum()));
    singletonCheckBox->setChecked(s.singleton());
    updateEnabled();
}

QString DraftSettingsWidget::problem() const
{
    if (isSetDraft()) {
        const QStringList codes = setCodesFrom(setCodesEdit->text());
        if (codes.isEmpty()) {
            return tr("Enter a set code for the packs, like DSK.");
        }
        static const QRegularExpression setCode("^[a-z0-9]{2,6}$");
        for (const QString &code : codes) {
            if (!setCode.match(code).hasMatch()) {
                return tr("\"%1\" doesn't look like a set code.").arg(code.toUpper());
            }
        }
        if (codes.size() > packCountEdit->value()) {
            return tr("There are more set codes than packs.");
        }
        return {};
    }
    if (cubeSourceCombo->currentIndex() == FromSaved) {
        if (savedCubeCombo->currentData().toUInt() == 0) {
            return tr("Pick a saved cube, or make one with Manage cubes.");
        }
    } else if (cubeSourceCombo->currentIndex() == FromCubeCobra) {
        if (cubeCobraEdit->text().trimmed().isEmpty()) {
            return tr("Enter a CubeCobra cube id or link.");
        }
    } else if (cubeListEdit->toPlainText().trimmed().isEmpty()) {
        return tr("Paste or load the cube's card list.");
    }
    return {};
}

void DraftSettingsWidget::setReadOnly(bool _readOnly)
{
    readOnly = _readOnly;
    updateEnabled();
}
