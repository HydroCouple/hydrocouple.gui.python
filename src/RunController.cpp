/**
 * @file RunController.cpp
 * @brief Script runs in three modes and their records; see RunController.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "RunController.hpp"
#include "ConsoleModel.hpp"
#include "EnvironmentModel.hpp"
#include "HostApi.hpp"
#include "PythonSession.hpp"
#include "WorkspaceModel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IProject.hpp>
#include <sdk/ISettings.hpp>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QTimer>

#include <atomic>
#include <cstring>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
const char *const activeRunKey = "activeRun";
const char *const progressPrefix = "@@swmmvis ";

QString now()
{
    const auto time = QDateTime::currentDateTime();
    return time.toOffsetFromUtc(time.offsetFromUtc()).toString(Qt::ISODateWithMs);
}
QJsonObject readJson(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject{};
}
void writeJson(const QString &path, const QJsonObject &object)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write(QJsonDocument(object).toJson());
}
/** @brief Copy every file under from into to, keeping sub-folders. */
void copyTree(const QString &from, const QString &to)
{
    QDirIterator files(from, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const auto file = files.next();
        const auto target = QDir(to).filePath(QDir(from).relativeFilePath(file));
        QDir().mkpath(QFileInfo(target).path());
        QFile::copy(file, target);
    }
}
}

/** @brief One run, shared with its worker. */
struct RunController::Run {
    QString script;
    QString mode;
    QString folder;
    QStringList arguments;
    QString python;                              ///< The isolated run's interpreter.
    int cellLine = 0;                            ///< A cell's first line in script; 0 for files.
    QJsonObject record;                          ///< GUI thread only.
    IJob *job = nullptr;                         ///< Host-owned; job and isolated runs.
    std::atomic<bool> stopRequested{false};      ///< Set by stop().
    std::atomic<unsigned long> thread{0};        ///< Python thread of a job while it runs Python.
    std::atomic<IJobContext *> context{nullptr}; ///< The job's context while its worker runs.
    bool interrupted = false;                    ///< KeyboardInterrupt was delivered (GUI thread).
    // Written by the worker before it returns; read by the finished callback.
    QString status;
    QJsonObject exit;
    QMutex mutex; ///< Guards the progress values, which any thread may set.
    double progress = -1;
    QString progressText;
    void setProgress(double fraction, const QString &text)
    {
        {
            QMutexLocker lock(&mutex);
            progress = fraction;
            progressText = text;
        }
        if (auto *job = context.load())
            job->setProgress(fraction, text);
    }
};

RunController::RunController(ExtensionHost *host, PythonSession *session, HostApi *api,
                             ConsoleModel *console, QObject *parent)
    : QObject(parent), mHost(host), mSession(session), mApi(api), mConsole(console)
{
    // Called on the Python thread that reports progress; the run outlives its worker.
    mApi->setProgressSink([this](double fraction, const QString &text) {
        if (auto *run = mActive.load())
            run->setProgress(fraction, text);
    });
}

RunController::~RunController()
{
    if (mApi)
        mApi->setProgressSink({});
}

QString RunController::state() const
{
    return !mRun                 ? QStringLiteral("idle")
           : mRun->stopRequested ? QStringLiteral("stopping")
                                 : QStringLiteral("running");
}

QString RunController::folder() const
{
    return mLast ? mLast->folder : QString();
}

QString RunController::mode() const
{
    return mLast ? mLast->mode : QString();
}

