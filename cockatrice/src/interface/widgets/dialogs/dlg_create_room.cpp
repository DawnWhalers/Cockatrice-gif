#include "dlg_create_room.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <libcockatrice/protocol/pb/serverinfo_draft.pb.h>

QList<DlgCreateRoom::GameTypeChoice> DlgCreateRoom::presetGameTypes()
{
    return {
        {tr("Commander"), 0},
        {tr("Standard"), 0},
        {tr("Other"), 0},
        {tr("Booster draft"), ServerInfo_DraftSettings::SET_DRAFT},
        {tr("Commander draft"), ServerInfo_DraftSettings::COMMANDER_DRAFT},
        {tr("Cube"), ServerInfo_DraftSettings::REGULAR_CUBE},
        {tr("Commander cube"), ServerInfo_DraftSettings::COMMANDER_CUBE},
    };
}

DlgCreateRoom::DlgCreateRoom(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Make a room"));

    nameEdit = new QLineEdit;
    nameEdit->setMaxLength(50);
    descriptionEdit = new QLineEdit;
    descriptionEdit->setMaxLength(255);

    auto *form = new QFormLayout;
    form->addRow(tr("&Name:"), nameEdit);
    form->addRow(tr("&Description:"), descriptionEdit);

    auto *typesBox = new QGroupBox(tr("Game types"));
    auto *grid = new QGridLayout;
    const auto presets = presetGameTypes();
    for (int i = 0; i < presets.size(); ++i) {
        auto *box = new QCheckBox(presets.at(i).name);
        if (presets.at(i).draftFormat != 0) {
            box->setToolTip(tr("Games of this type are drafts."));
        }
        connect(box, &QCheckBox::toggled, this, &DlgCreateRoom::updateOk);
        typeBoxes.append({box, presets.at(i)});
        grid->addWidget(box, i / 2, i % 2);
    }
    customTypeEdit = new QLineEdit;
    customTypeEdit->setMaxLength(40);
    customTypeEdit->setPlaceholderText(tr("Another game type (optional)"));
    connect(customTypeEdit, &QLineEdit::textChanged, this, &DlgCreateRoom::updateOk);
    grid->addWidget(customTypeEdit, (presets.size() + 1) / 2, 0, 1, 2);
    typesBox->setLayout(grid);

    errorLabel = new QLabel;
    errorLabel->setWordWrap(true);
    errorLabel->setStyleSheet("color: #c0392b;");
    errorLabel->hide();

    auto *note = new QLabel(tr("Anyone on the server can join your room. You can delete it when it's empty."));
    note->setWordWrap(true);

    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Make room"));
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        errorLabel->hide();
        buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
        emit createRequested();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(nameEdit, &QLineEdit::textChanged, this, &DlgCreateRoom::updateOk);

    auto *layout = new QVBoxLayout;
    layout->addLayout(form);
    layout->addWidget(typesBox);
    layout->addWidget(note);
    layout->addWidget(errorLabel);
    layout->addWidget(buttons);
    setLayout(layout);

    typeBoxes.first().first->setChecked(true);
    updateOk();
}

QString DlgCreateRoom::roomName() const
{
    return nameEdit->text().simplified();
}

QString DlgCreateRoom::roomDescription() const
{
    return descriptionEdit->text().simplified();
}

QList<DlgCreateRoom::GameTypeChoice> DlgCreateRoom::chosenGameTypes() const
{
    QList<GameTypeChoice> chosen;
    for (const auto &entry : typeBoxes) {
        if (entry.first->isChecked()) {
            chosen.append(entry.second);
        }
    }
    const QString custom = customTypeEdit->text().simplified();
    if (!custom.isEmpty()) {
        chosen.append({custom, 0});
    }
    return chosen;
}

void DlgCreateRoom::showError(const QString &error)
{
    errorLabel->setText(error);
    errorLabel->show();
    updateOk();
}

void DlgCreateRoom::updateOk()
{
    buttons->button(QDialogButtonBox::Ok)->setEnabled(!roomName().isEmpty() && !chosenGameTypes().isEmpty());
}
