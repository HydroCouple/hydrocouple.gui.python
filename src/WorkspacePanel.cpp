/**
 * @file WorkspacePanel.cpp
 * @brief The Workspace dock; see WorkspacePanel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "WorkspacePanel.hpp"
#include "PanelHeading.hpp"
#include "EditorController.hpp"
#include "EnvironmentController.hpp"
#include "EnvironmentModel.hpp"
#include "Participants.hpp"
#include "PythonSession.hpp"
#include "RunController.hpp"
#include "StateColor.hpp"
#include "WorkspaceModel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IModelFiles.hpp>

#include <QAction>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStyle>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
/** @brief Hides `__pycache__` and dot-entries inside the workspace, never the folders above it. */
class VisibleFiles final : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    /** @brief The workspace whose contents are filtered. */
    void setRoot(const QString &root)
    {
        mRoot = QDir::cleanPath(root) + '/';
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override
    {
        const auto *files = static_cast<QFileSystemModel *>(sourceModel());
        const auto index = files->index(row, 0, parent);
        if (!files->filePath(index).startsWith(mRoot))
            return true;
        const auto name = files->fileName(index);
        return !name.startsWith('.') && name != QLatin1String("__pycache__");
    }

private:
    QString mRoot;
};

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
/** @brief Color a state label for the theme: green, amber or red text; a chip also gets a light
 * tint of its color behind it. */
void tint(QLabel *label, Tone tone, bool chip)
{
    auto palette = label->palette();
    palette.setColor(QPalette::WindowText, stateColor(palette, tone));
    if (chip)
        palette.setColor(QPalette::Window, stateTint(palette, tone));
    label->setPalette(palette);
}
/** @brief Files the editor opens. */
bool isText(const QString &suffix)
{
    static const QStringList suffixes{"py",  "txt",  "json", "toml", "cfg",
                                      "ini", "yaml", "yml",  "md",   "csv"};
    return suffixes.contains(suffix.toLower());
}
/** @brief Files SWMMVis opens as a model or project. */
bool isModel(const QString &suffix)
{
    return suffix.compare("inp", Qt::CaseInsensitive) == 0 ||
           suffix.compare("oswp", Qt::CaseInsensitive) == 0;
}
QString revealLabel()
{
#if defined(Q_OS_MACOS)
    return text("Reveal in Finder");
#elif defined(Q_OS_WIN)
    return text("Show in Explorer");
#else
    return text("Open Containing Folder");
#endif
}
QString trashName()
{
#if defined(Q_OS_WIN)
    return text("Recycle Bin");
#else
    return text("Trash");
#endif
}
}

