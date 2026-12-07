/**
 * @file PythonStatusText.cpp
 * @brief The status bar's Python item; see PythonStatusText.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "PythonStatusText.hpp"

#include <QCoreApplication>
#include <QRegularExpression>

namespace SwmmvisAutomation
{
namespace
{
/** @brief The item's words, in the translation context they had in PythonStatusItem. */
QString tr(const char *text)
{
    return QCoreApplication::translate("SwmmvisAutomation::PythonStatusItem", text);
}
}

PythonStatusText pythonStatusText(const QString &state, const QString &sessionEnvironment,
                                  const QString &reason, const QString &projectEnvironment,
                                  const QString &defaultEnvironment, const QString &restartReason)
{
    const bool running = state == QLatin1String("running");
    // Where Python runs, or where it will start: the open project's environment, else the default.
    const auto name = running                        ? sessionEnvironment
                      : projectEnvironment.isEmpty() ? defaultEnvironment
                                                     : projectEnvironment;
    const auto where = tr("the environment %1").arg(name);
    QString tip;
    if (state == QLatin1String("disabled"))
        tip = tr("Python cannot start: %1").arg(reason);
    else if (!running)
        tip = tr("Python has not started yet. It starts in %1 the first time a script, a tool "
                 "or the console needs it.")
                  .arg(where);
    else {
        tip = tr("Python runs in %1.").arg(where);
        if (!restartReason.isEmpty())
            tip += '\n' + restartReason;
    }
    return {tr("Python %1 · environment %2").arg(basePythonVersion(), name), tip};
}

QString basePythonVersion()
{
    static const auto version = QRegularExpression(QStringLiteral("python(\\d+\\.\\d+)"))
                                    .match(QStringLiteral(SWMMVIS_SITE_RELATIVE))
                                    .captured(1);
    return version;
}
}