QString RunController::start(const QString &script, const QString &mode,
                             const QStringList &arguments)
{
    const QFileInfo file(script);
    if (mRun) {
        mSession->writeLine("error", tr("%1 is running; %2 did not start.")
                                         .arg(QFileInfo(mRun->script).fileName(), file.fileName()));
        return {};
    }
    if (mode != "interactive" && mode != "job" && mode != "isolated") {
        mSession->writeLine("error", tr("Unknown run mode %1.").arg(mode));
        return {};
    }
    if (!file.isFile()) {
        mSession->writeLine("error", tr("%1 is not a file.").arg(QDir::toNativeSeparators(script)));
        return {};
    }
    // Before Python starts: an untrusted workspace's script runs no code at all.
    QString environment, why;
    if (mWorkspaces && !mWorkspaces->checkRun(file.absoluteFilePath(), &environment, &why)) {
        mSession->writeLine("error", why);
        return {};
    }
    // An isolated run of a workspace's script uses the workspace's environment.
    QString python, environmentFolder;
    if (mode == "isolated" && !environment.isEmpty()) {
        auto *environments = mWorkspaces->environments();
        if (!environments->canStartIn(environment, &why)) {
            mSession->writeLine("error",
                                tr("%1 did not run: its workspace's environment %2 cannot be "
                                   "used: %3.")
                                    .arg(file.fileName(), environment, why));
            return {};
        }
        if (environment != EnvironmentModel::base())
            environmentFolder = environments->path(environment);
        python = environmentFolder.isEmpty() ? environments->basePython()
                                             : EnvironmentModel::pythonIn(environmentFolder);
    }
    if (!mSession->ensureStarted())
        return {};
    auto run = std::make_shared<Run>();
    run->script = file.absoluteFilePath();
    run->mode = mode;
    run->arguments = arguments;
    run->python = python.isEmpty() ? mSession->pythonExecutable() : python;
    run->folder = makeFolder(run->script);
    if (run->folder.isEmpty() || !QDir(run->folder).mkpath("outputs")) {
        mSession->writeLine(
            "error",
            tr("Cannot create a run folder beside %1.").arg(QDir::toNativeSeparators(run->script)));
        return {};
    }
    // The run's console channel; Python and the isolated run's reader name it after the folder.
    mConsole->addChannel(
        QFileInfo(run->folder).fileName(),
        tr("%1 (%2, %3)")
            .arg(file.fileName(), mode, QDateTime::currentDateTime().toString("HH:mm:ss")));
    run->record = python.isEmpty() ? newRecord(run->script, mode, mSession->environment(),
                                               mSession->environmentFolder())
                                   : newRecord(run->script, mode, environment, environmentFolder);
    run->record["arguments"] = QJsonArray::fromStringList(arguments);
    run->record["folder"] = run->folder;
    if (mode == "isolated") {
        // The child works on a snapshot of the active model, never on the live engine.
        QString error;
        auto *instance = mHost->activeInstance();
        const auto snapshot =
            instance && instance->isOpen() ? instance->snapshot(&error) : QString();
        if (!snapshot.isEmpty()) {
            copyTree(QFileInfo(snapshot).path(), run->folder + "/snapshot");
            run->record["snapshot"] = run->folder + "/snapshot/" + QFileInfo(snapshot).fileName();
        } else if (!error.isEmpty()) {
            run->record["snapshotError"] = error;
        }
        run->record["engineImage"] = mSession->engineImage();
    }
    return launch(run);
}

QString RunController::startCell(const QString &origin, const QString &code, int firstLine)
{
    const QFileInfo file(origin);
    if (mRun) {
        mSession->writeLine("error", tr("%1 is running; the cell of %2 did not start.")
                                         .arg(QFileInfo(mRun->script).fileName(), file.fileName()));
        return {};
    }
    // Before Python starts: an untrusted workspace's code runs no code at all.
    QString environment, why;
    if (mWorkspaces && !mWorkspaces->checkRun(file.absoluteFilePath(), &environment, &why)) {
        mSession->writeLine("error", why);
        return {};
    }
    if (!mSession->ensureStarted())
        return {};
    auto run = std::make_shared<Run>();
    run->script = file.absoluteFilePath();
    run->mode = "interactive";
    run->cellLine = std::max(firstLine, 1);
    run->python = mSession->pythonExecutable();
    run->folder = makeFolder(run->script, WorkspaceModel::userFolder());
    QFile cell(run->folder + "/cell.py");
    if (run->folder.isEmpty() || !QDir(run->folder).mkpath("outputs") ||
        !cell.open(QIODevice::WriteOnly) || cell.write(code.toUtf8()) < 0) {
        mSession->writeLine("error", tr("Cannot create a run folder for the cell of %1.")
                                         .arg(QDir::toNativeSeparators(run->script)));
        return {};
    }
    cell.close();
    mConsole->addChannel(QFileInfo(run->folder).fileName(),
                         tr("%1:%2 (cell, %3)")
                             .arg(file.fileName())
                             .arg(run->cellLine)
                             .arg(QDateTime::currentDateTime().toString("HH:mm:ss")));
    run->record =
        newRecord(run->script, run->mode, mSession->environment(), mSession->environmentFolder());
    run->record["cell"] = QJsonObject{
        {"origin", run->script},
        {"firstLine", run->cellLine},
        {"sha256",
         QString::fromLatin1(
             QCryptographicHash::hash(code.toUtf8(), QCryptographicHash::Sha256).toHex())}};
    run->record["folder"] = run->folder;
    return launch(run);
}

