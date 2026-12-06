/**
 * @file WorkspacePanel.cpp
 * @brief The Workspace dock; see WorkspacePanel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "WorkspacePanel.hpp"
#include "EditorController.hpp"
#include "EnvironmentController.hpp"
#include "EnvironmentModel.hpp"
#include "Participants.hpp"
#include "PythonSession.hpp"
#include "RunController.hpp"
#include "WorkspaceModel.hpp"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
QString text(const char *source)
{
    return QCoreApplication::translate("SwmmvisAutomation::WorkspacePanel", source);
}
QToolButton *toolButton(const QString &label, const QString &tip)
{
    auto *button = new QToolButton;
    button->setText(label);
    button->setToolTip(tip);
    return button;
}
}

WorkspacePanel::WorkspacePanel(WorkspaceModel *workspaces, EnvironmentController *controller,
                               RunController *runs, PythonSession *session,
                               EditorController *editor, const QString &name, QWidget *parent)
    : QWidget(parent), mWorkspaces(workspaces), mEnvironments(workspaces->environments()),
      mController(controller), mRuns(runs), mSession(session), mEditor(editor)
{
    setObjectName(name);
    auto *layout = new QVBoxLayout(this);

    auto *top = new QHBoxLayout;
    mChoice = new QComboBox;
    mChoice->setObjectName(name + ".choice");
    mChoice->setModel(workspaces);
    mChoice->setModelColumn(WorkspaceModel::Name);
    top->addWidget(mChoice, 1);
    auto *add = toolButton(text("Add Folder…"), text("Add a folder of scripts as a workspace"));
    mRemove = toolButton(text("Remove"), text("Forget this added folder; its files stay"));
    auto *more = toolButton(text("More"), text("More workspace commands"));
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    mDistrust = menu->addAction(text("Stop Trusting"));
    auto *refresh = menu->addAction(text("Refresh"));
    more->setMenu(menu);
    top->addWidget(add);
    top->addWidget(mRemove);
    top->addWidget(more);
    layout->addLayout(top);

    auto *banner = new QFrame;
    banner->setObjectName(name + ".trust");
    banner->setFrameShape(QFrame::StyledPanel);
    auto *bannerRow = new QHBoxLayout(banner);
    auto *warning = new QLabel(text("This folder is not trusted. Its scripts do not run and its "
                                    "requirements are not installed until you trust it. Trust "
                                    "only folders whose files you know."));
    warning->setWordWrap(true);
    auto *trust = new QPushButton(text("Trust"));
    trust->setObjectName(name + ".trust.button");
    bannerRow->addWidget(warning, 1);
    bannerRow->addWidget(trust);
    mBanner = banner;
    layout->addWidget(banner);

    auto *environmentRow = new QHBoxLayout;
    environmentRow->addWidget(new QLabel(text("Environment:")));
    mEnvironment = new QComboBox;
    mEnvironment->setObjectName(name + ".environment");
    environmentRow->addWidget(mEnvironment, 1);
    mCheck = new QPushButton(text("Check"));
    mCheck->setObjectName(name + ".check");
    mCheck->setToolTip(text("Check the environment against this workspace's requirements.txt"));
    mSync = new QPushButton(text("Sync"));
    mSync->setObjectName(name + ".sync");
    mSync->setToolTip(text("Install this workspace's requirements.txt into its environment"));
    environmentRow->addWidget(mCheck);
    environmentRow->addWidget(mSync);
    layout->addLayout(environmentRow);
    mStatus = new QLabel;
    mStatus->setObjectName(name + ".environment.status");
    mStatus->setWordWrap(true);
    layout->addWidget(mStatus);

    mFiles = new QFileSystemModel(this);
    mFiles->setReadOnly(true);
    mTree = new QTreeView;
    mTree->setObjectName(name + ".files");
    mTree->setModel(mFiles);
    for (int column = 1; column < mFiles->columnCount(); ++column)
        mTree->hideColumn(column);
    mTree->setHeaderHidden(true);
    mTree->setContextMenuPolicy(Qt::CustomContextMenu);
    mMissing = new QLabel;
    mMissing->setWordWrap(true);
    layout->addWidget(mMissing);
    layout->addWidget(mTree, 1);

    layout->addWidget(new QLabel(text("Run configurations")));
    mConfigurations = new QListWidget;
    mConfigurations->setObjectName(name + ".runs");
    layout->addWidget(mConfigurations);
    mRun = new QPushButton(text("Run"));
    mRun->setObjectName(name + ".runs.run");
    mRun->setToolTip(text("Run the selected run configuration"));
    layout->addWidget(mRun, 0, Qt::AlignRight);
    mRunStatus = new QLabel;
    mRunStatus->setObjectName(name + ".runs.status");
    mRunStatus->setWordWrap(true);
    layout->addWidget(mRunStatus);

    // The combo box picks a row of its own on a reset; choose the kept folder again after it.
    connect(workspaces, &QAbstractItemModel::modelAboutToBeReset, this,
            [this]() { mResetting = true; });
    connect(workspaces, &QAbstractItemModel::modelReset, this, [this]() {
        mResetting = false;
        choose(mFolder);
    });
    connect(mChoice, &QComboBox::currentIndexChanged, this, [this](int row) {
        if (mResetting)
            return;
        mFolder = mChoice->itemData(row).toString();
        showWorkspace();
    });
    connect(workspaces, &QAbstractItemModel::dataChanged, this, &WorkspacePanel::showWorkspace);
    connect(mEnvironments, &EnvironmentModel::changed, this, &WorkspacePanel::showEnvironment);
    connect(controller, &EnvironmentController::changed, this, &WorkspacePanel::showEnvironment);
    connect(session, &PythonSession::changed, this, &WorkspacePanel::showEnvironment);
    connect(runs, &RunController::changed, this, &WorkspacePanel::showEnvironment);
    connect(add, &QToolButton::clicked, this, [this]() {
        const auto folder =
            QFileDialog::getExistingDirectory(this, text("Folder of scripts to add"));
        if (!folder.isEmpty() && mWorkspaces->addFolder(folder))
            choose(folder);
    });
    connect(mRemove, &QToolButton::clicked, this,
            [this]() { mWorkspaces->removeFolder(current()); });
    connect(mDistrust, &QAction::triggered, this, [this]() { mWorkspaces->distrust(current()); });
    connect(refresh, &QAction::triggered, workspaces, &WorkspaceModel::refresh);
    connect(trust, &QPushButton::clicked, this, [this]() { mWorkspaces->trust(current()); });
    connect(mEnvironment, &QComboBox::activated, this, [this](int row) {
        mWorkspaces->setEnvironment(current(), mEnvironment->itemData(row).toString());
    });
    connect(mCheck, &QPushButton::clicked, this, [this]() {
        const auto requirements = QDir(current()).filePath("requirements.txt");
        mController->refresh(mWorkspaces->effectiveEnvironment(current()),
                             QFileInfo::exists(requirements) ? requirements : QString());
    });
    connect(mSync, &QPushButton::clicked, this,
            [this]() { mController->syncWorkspace(current()); });
    connect(mTree, &QTreeView::customContextMenuRequested, this, [this](const QPoint &point) {
        const auto path = mFiles->filePath(mTree->indexAt(point));
        if (!path.endsWith(".py") || !QFileInfo(path).isFile())
            return;
        QMenu menu;
        menu.addAction(text("Open"), this, [this, path]() { mEditor->open(path); });
        menu.addSeparator();
        menu.addAction(text("Run"), this, [this, path]() { mRuns->start(path, "job"); });
        menu.addAction(text("Run Interactive"), this,
                       [this, path]() { mRuns->start(path, "interactive"); });
        menu.addAction(text("Run Isolated"), this,
                       [this, path]() { mRuns->start(path, "isolated"); });
        menu.exec(mTree->viewport()->mapToGlobal(point));
    });
    connect(mTree, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
        const auto path = mFiles->filePath(index);
        if (path.endsWith(".py") && QFileInfo(path).isFile())
            mEditor->open(path);
    });
    const auto runConfiguration = [this]() {
        auto *item = mConfigurations->currentItem();
        if (!item)
            return;
        const auto configuration = item->data(Qt::UserRole).toMap();
        if (configuration["kind"] == "participant") {
            if (!mParticipants)
                return;
            const auto tool = configuration["tool"].toString();
            const auto model = mParticipants->attachedModel(tool);
            QString why;
            if (!model.isEmpty()) {
                mParticipants->detachConfiguration(tool);
                mRunStatus->setText(text("Detached from %1.").arg(model));
            } else if (mParticipants->attachConfiguration(configuration, &why)) {
                mRunStatus->setText(text("Attached to %1: it takes part in each run you start.")
                                        .arg(mParticipants->attachedModel(tool)));
            } else {
                mRunStatus->setText(why);
                mSession->writeLine("error", why);
            }
            showRunButton();
        } else if (configuration["kind"] == "coupling")
            mRuns->startCoupling(configuration, nullptr);
        else
            mRuns->start(configuration["script"].toString(), configuration["mode"].toString(),
                         configuration["arguments"].toStringList());
    };
    connect(mRun, &QPushButton::clicked, this, runConfiguration);
    connect(mConfigurations, &QListWidget::itemActivated, this, runConfiguration);
    connect(mConfigurations, &QListWidget::currentRowChanged, this,
            &WorkspacePanel::showEnvironment);
    connect(mConfigurations, &QListWidget::currentRowChanged, this, &WorkspacePanel::showRunButton);

    mFolder = mChoice->currentData().toString();
    showWorkspace();
}

QString WorkspacePanel::current() const
{
    return mFolder;
}

void WorkspacePanel::choose(const QString &folder)
{
    const int row = mChoice->findData(folder);
    if (row >= 0 && row != mChoice->currentIndex()) {
        mChoice->setCurrentIndex(row); // Shows it.
        return;
    }
    mFolder = mChoice->currentData().toString();
    showWorkspace();
}

void WorkspacePanel::showWorkspace()
{
    const auto folder = current();
    const auto kind = mWorkspaces->kind(folder);
    const bool trusted = !folder.isEmpty() && mWorkspaces->isTrusted(folder);
    mBanner->setVisible(!folder.isEmpty() && !trusted);
    mRemove->setEnabled(kind == "added");
    mDistrust->setEnabled(trusted && kind != "user");

    const bool exists = QFileInfo(folder).isDir();
    mMissing->setVisible(!folder.isEmpty() && !exists);
    mMissing->setText(text("%1 does not exist yet; scripts saved there will appear here.")
                          .arg(QDir::toNativeSeparators(folder)));
    mTree->setVisible(exists);
    if (exists)
        mTree->setRootIndex(mFiles->setRootPath(folder));

    // Keep the selected configuration across a rebuild (the model refreshes, for example when a
    // participant attaches), so its button keeps reading Attach or Detach.
    const auto selected =
        mConfigurations->currentItem() ? mConfigurations->currentItem()->text() : QString();
    mConfigurations->clear();
    for (const auto &value : mWorkspaces->runConfigurations(folder)) {
        const auto configuration = value.toMap();
        auto *item = new QListWidgetItem(configuration["name"].toString(), mConfigurations);
        item->setData(Qt::UserRole, configuration);
        const auto command =
            QStringList{QDir::toNativeSeparators(configuration["script"].toString())} +
            configuration["arguments"].toStringList();
        QStringList models;
        const auto roles = configuration["models"].toMap();
        for (auto it = roles.cbegin(); it != roles.cend(); ++it)
            models << it.key() + ": " + QDir::toNativeSeparators(it.value().toString());
        item->setToolTip(
            configuration["kind"] == "coupling"
                ? text("Coupling: %1 (%2), every %3 s\n%4")
                      .arg(command.first(), configuration["mode"].toString())
                      .arg(configuration["interval"].toDouble())
                      .arg(models.join("\n"))
            : configuration["kind"] == "participant"
                ? text("Run participant: %1, every %2 simulated s (0: every step)")
                      .arg(command.first())
                      .arg(configuration["interval"].toDouble())
                : text("%1 (%2)").arg(command.join(' '), configuration["mode"].toString()));
        if (item->text() == selected)
            mConfigurations->setCurrentItem(item);
    }
    showEnvironment();
}

void WorkspacePanel::showEnvironment()
{
    const auto folder = current();
    const auto bound = mWorkspaces->environment(folder);
    const auto used = mWorkspaces->effectiveEnvironment(folder);
    const auto names = mEnvironments->names();
    {
        const QSignalBlocker block(mEnvironment);
        mEnvironment->clear();
        mEnvironment->addItem(text("Not set (uses %1)").arg(used), QString());
        mEnvironment->addItem(text("SWMMVis's own Python"), EnvironmentModel::base());
        for (const auto &name : names)
            mEnvironment->addItem(name, name);
        if (mEnvironment->findData(bound) < 0)
            mEnvironment->addItem(text("%1 (not registered here)").arg(bound), bound);
        mEnvironment->setCurrentIndex(mEnvironment->findData(bound));
    }
    const bool base = used == EnvironmentModel::base();
    const bool registered = names.contains(used);
    auto line = base         ? text("Environment: SWMMVis's own Python (built in).")
                : registered ? text("Environment %1: %2.").arg(used, mEnvironments->status(used))
                             : text("Environment %1: not registered here; isolated runs are "
                                    "refused.")
                                   .arg(used);
    const auto reasons = mEnvironments->reasons(used);
    if (!reasons.isEmpty())
        line += ' ' + reasons.join("; ");
    if (mSession && mSession->state() == "running" && mSession->environment() != used)
        line += ' ' + text("Python runs in %1: scripts run there in process, and in %2 when "
                           "isolated.")
                          .arg(mSession->environment(), used);
    mStatus->setText(line);

    const bool trusted = !folder.isEmpty() && mWorkspaces->isTrusted(folder);
    const bool idle = mController && !mController->busy();
    mCheck->setEnabled(idle && registered);
    mSync->setEnabled(idle && registered && trusted &&
                      QFileInfo::exists(QDir(folder).filePath("requirements.txt")));
    mRun->setEnabled(trusted && mRuns && mRuns->state() == "idle" &&
                     mConfigurations->currentItem());
    showRunButton();
}

void WorkspacePanel::setParticipants(Participants *participants)
{
    mParticipants = participants;
    if (participants)
        connect(participants, &Participants::changed, this, &WorkspacePanel::showRunButton);
    showRunButton();
}

void WorkspacePanel::showRunButton()
{
    auto *item = mConfigurations->currentItem();
    const auto configuration = item ? item->data(Qt::UserRole).toMap() : QVariantMap();
    if (configuration["kind"] != "participant") {
        mRun->setText(text("Run"));
        mRun->setToolTip(text("Run the selected run configuration"));
        return;
    }
    const auto model =
        mParticipants ? mParticipants->attachedModel(configuration["tool"].toString()) : QString();
    mRun->setText(model.isEmpty() ? text("Attach") : text("Detach"));
    mRun->setToolTip(model.isEmpty()
                         ? text("Attach it to the active model: it takes part in each run you "
                                "start")
                         : text("Attached to %1; Detach stops calling it").arg(model));
}

WorkspacePanelFactory::WorkspacePanelFactory(WorkspaceModel *workspaces,
                                             EnvironmentController *controller, RunController *runs,
                                             PythonSession *session, EditorController *editor,
                                             QString name)
    : mWorkspaces(workspaces), mController(controller), mRuns(runs), mSession(session),
      mEditor(editor), mName(std::move(name))
{
}

QString WorkspacePanelFactory::id() const
{
    return QStringLiteral("workspace");
}

QString WorkspacePanelFactory::title() const
{
    return text("Workspace");
}

Qt::DockWidgetArea WorkspacePanelFactory::defaultArea() const
{
    return Qt::LeftDockWidgetArea;
}

QWidget *WorkspacePanelFactory::create(ExtensionHost *)
{
    if (!mWorkspaces || !mController || !mRuns || !mSession || !mEditor)
        return nullptr;
    auto *panel = new WorkspacePanel(mWorkspaces, mController, mRuns, mSession, mEditor, mName);
    panel->setParticipants(mParticipants);
    return panel;
}
}
