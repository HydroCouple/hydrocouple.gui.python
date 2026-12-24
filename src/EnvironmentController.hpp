/**
 * @file EnvironmentController.hpp
 * @brief Operations on Python environments: create, clone, packages, check, repair, remove.
 * @details Each operation is an ExtensionHost job that runs the base interpreter,
 * `python -I -B -u -m swmmvis._envtool ...`, in a child process, so it never touches the embedded
 * interpreter. Its output goes to the Python Console channel `env:<name>` and, when it ends, to
 * `<environment>/.swmmvis/logs/<UTC time>-<operation>.log` (not for remove, which deletes that
 * folder). After every operation but remove, the tool's `status` check updates the
 * EnvironmentModel. One operation runs at a time; another is refused while busy. When SWMMVis is
 * offline, pip installs from SWMMVis's own wheels and the files given only. When the host has
 * IProcessNetworkSettings, pip gets the proxy SWMMVis uses for the package index
 * (`HTTP(S)_PROXY`, or `ALL_PROXY` for SOCKS5); an older host leaves the proxy variables SWMMVis
 * started with. Each operation's first line says which. pip reads the environment's own
 * configuration, which pins the protected packages: `PIP_CONFIG_FILE` is not passed on. A failed
 * operation is reported in Output. Sync installs a workspace's `requirements.txt` into its
 * environment, only when the workspace is trusted: pip can run code its requirements name.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QObject>
#include <QString>
#include <QStringList>

class QProcessEnvironment;

namespace OpenSWMM::Sdk
{
class IJob;
class ExtensionHost;
}

namespace SwmmvisAutomation
{
class ConsoleModel;
class EnvironmentModel;
class WorkspaceModel;

/** @brief Runs environment operations; GUI thread. */
class EnvironmentController final : public QObject
{
    Q_OBJECT
    /** @brief True while an operation runs. */
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    /** @brief What the running operation does, as "Installing into alpha…"; empty when idle. */
    Q_PROPERTY(QString activity READ activity NOTIFY changed)
    /** @brief Whether cancel() can stop the running operation. Package operations and checks can.
     * Making, cloning, repairing and removing an environment cannot: a half-made or half-removed
     * folder is worse than the wait. */
    Q_PROPERTY(bool cancelable READ cancelable NOTIFY changed)
public:
    /** @brief Create the controller. @param[in] host Borrowed host. @param[in] model Environments.
     * @param[in] console Channels for operation output. @param[in] parent Owner. */
    EnvironmentController(OpenSWMM::Sdk::ExtensionHost *host, EnvironmentModel *model,
                          ConsoleModel *console, QObject *parent = nullptr);
    bool busy() const { return mBusy; }
    QString activity() const { return mActivity; }
    bool cancelable() const { return mBusy && mCancelable && !mCanceling; }
    /** @brief Ask the application to stop the running operation. Its tool is ended, the channel
     * says "Canceled." and the environment is checked again, as pip may have changed it.
     * @return False when nothing cancelable runs or the application refuses. */
    Q_INVOKABLE bool cancel();
    /** @brief Show the Python Console's channel of the running operation, or of the last one. */
    Q_INVOKABLE void showLog();
    /** @brief Workspaces for syncWorkspace(). @param[in] workspaces Borrowed; outlives this. */
    void setWorkspaces(WorkspaceModel *workspaces) { mWorkspaces = workspaces; }
    /** @brief `<EnvironmentModel::defaultRoot>/<name>`, or `<folder>/<name>` when the environment
     * variable SWMMVIS_PYTHON_ENVIRONMENTS names a folder (the in-app tests use their run folder). */
    static QString defaultFolder(const QString &name);
    /** @brief Make the environment `default` from the base now and register it, so Python never
     * runs in the base. A folder that already is an environment (a reset registry, or one made by
     * another SWMMVis) is repaired, not replaced. GUI thread; blocks while the base makes it (a
     * `venv` without pip: well under a second). The model calls it through prepare().
     * @param[out] why The reason when it cannot be made. @return True when it was made. */
    bool makeDefault(QString *why);
    /** @brief Make a new environment from the base and register it.
     * @param[in] name New name. @param[in] folder Empty or missing folder; empty for the default.
     * @return True when the operation started; otherwise Output says why. */
    Q_INVOKABLE bool create(const QString &name, const QString &folder = {});
    /** @brief Make a new environment with the packages of a registered one. */
    Q_INVOKABLE bool clone(const QString &source, const QString &name, const QString &folder = {});
    /** @brief `pip install` a requirement (`name`, `name==version`) or a wheel file. */
    Q_INVOKABLE bool install(const QString &name, const QString &requirement);
    /** @brief `pip install --upgrade` a package. */
    Q_INVOKABLE bool upgrade(const QString &name, const QString &package);
    /** @brief `pip uninstall` a package; the tool refuses a protected one. */
    Q_INVOKABLE bool uninstall(const QString &name, const QString &package);
    /** @brief List the environment's own packages in its console channel. */
    Q_INVOKABLE bool listPackages(const QString &name);
    /** @brief Check an environment's status.
     * @param[in] requirements A `requirements.txt` it must satisfy, else "Needs sync"; optional. */
    Q_INVOKABLE bool refresh(const QString &name, const QString &requirements = {});
    /** @brief Install a workspace's `requirements.txt` into the workspace's environment. Refused
     * when the workspace is not trusted, has no `requirements.txt` or uses SWMMVis's own Python. */
    Q_INVOKABLE bool syncWorkspace(const QString &folder);
    /** @brief Make an environment use this base again and pin the protected packages again. */
    Q_INVOKABLE bool repair(const QString &name);
    /** @brief Delete a registered environment's folder and forget it. Refused for the
     * environment Python runs in. Ask the user first: this deletes files. */
    Q_INVOKABLE bool remove(const QString &name);
    /** @brief Check, one after another, the environments not checked in this session. */
    void refreshUnchecked();

signals:
    /** @brief A property changed. */
    void changed();

private:
    bool known(const QString &name) const;
    bool offline() const;
    /** @brief Put SWMMVis's proxy for the package index into environment.
     * @return The network an operation uses, for its first line. */
    QString applyNetwork(QProcessEnvironment *environment) const;
    bool launch(const QString &name, const QString &folder, const QString &operation,
                const QStringList &arguments, const QString &requirements = {});
    void refuse(const QString &text) const;
    void checkNext();

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    EnvironmentModel *mModel = nullptr;
    ConsoleModel *mConsole = nullptr;
    WorkspaceModel *mWorkspaces = nullptr;
    bool mBusy = false;
    QString mActivity;                   ///< What the running operation does; empty when idle.
    QString mChannel;                    ///< The console channel of the running or last operation.
    OpenSWMM::Sdk::IJob *mJob = nullptr; ///< The running operation's job; borrowed from the host.
    bool mCancelable = false;            ///< Whether the running operation may be canceled.
    bool mCanceling = false;             ///< cancel() was accepted for the running operation.
    QStringList mChecks; ///< Environments refreshUnchecked() has still to check.
};
}
