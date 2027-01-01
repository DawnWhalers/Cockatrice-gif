/**
 * @file dlg_create_room.h
 * @ingroup Dialogs
 * @brief Lets a player make a room: a name, a description and its game types.
 */
#ifndef DLG_CREATE_ROOM_H
#define DLG_CREATE_ROOM_H

#include <QDialog>
#include <QList>
#include <QPair>
#include <QString>

class QCheckBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;

class DlgCreateRoom : public QDialog
{
    Q_OBJECT
public:
    /** @brief A game type a new room can offer: its name and draft format (0 for none). */
    struct GameTypeChoice
    {
        QString name{};
        int draftFormat = 0;
    };

    explicit DlgCreateRoom(QWidget *parent = nullptr);

    /** @brief The game types a player can pick, in the order shown. */
    static QList<GameTypeChoice> presetGameTypes();

    [[nodiscard]] QString roomName() const;
    [[nodiscard]] QString roomDescription() const;
    [[nodiscard]] QList<GameTypeChoice> chosenGameTypes() const;

    /** @brief Shows the server's reason a room was not made and keeps the dialog open. */
    void showError(const QString &error);

signals:
    void createRequested();

private:
    QLineEdit *nameEdit;
    QLineEdit *descriptionEdit;
    QList<QPair<QCheckBox *, GameTypeChoice>> typeBoxes;
    QLineEdit *customTypeEdit;
    QLabel *errorLabel;
    QDialogButtonBox *buttons;

    void updateOk();
};

#endif