QString RunController::launch(const std::shared_ptr<Run> &run)
{
    if (run->mode != "isolated")
        autosave(*run);
    mRun = run;
    mLast = run;
    mActive = run.get();
    writeRecord();
    QFile marker(run->folder + "/RUNNING");
    if (marker.open(QIODevice::WriteOnly))
        marker.write(run->mode.toUtf8() + "\n");
    marker.close();
    mHost->settings()->setValue(activeRunKey, run->folder);
    emit changed();
    const auto name = QFileInfo(run->script).fileName();
    mSession->writeLine(
        "info", tr("Running %1 (%2). Record: %3")
                    .arg(run->cellLine ? tr("%1:%2, cell").arg(name).arg(run->cellLine) : name,
                         run->mode, QDir::toNativeSeparators(run->folder)));
    if (run->mode == "interactive") {
        QString error;
        const bool ok = mSession->runSource(bootstrap(), &error);
        finish(ok ? "succeeded" : "failed", ok ? QJsonObject{} : QJsonObject{{"error", error}});
    } else if (run->mode == "job") {
        startJob();
    } else {
        startIsolated();
    }
    return run->folder;
}

void RunController::autosave(Run &run)
{
    // An in-process run can crash the application: save every project with a model first.
    QJsonArray saved, failures;
    QSet<IProject *> projects;
    for (auto *instance : mHost->instances())
        if (instance->isOpen() && instance->project())
            projects.insert(instance->project());
    for (auto *project : projects) {
        QString error;
        const auto path = project->autosave(&error);
        if (path.isEmpty())
            failures.append(error);
        else
            saved.append(path);
    }
    run.record["autosave"] = saved;
    if (!failures.isEmpty())
        run.record["autosaveErrors"] = failures;
}

void RunController::stop()
{
    auto run = mRun;
    if (!run || run->mode == "interactive" || run->stopRequested)
        return;
    run->stopRequested = true;
    run->record["stopRequested"] = now();
    emit changed();
    if (run->job)
        run->job->cancel();
    if (run->mode != "job")
        return; // The isolated run's worker sees the request and ends the process.
    // Deliver KeyboardInterrupt to the job's Python thread, retrying until it has one.
    auto deliver = [this, run]() {
        if (run != mRun || run->interrupted)
            return true;
        const auto thread = run->thread.load();
        run->interrupted = thread && mSession->interrupt(thread) > 0;
        return run->interrupted;
    };
    if (deliver())
        return;
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [timer, deliver]() {
        if (deliver())
            timer->deleteLater();
    });
    timer->start(20);
}

void RunController::recoverCrashedRun()
{
    auto *settings = mHost->settings();
    const auto folder = settings->value(activeRunKey).toString();
    if (folder.isEmpty() || (mRun && mRun->folder == folder))
        return;
    settings->remove(activeRunKey);
    auto record = readJson(folder + "/run.json");
    if (record["status"].toString() == "running") {
        record["status"] = "crashed";
        record["recovered"] = now();
        record["exit"] = QJsonObject{
            {"error", "SWMMVis ended while this run was running; marked at the next start"}};
        writeJson(folder + "/run.json", record);
    }
    QFile::remove(folder + "/RUNNING");
    mSession->writeLine("warning", tr("SWMMVis ended while a script was running. Its run record "
                                      "%1 is marked crashed.")
                                       .arg(QDir::toNativeSeparators(folder)));
}

QString RunController::makeFolder(const QString &script, const QString &outside) const
{
    // A workspace's scripts record in the workspace; any other script in outside, else beside
    // itself (A8).
    const QFileInfo file(script);
    const auto workspace = mWorkspaces ? mWorkspaces->workspaceOf(script) : QString();
    const QDir runs((!workspace.isEmpty() ? workspace
                     : !outside.isEmpty() ? outside
                                          : file.path()) +
                    "/.swmmvis/runs");
    const auto base = QDateTime::currentDateTimeUtc().toString("yyyyMMdd'T'HHmmss'Z'") + "-" +
                      file.completeBaseName();
    auto name = base;
    for (int i = 2; runs.exists(name); ++i)
        name = base + "-" + QString::number(i);
    return QDir().mkpath(runs.filePath(name)) ? runs.filePath(name) : QString();
}