WorkspacePanel::WorkspacePanel(ExtensionHost *host, WorkspaceModel *workspaces,
                               EnvironmentController *controller, RunController *runs,
                               PythonSession *session, EditorController *editor,
                               const QString &name, QWidget *parent)
    : QWidget(parent), mHost(host), mWorkspaces(workspaces),
      mEnvironments(workspaces->environments()), mController(controller), mRuns(runs),
      mSession(session), mEditor(editor), mName(name)
{
    setObjectName(name);
    auto *layout = new QVBoxLayout(this);

    // Folder.
    layout->addWidget(heading(text("FOLDER")));
    mChoice = new QComboBox;
    mChoice->setObjectName(name + ".choice");
    mChoice->setModel(workspaces);
    mChoice->setModelColumn(WorkspaceModel::Name);
    layout->addWidget(mChoice);

    // Trust, and the workspace commands.
    auto *trustRow = new QHBoxLayout;
    mTrustState = new QLabel;
    mTrustState->setObjectName(name + ".trust.state");
    auto font = mTrustState->font();
    font.setBold(true);
    mTrustState->setFont(font);
    trustRow->addWidget(mTrustState);
    trustRow->addStretch(1);
    auto *add = toolButton(text("Add Folder…"), text("Add a folder of scripts as a workspace"));
    add->setObjectName(name + ".add");
    mDistrust = toolButton(text("Stop Trusting"),
                           text("Stop trusting this folder: its scripts no longer run"));
    mDistrust->setObjectName(name + ".distrust");
    auto *more = toolButton(text("More"), text("More workspace commands"));
    more->setObjectName(name + ".more");
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    mRemove = menu->addAction(text("Remove"));
    mRemove->setObjectName(name + ".remove");
    mRemove->setToolTip(text("Forget this added folder; its files stay"));
    auto *refresh = menu->addAction(text("Refresh"));
    more->setMenu(menu);
    trustRow->addWidget(add);
    trustRow->addWidget(mDistrust);
    trustRow->addWidget(more);
    layout->addLayout(trustRow);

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

    // Environment: the choice and its state, then what is wrong with what to do about it.
    layout->addWidget(heading(text("ENVIRONMENT")));
    auto *environmentRow = new QHBoxLayout;
    mEnvironment = new QComboBox;
    mEnvironment->setObjectName(name + ".environment");
    environmentRow->addWidget(mEnvironment, 1);
    mChip = new QLabel;
    mChip->setObjectName(name + ".environment.chip");
    mChip->setAutoFillBackground(true);
    mChip->setContentsMargins(6, 1, 6, 1);
    environmentRow->addWidget(mChip);
    layout->addLayout(environmentRow);
    mCheck = new QPushButton(text("Check"));
    mCheck->setObjectName(name + ".check");
    mCheck->setToolTip(text("Check the environment against this workspace's requirements.txt"));
    mSync = new QPushButton(text("Sync"));
    mSync->setObjectName(name + ".sync");
    mSync->setToolTip(text("Install this workspace's requirements.txt into its environment"));
    mStatus = new QLabel;
    mStatus->setObjectName(name + ".environment.status");
    mStatus->setWordWrap(true);
    auto *statusRow = new QHBoxLayout;
    statusRow->addWidget(mStatus, 1);
    statusRow->addWidget(mCheck, 0, Qt::AlignTop);
    statusRow->addWidget(mSync, 0, Qt::AlignTop);
    layout->addLayout(statusRow);

    // Files.
    layout->addWidget(heading(text("FILES")));
    mFiles = new QFileSystemModel(this);
    mFiles->setReadOnly(true);
    mVisible = new VisibleFiles(this);
    mVisible->setSourceModel(mFiles);
    mTree = new QTreeView;
    mTree->setObjectName(name + ".files");
    mTree->setModel(mVisible);
    for (int column = 1; column < mFiles->columnCount(); ++column)
        mTree->hideColumn(column);
    mTree->setHeaderHidden(true);
    mTree->setContextMenuPolicy(Qt::CustomContextMenu);
    mMissing = new QLabel;
    mMissing->setWordWrap(true);
    layout->addWidget(mMissing);
    layout->addWidget(mTree, 1);
    auto *fileRow = new QHBoxLayout;
    mOpen = new QPushButton(text("Open"));
    mOpen->setObjectName(name + ".files.open");
    mOpen->setToolTip(text("Open the selected file: a text file in the editor, a model in "
                           "SWMMVis, any other file with its usual application"));
    fileRow->addWidget(mOpen);
    const QList<std::pair<QString, QString>> modes{{text("Run"), "job"},
                                                   {text("Run Interactive"), "interactive"},
                                                   {text("Run Isolated"), "isolated"}};
    for (const auto &[label, mode] : modes) {
        auto *button = new QPushButton(label);
        button->setObjectName(name + ".files.run" + (mode == "job" ? QString() : "." + mode));
        button->setToolTip(text("Run the selected Python file (%1)").arg(mode));
        connect(button, &QPushButton::clicked, this, [this, mode]() {
            if (const auto path = selected(); path.endsWith(".py"))
                mRuns->start(path, mode);
        });
        fileRow->addWidget(button);
        mFileRuns << button;
    }
    auto *debug = new QPushButton(text("Debug"));
    debug->setObjectName(name + ".files.debug");
    debug->setToolTip(text("Run the selected Python file on a worker and pause at its "
                           "breakpoints; the context menu debugs it isolated"));
    connect(debug, &QPushButton::clicked, this, [this]() {
        if (const auto path = selected(); path.endsWith(".py"))
            mRuns->start(path, "job", {}, true);
    });
    fileRow->addWidget(debug);
    mFileRuns << debug;
    fileRow->addStretch(1);
    layout->addLayout(fileRow);

    const auto action = [this, name](const QString &label, const QString &suffix) {
        auto *action = new QAction(label, this);
        action->setObjectName(name + ".files." + suffix);
        return action;
    };
    mNewFile = action(text("New File…"), "new-file");
    mNewFolder = action(text("New Folder…"), "new-folder");
    mRename = action(text("Rename…"), "rename");
    mDelete = action(text("Delete…"), "delete");
    mCopyPath = action(text("Copy Path"), "copy-path");
    mReveal = action(revealLabel(), "reveal");

    // Run configurations: a row each, with its own button.
    layout->addWidget(heading(text("RUN CONFIGURATIONS")));
    mRunRows = new QWidget;
    mRunRows->setObjectName(name + ".runs");
    mRunRowsLayout = new QVBoxLayout(mRunRows);
    mRunRowsLayout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(mRunRows);
    mRunStatus = new QLabel;
    mRunStatus->setObjectName(name + ".runs.status");
    mRunStatus->setWordWrap(true);
    layout->addWidget(mRunStatus);
    // The files tree takes the spare height; while it is hidden (the folder does not exist
    // yet) this keeps the rows together at the top.
    layout->addStretch();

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
    connect(mRemove, &QAction::triggered, this, [this]() { mWorkspaces->removeFolder(current()); });
    connect(mDistrust, &QToolButton::clicked, this, [this]() { mWorkspaces->distrust(current()); });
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

    connect(mTree->selectionModel(), &QItemSelectionModel::currentChanged, this,
            &WorkspacePanel::showFileActions);
    connect(mOpen, &QPushButton::clicked, this, [this]() { openFile(selected()); });
    connect(mTree, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
        const auto path = mFiles->filePath(mVisible->mapToSource(index));
        if (QFileInfo(path).isFile())
            openFile(path);
    });
    connect(mNewFile, &QAction::triggered, this, [this]() { create(false); });
    connect(mNewFolder, &QAction::triggered, this, [this]() { create(true); });
    connect(mRename, &QAction::triggered, this, &WorkspacePanel::renameSelected);
    connect(mDelete, &QAction::triggered, this, &WorkspacePanel::deleteSelected);
    connect(mCopyPath, &QAction::triggered, this, [this]() {
        const auto path = selected().isEmpty() ? current() : selected();
        QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(path));
    });
    connect(mReveal, &QAction::triggered, this, [this]() {
        const auto path = selected().isEmpty() ? current() : selected();
#if defined(Q_OS_MACOS)
        QProcess::startDetached("/usr/bin/open", {"-R", path});
#elif defined(Q_OS_WIN)
        QProcess::startDetached("explorer.exe", {"/select," + QDir::toNativeSeparators(path)});
#else
        const QFileInfo info(path);
        QDesktopServices::openUrl(
            QUrl::fromLocalFile(info.isDir() ? path : info.absolutePath()));
#endif
    });
    connect(mTree, &QTreeView::customContextMenuRequested, this, [this](const QPoint &point) {
        // The commands act on the clicked entry, or on the workspace from empty space.
        mTree->setCurrentIndex(mTree->indexAt(point));
        const auto path = selected();
        QMenu menu;
        if (QFileInfo(path).isFile()) {
            menu.addAction(text("Open"), this, [this, path]() { openFile(path); });
            if (path.endsWith(".py")) {
                menu.addAction(text("Run"), this, [this, path]() { mRuns->start(path, "job"); });
                menu.addAction(text("Run Interactive"), this,
                               [this, path]() { mRuns->start(path, "interactive"); });
                menu.addAction(text("Run Isolated"), this,
                               [this, path]() { mRuns->start(path, "isolated"); });
                menu.addAction(text("Debug"), this,
                               [this, path]() { mRuns->start(path, "job", {}, true); });
                menu.addAction(text("Debug Isolated"), this,
                               [this, path]() { mRuns->start(path, "isolated", {}, true); });
            }
            menu.addSeparator();
        }
        menu.addActions({mNewFile, mNewFolder});
        if (!path.isEmpty())
            menu.addActions({mRename, mDelete});
        menu.addSeparator();
        menu.addActions({mCopyPath, mReveal});
        menu.exec(mTree->viewport()->mapToGlobal(point));
    });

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

