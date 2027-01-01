#include "dlg_cubes.h"

#include "dlg_cube_stats.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <libcockatrice/network/client/abstract/abstract_client.h>
#include <libcockatrice/network/server/remote/game/draft/draft_card_lists.h>
#include <libcockatrice/protocol/pb/command_cube.pb.h>
#include <libcockatrice/protocol/pb/response.pb.h>
#include <libcockatrice/protocol/pb/response_cube.pb.h>
#include <libcockatrice/protocol/pb/session_commands.pb.h>
#include <libcockatrice/protocol/pending_command.h>

namespace
{
// Same limit as the server's cube saves.
constexpr int MaxCubeListBytes = 200 * 1024;

enum Column
{
    NameColumn = 0,
    CardsColumn,
    FormatColumn,
    OwnerColumn,
    SharedColumn,
    UpdatedColumn,
};

QString formatName(ServerInfo_DraftSettings::Format format)
{
    return format == ServerInfo_DraftSettings::COMMANDER_CUBE ? QObject::tr("Commander cube") : QObject::tr("Cube");
}
} // namespace

DlgCubes::DlgCubes(AbstractClient *_client, QWidget *parent) : QDialog(parent), client(_client)
{
    setWindowTitle(tr("Cubes"));

    cubeList = new QTreeWidget;
    cubeList->setRootIsDecorated(false);
    cubeList->setSortingEnabled(true);
    cubeList->setHeaderLabels({tr("Cube"), tr("Cards"), tr("Format"), tr("Made by"), tr("Shared"), tr("Updated")});
    cubeList->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    cubeList->sortByColumn(NameColumn, Qt::AscendingOrder);
    connect(cubeList, &QTreeWidget::currentItemChanged, this, &DlgCubes::updateButtons);
    connect(cubeList, &QTreeWidget::itemActivated, this, &DlgCubes::openSelected);

    newButton = new QPushButton(tr("&New cube..."));
    editButton = new QPushButton(tr("&Edit..."));
    statsButton = new QPushButton(tr("&Charts..."));
    statsButton->setToolTip(tr("Color balance, curve by color, roles, sample packs and pick history"));
    deleteButton = new QPushButton(tr("&Delete"));
    connect(newButton, &QPushButton::clicked, this, &DlgCubes::newCube);
    connect(editButton, &QPushButton::clicked, this, &DlgCubes::openSelected);
    connect(statsButton, &QPushButton::clicked, this, &DlgCubes::showStats);
    connect(deleteButton, &QPushButton::clicked, this, &DlgCubes::deleteSelected);

    auto *buttonColumn = new QVBoxLayout;
    buttonColumn->addWidget(newButton);
    buttonColumn->addWidget(editButton);
    buttonColumn->addWidget(statsButton);
    buttonColumn->addWidget(deleteButton);
    buttonColumn->addStretch();

    auto *listRow = new QHBoxLayout;
    listRow->addWidget(cubeList, 1);
    listRow->addLayout(buttonColumn);

    statusLabel = new QLabel;
    statusLabel->setWordWrap(true);

    auto *closeBox = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(closeBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(listRow);
    layout->addWidget(statusLabel);
    layout->addWidget(closeBox);

    resize(720, 420);
    updateButtons();
    refresh();
}

void DlgCubes::refresh()
{
    statusLabel->setText(tr("Loading cubes..."));
    PendingCommand *pend = client->prepareSessionCommand(Command_CubeList());
    QPointer<DlgCubes> guard(this);
    connect(
        pend, &PendingCommand::finished, this,
        [this, guard](const Response &response, const CommandContainer &, const QVariant &) {
            if (guard.isNull()) {
                return;
            }
            if (response.response_code() != Response::RespOk) {
                statusLabel->setText(tr("The server didn't send the cubes (error %1).").arg(response.response_code()));
                return;
            }
            const quint32 keep = selectedId();
            cubeList->setSortingEnabled(false);
            cubeList->clear();
            const auto &list = response.GetExtension(Response_CubeList::ext);
            for (const ServerInfo_Cube &cube : list.cubes()) {
                auto *item = new QTreeWidgetItem;
                item->setData(NameColumn, Qt::DisplayRole, QString::fromStdString(cube.name()));
                item->setData(NameColumn, Qt::UserRole, cube.id());
                item->setData(NameColumn, Qt::UserRole + 1, cube.mine());
                item->setToolTip(NameColumn, QString::fromStdString(cube.description()));
                QString cards = QString::number(cube.card_count());
                if (cube.commander_count() > 0) {
                    cards = tr("%1 + %2 commanders").arg(cube.card_count()).arg(cube.commander_count());
                }
                item->setData(CardsColumn, Qt::DisplayRole, cards);
                item->setData(FormatColumn, Qt::DisplayRole, formatName(cube.format()));
                item->setData(OwnerColumn, Qt::DisplayRole,
                              cube.mine() ? tr("You") : QString::fromStdString(cube.owner_name()));
                item->setData(SharedColumn, Qt::DisplayRole, cube.shared() ? tr("Yes") : tr("No"));
                item->setData(
                    UpdatedColumn, Qt::DisplayRole,
                    QDateTime::fromSecsSinceEpoch(static_cast<qint64>(cube.updated_at())).date().toString(Qt::ISODate));
                cubeList->addTopLevelItem(item);
                if (cube.id() == keep) {
                    cubeList->setCurrentItem(item);
                }
            }
            cubeList->setSortingEnabled(true);
            statusLabel->setText(cubeList->topLevelItemCount() == 0
                                     ? tr("No cubes on this server yet. Make one with New cube.")
                                     : tr("Cubes you share can be drafted by anyone on the server."));
            updateButtons();
        });
    client->sendCommand(pend);
}

quint32 DlgCubes::selectedId() const
{
    const QTreeWidgetItem *item = cubeList->currentItem();
    return item == nullptr ? 0 : item->data(NameColumn, Qt::UserRole).toUInt();
}

bool DlgCubes::selectedIsMine() const
{
    const QTreeWidgetItem *item = cubeList->currentItem();
    return item != nullptr && item->data(NameColumn, Qt::UserRole + 1).toBool();
}

void DlgCubes::updateButtons()
{
    const bool selected = selectedId() != 0;
    editButton->setEnabled(selected);
    editButton->setText(selected && !selectedIsMine() ? tr("&View...") : tr("&Edit..."));
    statsButton->setEnabled(selected);
    deleteButton->setEnabled(selected && selectedIsMine());
}

void DlgCubes::fetchCube(quint32 id, const std::function<void(const ServerInfo_Cube &)> &then)
{
    Command_CubeGet cmd;
    cmd.set_cube_id(id);
    PendingCommand *pend = client->prepareSessionCommand(cmd);
    QPointer<DlgCubes> guard(this);
    connect(pend, &PendingCommand::finished, this,
            [this, guard, then](const Response &response, const CommandContainer &, const QVariant &) {
                if (guard.isNull()) {
                    return;
                }
                if (response.response_code() != Response::RespOk) {
                    statusLabel->setText(tr("The server didn't send that cube (error %1). It may have been deleted.")
                                             .arg(response.response_code()));
                    refresh();
                    return;
                }
                then(response.GetExtension(Response_Cube::ext).cube());
            });
    client->sendCommand(pend);
}

void DlgCubes::newCube()
{
    ServerInfo_Cube empty;
    auto *editor = new DlgEditCube(client, empty, false, this);
    editor->setAttribute(Qt::WA_DeleteOnClose);
    connect(editor, &DlgEditCube::saved, this, &DlgCubes::refresh);
    editor->show();
}

void DlgCubes::openSelected()
{
    const quint32 id = selectedId();
    if (id == 0) {
        return;
    }
    const bool mine = selectedIsMine();
    fetchCube(id, [this, mine](const ServerInfo_Cube &cube) {
        auto *editor = new DlgEditCube(client, cube, !mine, this);
        editor->setAttribute(Qt::WA_DeleteOnClose);
        connect(editor, &DlgEditCube::saved, this, &DlgCubes::refresh);
        editor->show();
    });
}

void DlgCubes::showStats()
{
    const quint32 id = selectedId();
    if (id == 0) {
        return;
    }
    fetchCube(id, [this](const ServerInfo_Cube &cube) {
        auto *stats = new DlgCubeStats(client, cube, this);
        stats->setAttribute(Qt::WA_DeleteOnClose);
        stats->show();
    });
}

void DlgCubes::deleteSelected()
{
    const quint32 id = selectedId();
    if (id == 0 || !selectedIsMine()) {
        return;
    }
    const QString name = cubeList->currentItem()->data(NameColumn, Qt::DisplayRole).toString();
    if (QMessageBox::question(this, tr("Delete cube"), tr("Delete the cube %1? This can't be undone.").arg(name)) !=
        QMessageBox::Yes) {
        return;
    }
    Command_CubeDelete cmd;
    cmd.set_cube_id(id);
    PendingCommand *pend = client->prepareSessionCommand(cmd);
    QPointer<DlgCubes> guard(this);
    connect(pend, &PendingCommand::finished, this,
            [this, guard, name](const Response &response, const CommandContainer &, const QVariant &) {
                if (guard.isNull()) {
                    return;
                }
                if (response.response_code() != Response::RespOk) {
                    statusLabel->setText(
                        tr("The server didn't delete %1 (error %2).").arg(name).arg(response.response_code()));
                }
                refresh();
            });
    client->sendCommand(pend);
}

DlgEditCube::DlgEditCube(AbstractClient *_client, const ServerInfo_Cube &cube, bool readOnly, QWidget *parent)
    : QDialog(parent), client(_client), cubeId(cube.id()), cubeCobraId(QString::fromStdString(cube.cubecobra_id()))
{
    if (readOnly) {
        setWindowTitle(tr("Cube: %1").arg(QString::fromStdString(cube.name())));
    } else {
        setWindowTitle(cubeId == 0 ? tr("New cube") : tr("Edit cube"));
    }

    nameEdit = new QLineEdit(QString::fromStdString(cube.name()));
    nameEdit->setMaxLength(60);
    descriptionEdit = new QLineEdit(QString::fromStdString(cube.description()));
    descriptionEdit->setMaxLength(500);
    formatCombo = new QComboBox;
    formatCombo->addItem(tr("Cube"), ServerInfo_DraftSettings::REGULAR_CUBE);
    formatCombo->addItem(tr("Commander cube"), ServerInfo_DraftSettings::COMMANDER_CUBE);
    formatCombo->setCurrentIndex(cube.format() == ServerInfo_DraftSettings::COMMANDER_CUBE ? 1 : 0);
    sharedCheckBox = new QCheckBox(tr("Anyone on this server can draft it"));
    sharedCheckBox->setChecked(cubeId == 0 || cube.shared());

    cubeCobraEdit = new QLineEdit(cubeCobraId);
    cubeCobraEdit->setPlaceholderText(tr("CubeCobra cube id or link"));
    cubeCobraEdit->setMaxLength(200);
    importButton = new QPushButton(tr("&Import"));
    importButton->setToolTip(tr("Replaces the list below with the cube on CubeCobra."));
    connect(importButton, &QPushButton::clicked, this, &DlgEditCube::importFromCubeCobra);
    auto *importRow = new QHBoxLayout;
    importRow->addWidget(cubeCobraEdit, 1);
    importRow->addWidget(importButton);

    listEdit = new QPlainTextEdit(QString::fromStdString(cube.cube_list()));
    listEdit->setPlaceholderText(tr("One card per line, like \"1 Sol Ring\".\n"
                                    "Put commanders under a line that says [Commanders]."));
    listEdit->setMinimumHeight(220);
    connect(listEdit, &QPlainTextEdit::textChanged, this, &DlgEditCube::updateCount);
    loadFileButton = new QPushButton(tr("Load from &file..."));
    connect(loadFileButton, &QPushButton::clicked, this, &DlgEditCube::loadFile);
    countLabel = new QLabel;
    auto *listRow = new QHBoxLayout;
    listRow->addWidget(loadFileButton);
    listRow->addStretch();
    listRow->addWidget(countLabel);

    errorLabel = new QLabel;
    errorLabel->setWordWrap(true);
    errorLabel->setStyleSheet("color: #c0392b;");
    errorLabel->setVisible(false);

    auto *form = new QFormLayout;
    form->addRow(tr("&Name:"), nameEdit);
    form->addRow(tr("&Description:"), descriptionEdit);
    form->addRow(tr("F&ormat:"), formatCombo);
    form->addRow(QString(), sharedCheckBox);
    if (!readOnly) {
        form->addRow(tr("CubeCobra:"), importRow);
    }
    form->addRow(tr("Cards:"), listEdit);
    form->addRow(QString(), listRow);

    auto *buttons = new QDialogButtonBox;
    if (readOnly) {
        buttons->addButton(QDialogButtonBox::Close);
        saveButton = nullptr;
    } else {
        saveButton = buttons->addButton(tr("&Save"), QDialogButtonBox::AcceptRole);
        buttons->addButton(QDialogButtonBox::Cancel);
        connect(saveButton, &QPushButton::clicked, this, &DlgEditCube::save);
    }
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(errorLabel);
    layout->addWidget(buttons);

    if (readOnly) {
        for (QWidget *widget :
             std::initializer_list<QWidget *>{nameEdit, descriptionEdit, formatCombo, sharedCheckBox, loadFileButton}) {
            widget->setEnabled(false);
        }
        cubeCobraEdit->setVisible(false);
        importButton->setVisible(false);
        listEdit->setReadOnly(true);
    }
    resize(560, 560);
    updateCount();
}

void DlgEditCube::showError(const QString &error)
{
    errorLabel->setText(error);
    errorLabel->setVisible(!error.isEmpty());
}

void DlgEditCube::updateCount()
{
    const DraftCubeList parsed = DraftCardLists::parseCubeText(listEdit->toPlainText());
    QString text = tr("%n card(s)", "", static_cast<int>(parsed.main.size()));
    if (!parsed.commanders.isEmpty()) {
        text += tr(", %n commander(s)", "", static_cast<int>(parsed.commanders.size()));
    }
    if (!parsed.errors.isEmpty()) {
        text += tr(", %n line(s) not read", "", static_cast<int>(parsed.errors.size()));
        countLabel->setToolTip(QStringList(parsed.errors.mid(0, 10)).join('\n'));
    } else {
        countLabel->setToolTip(QString());
    }
    countLabel->setText(text);
}

void DlgEditCube::loadFile()
{
    const QString fileName = QFileDialog::getOpenFileName(this, tr("Load cube list"), QString(),
                                                          tr("Card lists (*.txt *.dec *.cod);;All files (*)"));
    if (fileName.isEmpty()) {
        return;
    }
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        showError(tr("Couldn't open %1.").arg(QFileInfo(fileName).fileName()));
        return;
    }
    listEdit->setPlainText(QString::fromUtf8(file.read(MaxCubeListBytes)));
    if (nameEdit->text().isEmpty()) {
        nameEdit->setText(QFileInfo(fileName).completeBaseName().left(60));
    }
    cubeCobraId.clear();
    showError(QString());
}