QJsonObject RunController::newRecord(const QString &script, const QString &mode,
                                     const QString &environmentName,
                                     const QString &environment) const
{
    QFile file(script);
    const auto hash =
        file.open(QIODevice::ReadOnly)
            ? QString::fromLatin1(
                  QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex())
            : QString();
    // Installed packages, as their dist-info folders name them; an environment's own packages
    // come before the base's, as on sys.path.
    QJsonObject packages;
    for (const auto &prefix : {mSession->layout().pythonHome, environment}) {
        const QDir site(prefix + "/" SWMMVIS_SITE_RELATIVE);
        for (const auto &info :
             prefix.isEmpty() ? QStringList() : site.entryList({"*.dist-info"}, QDir::Dirs)) {
            const auto stem = info.chopped(QStringLiteral(".dist-info").size());
            const auto dash = stem.indexOf('-');
            if (dash > 0)
                packages[stem.left(dash)] = stem.mid(dash + 1);
        }
    }
    const auto manifest = mHost->manifest();
    return {
        {"script", QJsonObject{{"path", script}, {"sha256", hash}}},
        {"mode", mode},
        {"status", "running"},
        {"started", now()},
        {"python", mSession->pythonVersion()},
        {"environment", QJsonObject{{"name", environmentName},
                                    {"path", environment.isEmpty() ? mSession->layout().pythonHome
                                                                   : environment}}},
        {"packages", packages},
        {"engineAbiTag", manifest.engineAbiTag},
        {"application", QJsonObject{{"guiVersion", manifest.guiVersion},
                                    {"sdkApiVersion", manifest.sdkApiVersion},
                                    {"engineVersion", manifest.engineVersion}}},
        {"plugin", QJsonObject{{"id", mHost->pluginId()}, {"version", SWMMVIS_PYTHON_VERSION}}}};
}

QByteArray RunController::bootstrap() const
{
    const auto &script = mRun->script;
    if (mRun->cellLine > 0)
        return "import swmmvis._runner\nswmmvis._runner.run_cell(" +
               PythonSession::literal(script) + ", " + PythonSession::literal(mRun->folder) + ", " +
               QByteArray::number(mRun->cellLine) + ")\n";
    QByteArray arguments = "[";
    for (const auto &argument : mRun->arguments)
        arguments += PythonSession::literal(argument) + ", ";
    return "import swmmvis._runner\nswmmvis._runner.run_file(" + PythonSession::literal(script) +
           ", " + PythonSession::literal(mRun->folder) + ", " + PythonSession::literal(mRun->mode) +
           ", " + arguments + "])\n";
}

void RunController::startJob()
{
    auto run = mRun;
    auto *session = mSession;
    const auto source = bootstrap();
    run->job = mHost->runJob(
        tr("Python: %1").arg(QFileInfo(run->script).fileName()),
        [run, session, source](IJobContext &context) {
            run->context = &context;
            run->thread = session->threadIdent();
            QString error;
            const bool ok = !run->stopRequested && session->runSource(source, &error);
            run->thread = 0;
            run->context = nullptr;
            run->status = ok ? "succeeded" : run->stopRequested ? "stopped" : "failed";
            if (!ok)
                run->exit = {{"error", run->stopRequested && error.isEmpty()
                                           ? QStringLiteral("stopped before it started")
                                           : error}};
        },
        [guard = QPointer<RunController>(this), run](bool, const QString &error) {
            if (!guard || run != guard->mRun)
                return;
            if (run->status.isEmpty()) // The worker did not get to run.
                guard->finish("failed", {{"error", error}});
            else
                guard->finish(run->status, run->exit);
        });
    if (!run->job)
        finish("failed", {{"error", "SWMMVis did not accept the job"}});
}

