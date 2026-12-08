/**
 * @file PythonStatusItem.cpp
 * @brief The status bar item "Python 3.13 · environment <name>".
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "PythonStatusItem.hpp"
#include "EnvironmentModel.hpp"
#include "PythonSession.hpp"
#include "PythonStatusText.hpp"
#include "WorkspaceModel.hpp"

#include <sdk/IStatusBarItems.hpp>

namespace SwmmvisAutomation
{
PythonStatusItem::PythonStatusItem(OpenSWMM::Sdk::IStatusBarItems *items, PythonSession *session,
                                   EnvironmentModel *environments, WorkspaceModel *workspaces,
                                   QObject *parent)
    : QObject(parent), mItems(items), mSession(session), mEnvironments(environments),
      mWorkspaces(workspaces)
{
    connect(session, &PythonSession::changed, this, &PythonStatusItem::update);
    connect(environments, &EnvironmentModel::changed, this, &PythonStatusItem::update);
    connect(workspaces, &WorkspaceModel::changed, this, &PythonStatusItem::update);
    update();
}

void PythonStatusItem::update()
{
    if (!mSession || !mEnvironments || !mWorkspaces)
        return;
    const auto status =
        pythonStatusText(mSession->state(), mSession->environment(), mSession->reason(),
                         mWorkspaces->projectEnvironment(), mEnvironments->defaultEnvironment(),
                         mEnvironments->restartReason());
    mItems->setStatusBarItem(QStringLiteral("python"), status.text, status.tip);
}
}
