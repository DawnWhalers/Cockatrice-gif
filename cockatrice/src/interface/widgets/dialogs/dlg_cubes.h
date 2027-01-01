/**
 * @file dlg_cubes.h
 * @ingroup Dialogs
 * @brief The player's cubes saved on the server, and the editor for one cube.
 */

#ifndef DLG_CUBES_H
#define DLG_CUBES_H

#include <QDialog>
#include <functional>
#include <libcockatrice/protocol/pb/serverinfo_draft.pb.h>

class AbstractClient;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * @brief Lists the player's own cubes and every shared cube on the server.
 *
 * The player makes, edits and deletes their own cubes here, views other
 * players' shared cubes, and opens the cube charts for any of them.
 */
class DlgCubes : public QDialog
{
    Q_OBJECT
public:
    explicit DlgCubes(AbstractClient *client, QWidget *parent = nullptr);

private slots:
    void refresh();
    void newCube();
    void openSelected();
    void showStats();
    void deleteSelected();
    void updateButtons();

private:
    AbstractClient *client;
    QTreeWidget *cubeList;
    QPushButton *newButton;
    QPushButton *editButton;
    QPushButton *statsButton;
    QPushButton *deleteButton;
    QLabel *statusLabel;

    [[nodiscard]] bool selectedIsMine() const;
    [[nodiscard]] quint32 selectedId() const;
    /** @brief Fetches one cube with its card list, then calls @p then with it. */
    void fetchCube(quint32 id, const std::function<void(const ServerInfo_Cube &)> &then);
};

/**
 * @brief Makes or edits one cube: its name, format, sharing and card list.
 *
 * The list can be pasted, loaded from a file or imported from CubeCobra.
 * Someone else's cube opens read-only.
 */
class DlgEditCube : public QDialog
{
    Q_OBJECT
public:
    DlgEditCube(AbstractClient *client, const ServerInfo_Cube &cube, bool readOnly, QWidget *parent = nullptr);

signals:
    void saved();

private slots:
    void loadFile();
    void importFromCubeCobra();
    void save();
    void updateCount();

private:
    AbstractClient *client;
    quint32 cubeId;
    QString cubeCobraId;
    QLineEdit *nameEdit;
    QLineEdit *descriptionEdit;
    QComboBox *formatCombo;
    QCheckBox *sharedCheckBox;
    QLineEdit *cubeCobraEdit;
    QPushButton *importButton;
    QPushButton *loadFileButton;
    QPlainTextEdit *listEdit;
    QLabel *countLabel;
    QLabel *errorLabel;
    QPushButton *saveButton;

    void showError(const QString &error);
};

#endif // DLG_CUBES_H
