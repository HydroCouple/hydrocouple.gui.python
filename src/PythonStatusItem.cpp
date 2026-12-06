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
#include "WorkspaceModel.hpp"

#include <sdk/IStatusBarItems.hpp>

#include <QRegularExpression>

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

QString PythonStatusItem::pythonVersion()
{
    static const auto version = QRegularExpression(QStringLiteral("python(\\d+\\.\\d+)"))
                                    .match(QStringLiteral(SWMMVIS_SITE_RELATIVE))
                                    .captured(1);
    return version;
}

void PythonStatusItem::update()
{
    if (!mSession || !mEnvironments || !mWorkspaces)
        return;
    const auto state = mSession->state();
    const bool running = state == QLatin1String("running");
    // Where Python runs, or where it will start: the open project's environment, else the default.
    auto name = mSession->environment();
    if (!running) {
        const auto project = mWorkspaces->projectEnvironment();
        name = project.isEmpty() ? mEnvironments->defaultEnvironment() : project;
    }
    const auto where = name == EnvironmentModel::base() ? tr("SWMMVis's own Python (base)")
                                                        : tr("the environment %1").arg(name);
    QString tip;
    if (state == QLatin1String("disabled"))
        tip = tr("Python cannot start: %1").arg(mSession->reason());
    else if (!running)
        tip = tr("Python has not started yet. It starts in %1 the first time a script, a tool "
                 "or the console needs it.")
                  .arg(where);
    else {
        tip = tr("Python runs in %1.").arg(where);
        if (mEnvironments->restartRequired())
            tip += '\n' + mEnvironments->restartReason();
    }
    mItems->setStatusBarItem(QStringLiteral("python"),
                             tr("Python %1 · environment %2").arg(pythonVersion(), name), tip);
}
}
