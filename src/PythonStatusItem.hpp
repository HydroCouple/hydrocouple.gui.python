/**
 * @file PythonStatusItem.hpp
 * @brief The status bar item "Python 3.13 · environment <name>": a view of the session and the
 * environments.
 * @details Before Python starts, the item names the environment Python will start in (the open
 * project's, else the default) and its tooltip says Python has not started. Once Python runs, it
 * names the environment Python runs in; when a new default needs a restart, the tooltip adds
 * EnvironmentModel's restart reason, which names the new choice. When Python is disabled, the
 * tooltip gives the reason. The host shows the item through IStatusBarItems (SDK 1.13) and
 * removes it when the plugin stops.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QObject>
#include <QPointer>

namespace OpenSWMM::Sdk
{
class IStatusBarItems;
}

namespace SwmmvisAutomation
{
class EnvironmentModel;
class PythonSession;
class WorkspaceModel;

/** @brief Keeps the Python item in the status bar up to date; GUI thread. */
class PythonStatusItem final : public QObject
{
    Q_OBJECT
public:
    /** @brief Show the item now and follow the session, the environments and the workspaces.
     * @param[in] items The host's status bar items; valid for this object's life.
     * @param[in] session The plugin's Python session.
     * @param[in] environments The environments and the default.
     * @param[in] workspaces The workspaces, for the environment an open project names.
     * @param[in] parent Owner. */
    PythonStatusItem(OpenSWMM::Sdk::IStatusBarItems *items, PythonSession *session,
                     EnvironmentModel *environments, WorkspaceModel *workspaces,
                     QObject *parent = nullptr);
    /** @brief The base runtime's version, such as 3.13, read from its pinned site-packages path
     * (`lib/python3.13/site-packages`). Environments are made from the base, so share it. */
    static QString pythonVersion();

private:
    void update();

    OpenSWMM::Sdk::IStatusBarItems *mItems;
    QPointer<PythonSession> mSession;
    QPointer<EnvironmentModel> mEnvironments;
    QPointer<WorkspaceModel> mWorkspaces;
};
}
