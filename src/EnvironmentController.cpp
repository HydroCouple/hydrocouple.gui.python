/**
 * @file EnvironmentController.cpp
 * @brief Environment operations as jobs; see EnvironmentController.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EnvironmentController.hpp"
#include "ConsoleModel.hpp"
#include "EnvironmentModel.hpp"
#include "WorkspaceModel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IActivityControls.hpp>
#include <sdk/INetworkPolicy.hpp>
#include <sdk/IProcessNetworkSettings.hpp>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <functional>
#include <memory>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
/** @brief Run `python -m swmmvis._envtool arguments` on a job worker.
 * @param[in] echo Receives each output line, as it comes when output is null.
 * @param[out] output When given, receives standard output; standard error goes to echo.
 * @return The exit code, or -1 when it did not start or did not exit normally. */
int runTool(const QString &python, const QProcessEnvironment &environment,
            const QStringList &arguments, IJobContext &context,
            const std::function<void(const QString &)> &echo, QByteArray *output)
{
    const auto lines = [&echo](const QByteArray &text) {
        for (const auto &line : QString::fromUtf8(text).split('\n', Qt::SkipEmptyParts))
            echo(line.endsWith('\r') ? line.chopped(1) : line);
    };
    QProcess process;
    process.setProcessEnvironment(environment);
    process.setProcessChannelMode(output ? QProcess::SeparateChannels : QProcess::MergedChannels);
    process.start(python, QStringList{"-I", "-B", "-u", "-m", "swmmvis._envtool"} + arguments);
    if (!process.waitForStarted(30000)) {
        echo(QObject::tr("Cannot start %1: %2").arg(python, process.errorString()));
        return -1;
    }
    QElapsedTimer stopping;
    while (process.state() != QProcess::NotRunning) {
        process.waitForFinished(50);
        while (!output && process.canReadLine())
            lines(process.readLine());
        if (context.isCancelled() && !stopping.isValid()) {
            process.terminate();
            stopping.start();
        } else if (stopping.isValid() && stopping.elapsed() > 2000) {
            process.kill();
        }
    }
    if (output) {
        *output = process.readAllStandardOutput();
        lines(process.readAllStandardError());
    } else {
        lines(process.readAll());
    }
    return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
}

/** @brief What an operation does to an environment, for the progress line. */
QString activityText(const QString &operation, const QString &name)
{
    const auto text = [](const char *source) {
        return QCoreApplication::translate("SwmmvisAutomation::EnvironmentController", source);
    };
    const QString phrase = operation == "create"      ? text("Creating %1…")
                           : operation == "clone"     ? text("Cloning into %1…")
                           : operation == "install"   ? text("Installing into %1…")
                           : operation == "upgrade"   ? text("Upgrading in %1…")
                           : operation == "uninstall" ? text("Uninstalling from %1…")
                           : operation == "list"      ? text("Listing the packages of %1…")
                           : operation == "sync"      ? text("Syncing %1…")
                           : operation == "repair"    ? text("Repairing %1…")
                           : operation == "remove"    ? text("Removing %1…")
                                                      : text("Checking %1…");
    return phrase.arg(name);
}

/** @brief A job context for a tool run on the GUI thread, which nothing cancels. */
class NowContext final : public IJobContext
{
public:
    bool isCancelled() const override { return false; }
    void setProgress(double, const QString &) override {}
    void postToMainThread(std::function<void()> callback) override { callback(); }
};
}

EnvironmentController::EnvironmentController(ExtensionHost *host, EnvironmentModel *model,
                                             ConsoleModel *console, QObject *parent)
    : QObject(parent), mHost(host), mModel(model), mConsole(console)
{
    mModel->setMaker(
        [guard = QPointer(this)](QString *why) { return guard && guard->makeDefault(why); });
}

