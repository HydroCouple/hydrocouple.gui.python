/**
 * @file WorkspacePanel.hpp
 * @brief The Workspace dock: a view of WorkspaceModel and the environment a workspace uses.
 * @details A workspace chooser (Add Folder, Remove, Stop Trusting, Refresh). A banner while the
 * workspace is not trusted, with Trust. The workspace's environment, its status, Check and Sync.
 * The folder's files: a Python file opens in the editor (double-click or Open) and has Run, Run
 * Interactive and Run Isolated. The run
 * configurations of `swmmvis-workspace.json`, with Run. Runs go through RunController, which
 * refuses an untrusted workspace's scripts itself.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/IUiHost.hpp>

#include <QPointer>
#include <QWidget>

class QAbstractButton;
class QAction;
class QComboBox;
class QFileSystemModel;
class QLabel;
class QListWidget;
class QTreeView;

namespace SwmmvisAutomation
{
class EditorController;
class EnvironmentController;
class EnvironmentModel;
class PythonSession;
class RunController;
class WorkspaceModel;

/** @brief The dock's widget; GUI thread. */
class WorkspacePanel final : public QWidget
{
    Q_OBJECT
public:
    /** @brief Create the view. @param[in] workspaces Workspaces. @param[in] controller
     * Environment operations. @param[in] runs Script runs. @param[in] session Python.
     * @param[in] editor Opens files. @param[in] name Object-name prefix of the panel's controls.
     * @param[in] parent Owner. */
    WorkspacePanel(WorkspaceModel *workspaces, EnvironmentController *controller,
                   RunController *runs, PythonSession *session, EditorController *editor,
                   const QString &name, QWidget *parent = nullptr);

private:
    QString current() const;
    void choose(const QString &folder);
    void showWorkspace();
    void showEnvironment();

    QPointer<WorkspaceModel> mWorkspaces;
    QPointer<EnvironmentModel> mEnvironments;
    QPointer<EnvironmentController> mController;
    QPointer<RunController> mRuns;
    QPointer<PythonSession> mSession;
    QPointer<EditorController> mEditor;
    QString mFolder;         ///< The chosen workspace, kept across model resets.
    bool mResetting = false; ///< The model is being reset; the combo box's own choice is ignored.
    QComboBox *mChoice = nullptr;
    QAbstractButton *mRemove = nullptr;
    QAction *mDistrust = nullptr;
    QWidget *mBanner = nullptr;
    QComboBox *mEnvironment = nullptr;
    QLabel *mStatus = nullptr;
    QAbstractButton *mCheck = nullptr;
    QAbstractButton *mSync = nullptr;
    QLabel *mMissing = nullptr;
    QTreeView *mTree = nullptr;
    QFileSystemModel *mFiles = nullptr;
    QListWidget *mConfigurations = nullptr;
    QAbstractButton *mRun = nullptr;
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

private:
    QPointer<WorkspaceModel> mWorkspaces;
    QPointer<EnvironmentController> mController;
    QPointer<RunController> mRuns;
    QPointer<PythonSession> mSession;
    QPointer<EditorController> mEditor;
    QString mName;
};
}