void DlgEditCube::importFromCubeCobra()
{
    const QString input = cubeCobraEdit->text().trimmed();
    if (input.isEmpty()) {
        showError(tr("Enter a CubeCobra cube id or link first."));
        return;
    }
    Command_CubeImport cmd;
    cmd.set_cubecobra_id(input.toStdString());
    importButton->setEnabled(false);
    importButton->setText(tr("Importing..."));
    PendingCommand *pend = client->prepareSessionCommand(cmd);
    QPointer<DlgEditCube> guard(this);
    connect(pend, &PendingCommand::finished, this,
            [this, guard](const Response &response, const CommandContainer &, const QVariant &) {
                if (guard.isNull()) {
                    return;
                }
                importButton->setEnabled(true);
                importButton->setText(tr("&Import"));
                const auto &re = response.GetExtension(Response_Cube::ext);
                if (response.response_code() != Response::RespOk) {
                    showError(re.error().empty()
                                  ? tr("The import didn't work (error %1).").arg(response.response_code())
                                  : QString::fromStdString(re.error()));
                    return;
                }
                listEdit->setPlainText(QString::fromStdString(re.cube().cube_list()));
                cubeCobraId = QString::fromStdString(re.cube().cubecobra_id());
                if (nameEdit->text().isEmpty()) {
                    nameEdit->setText(QString::fromStdString(re.cube().name()).left(60));
                }
                if (re.cube().commander_count() > 0) {
                    formatCombo->setCurrentIndex(1);
                }
                showError(QString());
            });
    client->sendCommand(pend);
}