QString EnvironmentController::defaultFolder(const QString &name)
{
    const auto root = qEnvironmentVariable("SWMMVIS_PYTHON_ENVIRONMENTS");
#ifdef Q_OS_WIN
    const bool windows = true;
#else
    const bool windows = false;
#endif
    return (root.isEmpty()
                ? EnvironmentModel::defaultRoot(
                      windows, QDir::fromNativeSeparators(qEnvironmentVariable("LOCALAPPDATA")),
                      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                : root) +
           "/" + name;
}

bool EnvironmentController::makeDefault(QString *why)
{
    const auto name = EnvironmentModel::madeOnFirstUse();
    const auto registered = mModel->path(name);
    const auto folder = registered.isEmpty() ? QDir::cleanPath(defaultFolder(name)) : registered;
    const auto operation = QFileInfo::exists(folder + "/pyvenv.cfg") ? QStringLiteral("repair")
                                                                     : QStringLiteral("create");
    const auto channel = "env:" + name;
    mConsole->addChannel(channel, channel);
    QStringList lines;
    const auto echo = [&](const QString &line) {
        lines << line;
        mConsole->append(channel, line);
    };
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove("PIP_CONFIG_FILE");
    const auto started = QDateTime::currentDateTimeUtc();
    echo("$ python -m swmmvis._envtool " + operation + ' ' + folder);
    NowContext context;
    const int exit =
        runTool(mModel->basePython(), environment, {operation, folder}, context, echo, nullptr);
    if (QDir(folder).exists()) {
        const auto logs = folder + "/.swmmvis/logs";
        QDir().mkpath(logs);
        QFile log(logs + "/" + started.toString("yyyyMMdd'T'HHmmss'Z'") + "-" + operation + ".log");
        if (log.open(QIODevice::WriteOnly | QIODevice::Text))
            log.write((lines.join('\n') + tr("\nexit %1\n").arg(exit)).toUtf8());
    }
    if (exit != 0) {
        *why = tr("making it from SWMMVis's Python failed (exit %1); the Python Console channel %2 "
                  "shows why")
                   .arg(exit)
                   .arg(channel);
        return false;
    }
    if (registered.isEmpty() && !mModel->add(name, folder)) {
        *why = tr("it could not be registered");
        return false;
    }
    mHost->console()->append("info", tr("Made the environment %1 from SWMMVis's own Python in %2. "
                                        "Python runs there; SWMMVis's own Python stays as shipped.")
                                         .arg(name, QDir::toNativeSeparators(folder)));
    return true;
}

bool EnvironmentController::create(const QString &name, const QString &folder)
{
    QString why;
    if (!mModel->isNewName(name, &why)) {
        refuse(why);
        return false;
    }
    const auto target = QDir::cleanPath(folder.isEmpty() ? defaultFolder(name) : folder);
    return launch(name, target, "create", {"create", target});
}

bool EnvironmentController::clone(const QString &source, const QString &name, const QString &folder)
{
    QString why;
    if (!known(source))
        return false;
    if (!mModel->isNewName(name, &why)) {
        refuse(why);
        return false;
    }
    const auto target = QDir::cleanPath(folder.isEmpty() ? defaultFolder(name) : folder);
    QStringList arguments{"clone", mModel->path(source), target};
    if (offline())
        arguments << "--offline";
    return launch(name, target, "clone", arguments);
}

bool EnvironmentController::install(const QString &name, const QString &requirement)
{
    if (!known(name))
        return false;
    QStringList arguments{"pip", mModel->path(name)};
    if (offline())
        arguments << "--offline";
    return launch(name, mModel->path(name), "install",
                  arguments + QStringList{"--", "install", requirement});
}

bool EnvironmentController::upgrade(const QString &name, const QString &package)
{
    if (!known(name))
        return false;
    QStringList arguments{"pip", mModel->path(name)};
    if (offline())
        arguments << "--offline";
    return launch(name, mModel->path(name), "upgrade",
                  arguments + QStringList{"--", "install", "--upgrade", package});
}

bool EnvironmentController::uninstall(const QString &name, const QString &package)
{
    if (!known(name))
        return false;
    return launch(name, mModel->path(name), "uninstall",
                  {"pip", mModel->path(name), "--", "uninstall", "--yes", package});
}

bool EnvironmentController::listPackages(const QString &name)
{
    if (!known(name))
        return false;
    return launch(name, mModel->path(name), "list",
                  {"pip", mModel->path(name), "--", "list", "--local"});
}

bool EnvironmentController::refresh(const QString &name, const QString &requirements)
{
    return known(name) && launch(name, mModel->path(name), "check", {}, requirements);
}

bool EnvironmentController::syncWorkspace(const QString &folder)
{
    const auto native = QDir::toNativeSeparators(folder);
    if (!mWorkspaces || !mWorkspaces->isTrusted(folder)) {
        refuse(tr("the workspace %1 is not trusted, so its requirements were not installed. Trust "
                  "it in the Workspace dock first.")
                   .arg(native));
        return false;
    }
    const auto requirements = QDir(folder).filePath("requirements.txt");
    if (!QFileInfo::exists(requirements)) {
        refuse(tr("the workspace %1 has no requirements.txt to install.").arg(native));
        return false;
    }
    const auto name = mWorkspaces->effectiveEnvironment(folder);
    if (!known(name))
        return false;
    QStringList arguments{"sync", mModel->path(name), requirements};
    if (offline())
        arguments << "--offline";
    return launch(name, mModel->path(name), "sync", arguments, requirements);
}

bool EnvironmentController::repair(const QString &name)
{
    return known(name) &&
           launch(name, mModel->path(name), "repair", {"repair", mModel->path(name)});
}

bool EnvironmentController::remove(const QString &name)
{
    if (!known(name))
        return false;
    if (name == mModel->activeEnvironment()) {
        refuse(tr("Python runs in the environment %1 until SWMMVis restarts; it cannot be removed "
                  "now.")
                   .arg(name));
        return false;
    }
    const auto folder = mModel->path(name);
    if (!QFileInfo::exists(folder + "/pyvenv.cfg")) {
        // Nothing there is an environment: forget the entry and delete nothing.
        mModel->remove(name);
        mHost->console()->append("info", tr("Forgot the environment %1: %2 is not an environment.")
                                             .arg(name, QDir::toNativeSeparators(folder)));
        return true;
    }
    return launch(name, folder, "remove", {"remove", folder});
}

void EnvironmentController::refreshUnchecked()
{
    mChecks = mModel->unchecked();
    mChecks.removeAll(EnvironmentModel::base());
    checkNext();
}

void EnvironmentController::checkNext()
{
    while (!mBusy && !mChecks.isEmpty())
        refresh(mChecks.takeFirst());
}

bool EnvironmentController::known(const QString &name) const
{
    if (name != EnvironmentModel::base() && mModel->names().contains(name))
        return true;
    refuse(name == EnvironmentModel::base()
               ? tr("SWMMVis's own Python cannot be changed; make an environment from it instead.")
               : tr("There is no environment named %1.").arg(name));
    return false;
}

bool EnvironmentController::offline() const
{
    return !mHost->network()->allowed(QUrl(QStringLiteral("https://pypi.org/simple/")));
}

QString EnvironmentController::applyNetwork(QProcessEnvironment *environment) const
{
    auto text = offline() ? tr("offline (local files only)") : tr("online");
    auto *process = qobject_cast<IProcessNetworkSettings *>(mHost->lifetime());
    if (!process)
        return text + tr("; proxy from the environment SWMMVis started with");
    const auto proxy =
        process->processNetworkSettings(QUrl(QStringLiteral("https://pypi.org/simple/"))).proxy;
    // Python's urllib reads lower-case names first, so set both spellings.
    const QStringList names =
        proxy.startsWith(QLatin1String("socks5://"))
            ? QStringList{"ALL_PROXY", "all_proxy"}
            : QStringList{"HTTP_PROXY", "http_proxy", "HTTPS_PROXY", "https_proxy"};
    for (const auto &name : proxy.isEmpty() ? QStringList() : names)
        environment->insert(name, proxy);
    return text + tr("; proxy %1").arg(proxy.isEmpty() ? tr("none") : proxy);
}

void EnvironmentController::refuse(const QString &text) const
{
    mHost->console()->append("warning", tr("Python environments: %1").arg(text));
}

bool EnvironmentController::launch(const QString &name, const QString &folder,
                                   const QString &operation, const QStringList &arguments,
                                   const QString &requirements)
{
    if (mBusy) {
        refuse(tr("another operation is running; try again when it ends."));
        return false;
    }
    const auto channel = "env:" + name;
    mConsole->addChannel(channel, channel);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove("PIP_CONFIG_FILE");
    const auto network = applyNetwork(&environment);
    struct Outcome {
        int exit = 0;
        QStringList lines;
        QJsonObject status;
    };
    auto outcome = std::make_shared<Outcome>();
    auto *console = mConsole;
    const auto python = mModel->basePython();
    const bool check = operation != "remove";
    const auto started = QDateTime::currentDateTimeUtc();
    QStringList statusArguments{"status", folder};
    if (!requirements.isEmpty())
        statusArguments << "--requirements" << requirements;
    const auto work = [outcome, console, channel, python, environment, network, folder, arguments,
                       check, statusArguments](IJobContext &context) {
        const auto echo = [&](const QString &line) {
            outcome->lines << line;
            console->append(channel, line);
        };
        if (!arguments.isEmpty()) {
            echo(tr("Network: %1").arg(network));
            echo("$ python -m swmmvis._envtool " + arguments.join(' '));
            outcome->exit = runTool(python, environment, arguments, context, echo, nullptr);
        }
        if (!check || context.isCancelled() || !QFileInfo::exists(folder + "/pyvenv.cfg"))
            return;
        QByteArray json;
        runTool(python, environment, statusArguments, context, echo, &json);
        outcome->status = QJsonDocument::fromJson(json).object();
        const auto reasons = outcome->status["reasons"].toVariant().toStringList();
        echo(reasons.isEmpty()
                 ? tr("Status: %1").arg(outcome->status["status"].toString())
                 : tr("Status: %1: %2")
                       .arg(outcome->status["status"].toString(), reasons.join("; ")));
    };
    const auto finished = [guard = QPointer(this), outcome, name, folder, operation, channel,
                           started](bool ok, const QString &error) {
        if (!guard)
            return;
        auto *self = guard.data();
        if (!ok) {
            outcome->exit = -1;
            outcome->lines << error;
            self->mConsole->append(channel, error);
        }
        if (outcome->exit == 0 && (operation == "create" || operation == "clone"))
            self->mModel->add(name, folder);
        if (outcome->exit == 0 && operation == "remove")
            self->mModel->remove(name);
        if (!outcome->status.isEmpty())
            self->mModel->setStatus(name, outcome->status["status"].toString(),
                                    outcome->status["reasons"].toVariant().toStringList());
        else if (operation != "remove" && !QFileInfo::exists(folder + "/pyvenv.cfg"))
            self->mModel->setStatus(
                name, "Broken", {tr("%1 has no pyvenv.cfg").arg(QDir::toNativeSeparators(folder))});
        if (operation != "remove" && QDir(folder).exists()) {
            const auto logs = folder + "/.swmmvis/logs";
            QDir().mkpath(logs);
            QFile log(logs + "/" + started.toString("yyyyMMdd'T'HHmmss'Z'") + "-" + operation +
                      ".log");
            if (log.open(QIODevice::WriteOnly | QIODevice::Text))
                log.write(
                    (outcome->lines.join('\n') + tr("\nexit %1\n").arg(outcome->exit)).toUtf8());
        }
        const bool canceled = self->mCanceling;
        if (canceled) {
            self->mConsole->append(channel, tr("Canceled."));
            // pip may have changed the environment before it stopped: check it next.
            self->mChecks.prepend(name);
        } else if (outcome->exit != 0)
            self->mHost->console()->append(
                "error", tr("Python environment %1: %2 failed (exit %3); the Python Console "
                            "channel %4 shows its output.")
                             .arg(name, operation)
                             .arg(outcome->exit)
                             .arg(channel));
        self->mBusy = false;
        self->mJob = nullptr;
        self->mCanceling = false;
        self->mActivity.clear();
        emit self->changed();
        QTimer::singleShot(0, self, &EnvironmentController::checkNext);
    };
    mBusy = true;
    mActivity = activityText(operation, name);
    mChannel = channel;
    mCancelable =
        QStringList{"install", "upgrade", "uninstall", "list", "sync", "check"}.contains(operation);
    mCanceling = false;
    emit changed();
    auto *job = mHost->runJob(tr("Python environment %1: %2").arg(name, operation), work, finished);
    if (!job) {
        mBusy = false;
        mActivity.clear();
        emit changed();
        refuse(tr("SWMMVis did not accept the job."));
        return false;
    }
    if (mBusy) // not when the job has already ended
        mJob = job;
    return true;
}

bool EnvironmentController::cancel()
{
    auto *controls = qobject_cast<IActivityControls *>(mHost->lifetime());
    if (!cancelable() || !mJob || !controls)
        return false;
    const auto operation = controls->jobOperationId(mJob);
    if (operation.isNull() || !controls->cancelOperation(operation))
        return false;
    mCanceling = true;
    mActivity = tr("Canceling…");
    emit changed();
    return true;
}

void EnvironmentController::showLog()
{
    if (!mChannel.isEmpty())
        mConsole->requestChannel(mChannel);
}
}
