/**
 * @file PythonStatusText.hpp
 * @brief What the status bar's Python item says: the base's version and the environment Python
 * runs in, or will start in, with a tip that says which and why.
 * @details Pure functions of the session's and the models' state, so the wording is tested
 * without a session; PythonStatusItem reads that state and shows the result.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QString>

namespace SwmmvisAutomation
{
/** @brief The Python item's text and tip. */
struct PythonStatusText {
    QString text; ///< `Python <version> · environment <name>`.
    QString tip;
};

/**
 * @brief The Python item for one state of the session.
 * @param[in] state The session's state: `running`, `disabled` or `not-started`.
 * @param[in] sessionEnvironment The environment Python runs in; read while it runs.
 * @param[in] reason Why Python cannot start; read while it is disabled.
 * @param[in] projectEnvironment The open project's workspace binding; empty when none.
 * @param[in] defaultEnvironment The default environment.
 * @param[in] restartReason Why Python needs a restart; empty when it does not. Shown while it runs.
 * @return The environment Python runs in, while it runs; otherwise where it will start: the
 * project's environment, else the default.
 */
PythonStatusText pythonStatusText(const QString &state, const QString &sessionEnvironment,
                                  const QString &reason, const QString &projectEnvironment,
                                  const QString &defaultEnvironment, const QString &restartReason);

/** @brief The base runtime's version, such as 3.13, read from its pinned site-packages path
 * (`lib/python3.13/site-packages`). Environments are made from the base, so share it. */
QString basePythonVersion();
}