QString WorkspacePanel::selected() const
{
    const auto index = mTree->currentIndex();
    return index.isValid() ? mFiles->filePath(mVisible->mapToSource(index)) : QString();
}

void WorkspacePanel::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && mWorkspaces)
        showWorkspace();
}

void WorkspacePanel::showWorkspace()
{
    const auto folder = current();
    const auto kind = mWorkspaces->kind(folder);
    const bool trusted = !folder.isEmpty() && mWorkspaces->isTrusted(folder);
    mBanner->setVisible(!folder.isEmpty() && !trusted);
    mTrustState->setVisible(!folder.isEmpty());
    mTrustState->setText(trusted ? text("Trusted") : text("Not trusted"));
    tint(mTrustState, trusted ? Tone::Good : Tone::Caution, false);
    mRemove->setEnabled(kind == "added");
    mDistrust->setEnabled(trusted && kind != "user");

    const bool exists = QFileInfo(folder).isDir();
    mMissing->setVisible(!folder.isEmpty() && !exists);
    mMissing->setText(text("%1 does not exist yet; scripts saved there will appear here.")
                          .arg(QDir::toNativeSeparators(folder)));
    mTree->setVisible(exists);
    if (exists && mFiles->rootPath() != folder) {
        const auto root = mFiles->setRootPath(folder);
        mVisible->setRoot(folder);
        mTree->setRootIndex(mVisible->mapFromSource(root));
    }

    // Rebuild the rows only when the configurations change: a participant's Attach refreshes the
    // model from its own button.
    const auto configurations = mWorkspaces->runConfigurations(folder);
    if (configurations != mShownRuns) {
        mShownRuns = configurations;
        while (auto *item = mRunRowsLayout->takeAt(0)) {
            if (auto *widget = item->widget()) {
                widget->hide();
                widget->deleteLater();
            }
            delete item;
        }
        for (const auto &value : configurations) {
            const auto configuration = value.toMap();
            const auto label = configuration["name"].toString();
            auto *row = new QWidget;
            row->setObjectName(mName + ".runs." + WorkspaceModel::slug(label));
            auto *rowLayout = new QHBoxLayout(row);
            rowLayout->setContentsMargins(0, 0, 0, 0);
            const auto kindName = configuration["kind"].toString();
            const auto mode = configuration["mode"].toString();
            rowLayout->addWidget(new QLabel(label));
            auto *detail = new QLabel(kindName == "coupling"      ? text("(coupling, %1)").arg(mode)
                                      : kindName == "participant" ? text("(participant)")
                                                                  : text("(%1)").arg(mode));
            detail->setForegroundRole(QPalette::PlaceholderText);
            rowLayout->addWidget(detail);
            rowLayout->addStretch(1);
            auto *button = new QPushButton(text("Run"));
            button->setObjectName(row->objectName() + ".run");
            button->setProperty("configuration", configuration);
            connect(button, &QPushButton::clicked, this,
                    [this, configuration]() { runConfiguration(configuration); });
            rowLayout->addWidget(button);
            const auto command =
                QStringList{QDir::toNativeSeparators(configuration["script"].toString())} +
                configuration["arguments"].toStringList();
            QStringList models;
            const auto roles = configuration["models"].toMap();
            for (auto it = roles.cbegin(); it != roles.cend(); ++it)
                models << it.key() + ": " + QDir::toNativeSeparators(it.value().toString());
            row->setToolTip(kindName == "coupling" ? text("Coupling: %1 (%2), every %3 s\n%4")
                                                         .arg(command.first(), mode)
                                                         .arg(configuration["interval"].toDouble())
                                                         .arg(models.join("\n"))
                            : kindName == "participant"
                                ? text("Run participant: %1, every %2 simulated s (0: every step)")
                                      .arg(command.first())
                                      .arg(configuration["interval"].toDouble())
                                : text("%1 (%2)").arg(command.join(' '), mode));
            mRunRowsLayout->addWidget(row);
        }
    }
    showFileActions();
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
        // Never the base. `default` is offered made or not: SWMMVis makes it on first use.
        if (!names.contains(EnvironmentModel::madeOnFirstUse()))
            mEnvironment->addItem(EnvironmentModel::madeOnFirstUse(),
                                  EnvironmentModel::madeOnFirstUse());
        for (const auto &name : names)
            mEnvironment->addItem(name, name);
        if (mEnvironment->findData(bound) < 0)
            mEnvironment->addItem(text("%1 (not registered here)").arg(bound), bound);
        mEnvironment->setCurrentIndex(mEnvironment->findData(bound));
    }
    const bool registered = names.contains(used);
    // `default` before it is made: SWMMVis makes it the first time Python needs it.
    const bool unmade = !registered && used == EnvironmentModel::madeOnFirstUse();
    const auto state = registered ? mEnvironments->status(used) : QString();
    mChip->setText(unmade       ? text("Made on first use")
                   : registered ? state
                                : text("Not registered"));
    tint(mChip, unmade ? Tone::Good : statusTone(state), true);
    auto line = unmade ? text("Environment %1: SWMMVis makes it from its own Python the first "
                              "time Python is needed.")
                             .arg(used)
                : registered ? text("Environment %1: %2.").arg(used, state)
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
    // Sync is the accent button only while a check has found packages missing ("Needs sync").
    const bool missing = mSync->isEnabled() && state == QLatin1String("Needs sync");
    if (mSync->property("chromePrimary").toBool() != missing) {
        mSync->setProperty("chromePrimary", missing);
        mSync->style()->unpolish(mSync);
        mSync->style()->polish(mSync);
    }
    showRunButtons();
}