void RunController::startIsolated()
{
    auto run = mRun;
    auto *console = mConsole;
    auto *output = mHost->console();
    const auto python = run->python;
    run->job = mHost->runJob(
        tr("Python (isolated): %1").arg(QFileInfo(run->script).fileName()),
        [run, console, output, python](IJobContext &context) {
            run->context = &context;
            const auto channel = QFileInfo(run->folder).fileName();
            QFile log(run->folder + "/stdout.log");
            log.open(QIODevice::WriteOnly | QIODevice::Append);
            const auto handle = [&](QByteArray line) {
                while (line.endsWith('\n') || line.endsWith('\r'))
                    line.chop(1);
                if (line.startsWith(progressPrefix)) {
                    const auto values =
                        QJsonDocument::fromJson(line.mid(qsizetype(strlen(progressPrefix))))
                            .object();
                    if (values.contains("traceback"))
                        output->appendLocation("error", values["traceback"].toString(),
                                               values["path"].toString(), values["line"].toInt());
                    else
                        run->setProgress(values["progress"].toDouble(), values["text"].toString());
                    return;
                }
                log.write(line + "\n");
                log.flush();
                console->append(channel, QString::fromUtf8(line));
            };
            QProcess process;
            process.setProgram(python);
            // -u: unbuffered, so what it printed survives a crash and progress arrives at once.
            // -B: never write bytecode into the runtime.
            process.setArguments({"-I", "-B", "-u", "-m", "swmmvis._isolated", run->folder});
            process.setWorkingDirectory(run->folder + "/outputs");
            process.setProcessChannelMode(QProcess::MergedChannels);
            process.start();
            if (!process.waitForStarted(30000)) {
                run->status = "failed";
                run->exit = {{"error", process.errorString()}};
                run->context = nullptr;
                return;
            }
            run->exit["pid"] = qint64(process.processId());
            bool terminated = false;
            QElapsedTimer terminating;
            while (process.state() != QProcess::NotRunning) {
                process.waitForFinished(20);
                while (process.canReadLine())
                    handle(process.readLine());
                if (!run->stopRequested && !context.isCancelled())
                    continue;
                if (!terminated) {
                    process.terminate();
                    terminating.start();
                    terminated = true;
                } else if (terminating.elapsed() > 2000) {
                    process.kill();
                }
            }
            while (process.canReadLine())
                handle(process.readLine());
            if (const auto rest = process.readAll(); !rest.isEmpty())
                handle(rest);
            const bool crashed = process.exitStatus() == QProcess::CrashExit;
            run->exit["code"] = process.exitCode();
            run->exit["exitStatus"] = crashed ? "crash" : "normal";
            if (crashed)
                run->exit["error"] = process.errorString();
            run->status = run->stopRequested || context.isCancelled() ? "stopped"
                          : crashed                                   ? "crashed"
                          : process.exitCode() == 0                   ? "succeeded"
                                                                      : "failed";
            run->context = nullptr;
        },
        [guard = QPointer<RunController>(this), run](bool, const QString &error) {
            if (!guard || run != guard->mRun)
                return;
            if (run->status.isEmpty())
                guard->finish("failed", {{"error", error}});
            else
                guard->finish(run->status, run->exit);
        });
    if (!run->job)
        finish("failed", {{"error", "SWMMVis did not accept the job"}});
}

void RunController::finish(const QString &status, const QJsonObject &exit)
{
    auto run = mRun;
    if (!run)
        return;
    if (const int open = mApi->closeScopes()) {
        run->record["scopesLeftOpen"] = open;
        mSession->writeLine("warning", tr("%1 left %2 engine scope(s) open; they were ended and "
                                          "edits rolled back.")
                                           .arg(QFileInfo(run->script).fileName())
                                           .arg(open));
    }
    run->record["status"] = status;
    run->record["finished"] = now();
    run->record["exit"] = exit;
    {
        QMutexLocker lock(&run->mutex);
        if (run->progress >= 0)
            run->record["progress"] =
                QJsonObject{{"fraction", run->progress}, {"text", run->progressText}};
    }
    writeRecord();
    QFile::remove(run->folder + "/RUNNING");
    mHost->settings()->remove(activeRunKey);
    mActive = nullptr;
    mRun.reset();
    emit changed();
    mSession->writeLine(
        status == "succeeded" ? "info"
        : status == "stopped" ? "warning"
                              : "error",
        tr("%1 %2. Record: %3")
            .arg(QFileInfo(run->script).fileName(), status, QDir::toNativeSeparators(run->folder)));
}

void RunController::writeRecord() const
{
    if (mRun)
        writeJson(mRun->folder + "/run.json", mRun->record);
}
}