void DlgEditCube::save()
{
    ServerInfo_Cube cube;
    cube.set_id(cubeId);
    cube.set_name(nameEdit->text().simplified().toStdString());
    cube.set_description(descriptionEdit->text().trimmed().toStdString());
    cube.set_format(static_cast<ServerInfo_DraftSettings::Format>(formatCombo->currentData().toInt()));
    cube.set_shared(sharedCheckBox->isChecked());
    cube.set_cube_list(listEdit->toPlainText().toUtf8().left(MaxCubeListBytes).toStdString());
    if (!cubeCobraId.isEmpty()) {
        cube.set_cubecobra_id(cubeCobraId.toStdString());
    }
    if (cube.name().empty()) {
        showError(tr("Give the cube a name."));
        return;
    }
    Command_CubeSave cmd;
    cmd.mutable_cube()->CopyFrom(cube);
    saveButton->setEnabled(false);
    PendingCommand *pend = client->prepareSessionCommand(cmd);
    QPointer<DlgEditCube> guard(this);
    connect(pend, &PendingCommand::finished, this,
            [this, guard](const Response &response, const CommandContainer &, const QVariant &) {
                if (guard.isNull()) {
                    return;
                }
                saveButton->setEnabled(true);
                const auto &re = response.GetExtension(Response_Cube::ext);
                if (response.response_code() != Response::RespOk) {
                    showError(re.error().empty()
                                  ? tr("The server didn't save the cube (error %1).").arg(response.response_code())
                                  : QString::fromStdString(re.error()));
                    return;
                }
                emit saved();
                accept();
            });
    client->sendCommand(pend);
}
