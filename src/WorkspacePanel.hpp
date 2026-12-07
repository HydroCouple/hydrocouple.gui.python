/**
 * @file WorkspacePanel.hpp
 * @brief The Workspace dock: a view of WorkspaceModel and the environment a workspace uses.
 * @details Rows, top to bottom:
 * - Folder: the workspace chooser.
 * - Its trust (Trusted / Not trusted), Add Folder…, Stop Trusting, and More (Remove, Refresh).
 *   A banner while the workspace is not trusted, with Trust.
 * - Environment: its chooser, a status chip, Check and Sync, with the details below.
 * - FILES: the folder's files, without `__pycache__` and dot-entries, then Open, Run, Run
 *   Interactive, Run Isolated and Debug (as a job) for the selected file. Open goes by kind: a text file to the
 *   editor, a model or project through IModelFiles, any other file to the system's default
 *   application. Runs are for Python files. The context menu also has New File…, New Folder…,
 *   Rename…, Delete… (to the trash), Copy Path and Reveal; WorkspaceModel does the file work.
 * - RUN CONFIGURATIONS: one row per configuration of `swmmvis-workspace.json`, with its own Run
 *   (Attach / Detach for a participant).
 *
 * Runs go through RunController, which refuses an untrusted workspace's scripts itself.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/IUiHost.hpp>

#include <QPointer>
#include <QVariantList>
#include <QWidget>

class QAbstractButton;
class QAction;
class QComboBox;
class QFileSystemModel;
class QLabel;
class QTreeView;
class QVBoxLayout;

namespace SwmmvisAutomation
{
class EditorController;
class EnvironmentController;
class EnvironmentModel;
class Participants;
class PythonSession;
class RunController;
class VisibleFiles;
class WorkspaceModel;

/** @brief The dock's widget; GUI thread. */
class WorkspacePanel final : public QWidget
{
    Q_OBJECT
public:
    /** @brief Create the view. @param[in] host Opens model files (IModelFiles); may be null.
     * @param[in] workspaces Workspaces. @param[in] controller Environment operations.
     * @param[in] runs Script runs. @param[in] session Python. @param[in] editor Opens files.
     * @param[in] name Object-name prefix of the panel's controls. @param[in] parent Owner. */
    WorkspacePanel(OpenSWMM::Sdk::ExtensionHost *host, WorkspaceModel *workspaces,
                   EnvironmentController *controller, RunController *runs, PythonSession *session,
                   EditorController *editor, const QString &name, QWidget *parent = nullptr);
    /** @brief Attach and detach participant run configurations through participants.
     * @param[in] participants Borrowed; may be null. */
    void setParticipants(Participants *participants);

protected:
    /** @brief Recolor the trust and environment states for a new theme. */
    void changeEvent(QEvent *event) override;

private:
    QString current() const;
    void choose(const QString &folder);
    void showWorkspace();
    void showEnvironment();
    /** @brief Each row's button: Run, or Attach / Detach for a participant configuration. */
    void showRunButtons();
    /** @brief Enable the file buttons and commands for the selected entry. */
    void showFileActions();
    /** @brief The selected file or folder; empty when none is. */
    QString selected() const;
    /** @brief Open a file by its kind (see the class description). */
    void openFile(const QString &path);
    void runConfiguration(const QVariantMap &configuration);
    /** @brief Ask for a name, then create a file or folder beside or in the selected entry. */
    void create(bool folder);
    void renameSelected();
    void deleteSelected();
    /** @brief Write a refusal to Output. */
    void report(const QString &why);

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    QPointer<WorkspaceModel> mWorkspaces;
    QPointer<EnvironmentModel> mEnvironments;
    QPointer<EnvironmentController> mController;
    QPointer<RunController> mRuns;
    QPointer<PythonSession> mSession;
    QPointer<EditorController> mEditor;
    QPointer<Participants> mParticipants;
    QString mName;           ///< Object-name prefix.
    QString mFolder;         ///< The chosen workspace, kept across model resets.
    bool mResetting = false; ///< The model is being reset; the combo box's own choice is ignored.
    QComboBox *mChoice = nullptr;
    QLabel *mTrustState = nullptr;
    QAbstractButton *mDistrust = nullptr;
    QAction *mRemove = nullptr;
    QWidget *mBanner = nullptr;
    QComboBox *mEnvironment = nullptr;
    QLabel *mChip = nullptr;   ///< The environment's status, colored.
    QLabel *mStatus = nullptr; ///< The environment's details.
    QAbstractButton *mCheck = nullptr;
    QAbstractButton *mSync = nullptr;
    QLabel *mMissing = nullptr;
    QTreeView *mTree = nullptr;
    QFileSystemModel *mFiles = nullptr;
    VisibleFiles *mVisible = nullptr;
    QAbstractButton *mOpen = nullptr;
    QList<QAbstractButton *> mFileRuns; ///< Run, Run Interactive, Run Isolated.
    QAction *mNewFile = nullptr;
    QAction *mNewFolder = nullptr;
    QAction *mRename = nullptr;
    QAction *mDelete = nullptr;
    QAction *mCopyPath = nullptr;
    QAction *mReveal = nullptr;
    QWidget *mRunRows = nullptr;
    QVBoxLayout *mRunRowsLayout = nullptr;
    QVariantList mShownRuns;      ///< The configurations the rows show.
    QLabel *mRunStatus = nullptr; ///< Why an Attach was refused, or what it attached to.
};

/** @brief Supplies the Workspace dock to the host. */
class WorkspacePanelFactory final : public OpenSWMM::Sdk::IDockPanelFactory
{
public:
    /** @brief Create the factory; arguments as WorkspacePanel's. */
    WorkspacePanelFactory(WorkspaceModel *workspaces, EnvironmentController *controller,
                          RunController *runs, PythonSession *session, EditorController *editor,
                          QString name);
    QString id() const override;
    QString title() const override;
    Qt::DockWidgetArea defaultArea() const override;
    QWidget *create(OpenSWMM::Sdk::ExtensionHost *host) override;
    /** @brief Given to each panel it creates. @param[in] participants Borrowed. */
    void setParticipants(Participants *participants) { mParticipants = participants; }

private:
    QPointer<Participants> mParticipants;
    QPointer<WorkspaceModel> mWorkspaces;
    QPointer<EnvironmentController> mController;
    QPointer<RunController> mRuns;
    QPointer<PythonSession> mSession;
    QPointer<EditorController> mEditor;
    QString mName;
};
}
