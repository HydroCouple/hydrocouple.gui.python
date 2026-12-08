/**
 * @file WorkspaceModel.hpp
 * @brief The folders scripts live in: open projects' workspaces, the user workspace, added folders.
 * @details One model for every view of workspaces (the Workspace dock now, the editor later).
 * A workspace is a folder. Its optional `swmmvis-workspace.json` gives a `name`, an `environment`
 * and run configurations (`runs`): a script's (`name`, `script` relative to the folder, `mode`,
 * `arguments`), a coupling run's (`"kind": "coupling"`, `name`, `driver`, `models` mapping
 * roles to `.inp` files, `interval` in seconds, `parameters`, `mode`, isolated by default), or a
 * run participant's (`"kind": "participant"`, `name`, `driver` defining `participant(config)`,
 * `interval` in simulated seconds, 0 by default, `parameters`).
 * Kinds:
 * - `project`: one per open project, `<project directory>/scripts` unless the project's data for
 *   this plugin names another `folder`. Its environment binding is in the same data
 *   (`environment`), which the `.oswp` saves.
 * - `user`: `<application data>/python/workspace`; always trusted.
 * - `added`: folders the user added (plugin setting `workspaces`).
 *
 * The bindings of the user workspace and added folders are in the plugin setting
 * `workspaceEnvironments`. A workspace without a binding uses its json's `environment`, else the
 * default environment. Trust is the plugin setting `trustedWorkspaces`, a list of canonical
 * folder paths kept by the user and never by the project, so a project from elsewhere arrives
 * untrusted. An untrusted workspace can be browsed and edited; its scripts do not run and its
 * requirements are not installed.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QAbstractTableModel>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <QVariantList>

namespace OpenSWMM::Sdk
{
class ExtensionHost;
}

namespace SwmmvisAutomation
{
class EnvironmentModel;

/** @brief Workspaces, their bindings and trust; GUI thread. */
class WorkspaceModel final : public QAbstractTableModel
{
    Q_OBJECT
public:
    /** @brief Table columns. Qt::UserRole on any column is the folder. */
    enum Column { Name, Kind, Folder, Environment, Trust, ColumnCount };
    /** @brief Create the model and follow projects opening and closing.
     * @param[in] host Borrowed host. @param[in] environments Environments bindings name.
     * @param[in] parent Owner. */
    WorkspaceModel(OpenSWMM::Sdk::ExtensionHost *host, EnvironmentModel *environments,
                   QObject *parent = nullptr);
    /** @brief `<application data>/python/workspace`. */
    static QString userFolder();
    /** @brief Lowercase letters and digits joined by single hyphens, as tool ids use them. */
    static QString slug(const QString &text);
    EnvironmentModel *environments() const { return mEnvironments; }

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    /** @brief The workspaces' folders, in row order: projects, the user workspace, added. */
    Q_INVOKABLE QStringList folders() const;
    /** @brief `project`, `user` or `added`; empty when folder is not a workspace. */
    Q_INVOKABLE QString kind(const QString &folder) const;
    /** @brief The workspace's name: its json's `name`, else by kind; empty when not listed. */
    Q_INVOKABLE QString name(const QString &folder) const;
    /** @brief The stored binding: an environment name, or empty for none. */
    Q_INVOKABLE QString environment(const QString &folder) const;
    /** @brief The environment the workspace uses: its binding, its json's, or the default. */
    Q_INVOKABLE QString effectiveEnvironment(const QString &folder) const;
    /** @brief Bind a workspace to a registered environment, `default` before it is made, or
     * (empty) none; never the base. @return False for an unknown workspace or environment. */
    Q_INVOKABLE bool setEnvironment(const QString &folder, const QString &name);
    Q_INVOKABLE bool isTrusted(const QString &folder) const;
    /** @brief Trust a listed workspace: its scripts may run and its requirements be installed. */
    Q_INVOKABLE void trust(const QString &folder);
    /** @brief Stop trusting a workspace; the user workspace is always trusted. */
    Q_INVOKABLE void distrust(const QString &folder);
    /** @brief The innermost workspace holding path; empty when none does. */
    Q_INVOKABLE QString workspaceOf(const QString &path) const;
    /** @brief A workspace's run configurations: maps of `name`, `kind` (`script`, `coupling` or
     * `participant`), `script` (absolute; a coupling run's or participant's driver), `mode` and
     * `arguments`; a coupling run's also have `models` (role → absolute `.inp`), `interval`,
     * `parameters`, `workspace` and `tool`, its Analysis Toolbox id
     * `py.coupling.<workspace slug>.<name slug>`; a participant's have `interval`, `parameters`,
     * `workspace` and `tool` (`py.participant.<workspace slug>.<name slug>`). */
    Q_INVOKABLE QVariantList runConfigurations(const QString &folder) const;
    /** @brief Add an existing folder as a workspace. @return False if it is missing or listed. */
    Q_INVOKABLE bool addFolder(const QString &folder);
    /** @brief Forget an added folder, its binding and its trust; deletes nothing. */
    Q_INVOKABLE bool removeFolder(const QString &folder);
    /** @brief Read the projects, settings and every `swmmvis-workspace.json` again. */
    Q_INVOKABLE void refresh();
    /** @brief Create an empty file in a folder of a workspace.
     * @param[in] folder The workspace, or a folder inside it. @param[in] name A file name: not
     * empty, `.` or `..`, and without separators. @param[out] why Why not, ready for Output.
     * @return The new file's path; empty when refused or when name exists. */
    QString newFile(const QString &folder, const QString &name, QString *why = nullptr);
    /** @brief Create a folder in a folder of a workspace; arguments and result as newFile(). */
    QString newFolder(const QString &folder, const QString &name, QString *why = nullptr);
    /** @brief Rename a file or folder inside a workspace, within its folder; never the workspace.
     * @param[in] path The file or folder. @param[in] name Its new name, as for newFile().
     * @param[out] why Why not. @return The new path; empty when refused or when name exists. */
    QString rename(const QString &path, const QString &name, QString *why = nullptr);
    /** @brief Move a file or folder inside a workspace to the trash; never deletes it, never the
     * workspace itself. @param[in] path The file or folder. @param[out] trashed Where the trash
     * keeps it. @param[out] why Why not. @return True when moved. */
    bool moveToTrash(const QString &path, QString *trashed = nullptr, QString *why = nullptr);
    /** @brief The project of a project workspace; null for other workspaces. */
    QUuid projectOf(const QString &folder) const;
    /** @brief The binding of the first open project's workspace; empty when it has none. */
    QString projectEnvironment() const;
    /** @brief Whether script may run, and in which environment when it runs in a child process.
     * @param[out] environment The workspace's environment; empty when no workspace holds script.
     * @param[out] why Why not, ready for Output. */
    bool checkRun(const QString &script, QString *environment, QString *why) const;

signals:
    /** @brief Workspaces, bindings or trust changed. */
    void changed();

private:
    struct Entry {
        QString folder;
        QString kind;
        QString name;
        QString environment; ///< Stored binding.
        QString declared;    ///< The json's environment.
        QVariantList runs;
        QUuid project; ///< For a project workspace.
    };
    int rowOf(const QString &folder) const;
    /** @brief Whether path is the workspace, or inside it, when within is false; strictly inside
     * it when true. Sets why otherwise. */
    bool inWorkspace(const QString &path, bool within, QString *why) const;
    QStringList trusted() const;
    void announce(int row);

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    EnvironmentModel *mEnvironments = nullptr;
    QList<Entry> mEntries;
};
}