void WorkspacePanel::showFileActions()
{
    const auto path = selected();
    const QFileInfo info(path);
    mOpen->setEnabled(info.isFile());
    for (auto *button : std::as_const(mFileRuns))
        button->setEnabled(info.isFile() && path.endsWith(".py"));
    const bool workspace = QFileInfo(current()).isDir();
    mNewFile->setEnabled(workspace);
    mNewFolder->setEnabled(workspace);
    mRename->setEnabled(!path.isEmpty());
    mDelete->setEnabled(!path.isEmpty());
    mCopyPath->setEnabled(workspace);
    mReveal->setEnabled(workspace);
}

void WorkspacePanel::openFile(const QString &path)
{
    const auto suffix = QFileInfo(path).suffix();
    if (isText(suffix)) {
        mEditor->open(path);
        return;
    }
    if (isModel(suffix)) {
        auto *files = mHost ? qobject_cast<IModelFiles *>(mHost->lifetime()) : nullptr;
        QString why;
        if (!files)
            why = text("This SWMMVis cannot open a model for an extension; use File ▸ Open.");
        else if (files->openModelFile(path, &why))
            return;
        report(why);
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        report(text("No application opens %1.").arg(QDir::toNativeSeparators(path)));
}

void WorkspacePanel::create(bool folder)
{
    const auto target = selected().isEmpty() ? current() : selected();
    const QFileInfo info(target);
    const auto parent = info.isDir() ? target : info.absolutePath();
    bool ok = false;
    const auto name = QInputDialog::getText(this, folder ? text("New Folder") : text("New File"),
                                            text("Name:"), QLineEdit::Normal, {}, &ok)
                          .trimmed();
    if (!ok || name.isEmpty())
        return;
    QString why;
    const auto made = folder ? mWorkspaces->newFolder(parent, name, &why)
                             : mWorkspaces->newFile(parent, name, &why);
    if (made.isEmpty())
        report(why);
}

void WorkspacePanel::renameSelected()
{
    const auto path = selected();
    if (path.isEmpty())
        return;
    bool ok = false;
    const auto name = QInputDialog::getText(this, text("Rename"), text("New name:"),
                                            QLineEdit::Normal, QFileInfo(path).fileName(), &ok)
                          .trimmed();
    if (!ok || name.isEmpty() || name == QFileInfo(path).fileName())
        return;
    QString why;
    if (mWorkspaces->rename(path, name, &why).isEmpty())
        report(why);
}

void WorkspacePanel::deleteSelected()
{
    const auto path = selected();
    if (path.isEmpty())
        return;
    const auto answer = QMessageBox::question(
        this, text("Delete"),
        text("Move %1 to the %2?").arg(QFileInfo(path).fileName(), trashName()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    QString trashed, why;
    if (!mWorkspaces->moveToTrash(path, &trashed, &why)) {
        report(why);
        return;
    }
    setProperty("lastTrashed", trashed); // Where the trash keeps it, for whoever needs it back.
}

void WorkspacePanel::report(const QString &why)
{
    if (!why.isEmpty() && mSession)
        mSession->writeLine("error", why);
}

void WorkspacePanel::runConfiguration(const QVariantMap &configuration)
{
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
        showRunButtons();
    } else if (configuration["kind"] == "coupling")
        mRuns->startCoupling(configuration, nullptr);
    else
        mRuns->start(configuration["script"].toString(), configuration["mode"].toString(),
                     configuration["arguments"].toStringList());
}

void WorkspacePanel::setParticipants(Participants *participants)
{
    mParticipants = participants;
    if (participants)
        connect(participants, &Participants::changed, this, &WorkspacePanel::showRunButtons);
    showRunButtons();
}

void WorkspacePanel::showRunButtons()
{
    const auto folder = current();
    const bool enabled =
        !folder.isEmpty() && mWorkspaces->isTrusted(folder) && mRuns && mRuns->state() == "idle";
    for (auto *button : mRunRows->findChildren<QPushButton *>()) {
        const auto configuration = button->property("configuration").toMap();
        button->setEnabled(enabled);
        if (configuration["kind"] != "participant") {
            button->setText(text("Run"));
            button->setToolTip(text("Run %1").arg(configuration["name"].toString()));
            continue;
        }
        const auto model = mParticipants
                               ? mParticipants->attachedModel(configuration["tool"].toString())
                               : QString();
        button->setText(model.isEmpty() ? text("Attach") : text("Detach"));
        button->setToolTip(model.isEmpty()
                               ? text("Attach it to the active model: it takes part in each run "
                                      "you start")
                               : text("Attached to %1; Detach stops calling it").arg(model));
    }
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
    return Qt::RightDockWidgetArea;
}

QWidget *WorkspacePanelFactory::create(ExtensionHost *host)
{
    if (!mWorkspaces || !mController || !mRuns || !mSession || !mEditor)
        return nullptr;
    auto *panel =
        new WorkspacePanel(host, mWorkspaces, mController, mRuns, mSession, mEditor, mName);
    panel->setParticipants(mParticipants);
    return panel;
}
}
