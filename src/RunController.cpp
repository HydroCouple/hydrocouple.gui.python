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
#include "DebugSession.hpp"
#include "EnvironmentModel.hpp"
#include "HostApi.hpp"
#include "PythonSession.hpp"
#include "WorkspaceModel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IProject.hpp>
#include <sdk/IResultsAttachment.hpp>
#include <sdk/ISessionEvents.hpp>
#include <sdk/ISettings.hpp>
#include <sdk/IToolRuns.hpp>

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
#include <utility>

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
/** @brief Put a snapshot of instance in `<folder>/snapshot` and name it in record. */
void takeSnapshot(QJsonObject &record, const QString &folder, IModelInstance *instance)
{
    // The child works on a snapshot of the model, never on the live engine.
    QString error;
    const auto snapshot = instance && instance->isOpen() ? instance->snapshot(&error) : QString();
    if (!snapshot.isEmpty()) {
        copyTree(QFileInfo(snapshot).path(), folder + "/snapshot");
        record["snapshot"] = folder + "/snapshot/" + QFileInfo(snapshot).fileName();
    } else if (!error.isEmpty()) {
        record["snapshotError"] = error;
    }
}
/** @brief The open session and load generation of instance; unchanged when it has none. */
void sessionOf(ExtensionHost *host, IModelInstance *instance, QUuid *session, quint64 *generation)
{
    if (auto *sessions = qobject_cast<ISessionEvents *>(host->lifetime()); sessions && instance)
        for (const auto &state : sessions->stateSnapshot().sessions)
            if (sessions->resolveSession(state.sessionId) == instance) {
                *session = state.sessionId;
                *generation = state.loadGeneration;
            }
}
QString sha256Of(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly)
               ? QString::fromLatin1(
                     QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex())
               : QString();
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
    QUuid toolRun;  ///< A tool run's Analysis Toolbox run; null for other runs.
    QString toolId; ///< The tool a tool run runs.
    QUuid session;  ///< A tool run's model session, for layer results.
    quint64 generation = 0;
    bool warned = false;                         ///< The tool posted a warning (GUI thread).
    bool coupling = false; ///< A coupling run: its driver runs with a ToolContext.
    bool debug = false;    ///< An isolated run or a job under the debugger.
    int debugPort = 0;     ///< The port the debugged child or job connects to.
    QMetaObject::Connection debugWatch;          ///< A debugged job's watch on its session.
    QJsonObject record;                          ///< GUI thread only.
    IJob *job = nullptr;                         ///< Host-owned; job and isolated runs.
    std::atomic<bool> stopRequested{false};      ///< Set by stop().
    std::atomic<unsigned long> thread{0};        ///< Python thread of a job while it runs Python.
    std::atomic<IJobContext *> context{nullptr}; ///< The job's context while its worker runs.
    bool interrupted = false;                    ///< KeyboardInterrupt was delivered (GUI thread).
    // Written by the worker before it returns; read by the finished callback.
    QString status;
    QJsonObject exit;
    QMutex mutex; ///< Guards the progress values and toolEntries, which any thread may set.
    QList<QJsonObject> toolEntries; ///< An isolated child's results not yet published.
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
        if (auto *run = mActive.load()) {
            run->setProgress(fraction, text);
            if (!run->toolRun.isNull())
                QMetaObject::invokeMethod(
                    this, [this, run, fraction, text] { toolProgress(run, fraction, text); },
                    Qt::QueuedConnection);
        }
    });
    mApi->setCancelledSink([this]() {
        auto *run = mActive.load();
        return run && run->stopRequested.load();
    });
    mApi->setToolSink([this](const QJsonObject &entry) { return publishTool(entry); });
}

RunController::~RunController()
{
    if (mApi) {
        mApi->setProgressSink({});
        mApi->setCancelledSink({});
        mApi->setToolSink({});
    }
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

QString RunController::tool() const
{
    return mRun ? mRun->toolId : QString();
}

QString RunController::start(const QString &script, const QString &mode,
                             const QStringList &arguments, bool debug)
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
    if (debug && mode == "interactive") {
        mSession->writeLine("error", tr("An interactive run holds the window and cannot pause; "
                                        "%1 did not start. Debug it as a job or isolated.")
                                         .arg(file.fileName()));
        return {};
    }
    if (debug && (!mDebug || mDebug->state() != "idle")) {
        mSession->writeLine(
            "error", tr("A debug session is active; %1 did not start.").arg(file.fileName()));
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
    if (mode == "isolated" &&
        !isolatedPython(file.absoluteFilePath(), environment, &python, &environmentFolder, &why)) {
        mSession->writeLine("error", why);
        return {};
    }
    if (!mSession->ensureStarted())
        return {};
    auto run = std::make_shared<Run>();
    run->script = file.absoluteFilePath();
    run->mode = mode;
    run->arguments = arguments;
    run->debug = debug;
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
        takeSnapshot(run->record, run->folder, mHost->activeInstance());
        run->record["engineImage"] = mSession->engineImage();
    }
    return launch(run);
}

QString RunController::startTool(const QVariantMap &tool, const QJsonObject &values,
                                 const QString &instanceId, QString *why)
{
    const auto refuse = [why](const QString &text) {
        if (why)
            *why = text;
        return QString();
    };
    auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime());
    const auto title = tool["title"].toString();
    const auto path = tool["file"].toString();
    const QFileInfo file(path);
    if (!tools)
        return refuse(tr("This SWMMVis cannot run tools from the Analysis Toolbox."));
    if (mRun)
        return refuse(
            tr("%1 is running; %2 did not start.").arg(QFileInfo(mRun->script).fileName(), title));
    if (!file.isFile())
        return refuse(tr("%1 is not a file.").arg(QDir::toNativeSeparators(path)));
    // Before Python starts: an untrusted workspace's tool runs no code at all.
    QString environment, reason;
    if (mWorkspaces && !mWorkspaces->checkRun(file.absoluteFilePath(), &environment, &reason))
        return refuse(reason);
    const QString mode = tool["isolated"].toBool() ? "isolated" : "job";
    QString python, environmentFolder;
    if (mode == "isolated" &&
        !isolatedPython(file.absoluteFilePath(), environment, &python, &environmentFolder, &reason))
        return refuse(reason);
    if (!mSession->ensureStarted())
        return refuse(tr("Python did not start; Output says why."));
    // The model the tool works on: its Session parameter's, else the active one.
    IModelInstance *instance = nullptr;
    for (auto *candidate : mHost->instances())
        if (candidate->isOpen() && candidate->id().toString(QUuid::WithoutBraces) == instanceId)
            instance = candidate;
    if (!instance)
        instance = mHost->activeInstance();
    QUuid session;
    quint64 generation = 0;
    sessionOf(mHost, instance, &session, &generation);
    auto run = std::make_shared<Run>();
    run->script = file.absoluteFilePath();
    run->mode = mode;
    run->python = python.isEmpty() ? mSession->pythonExecutable() : python;
    run->toolId = tool["id"].toString();
    run->session = session;
    run->generation = generation;
    // A package's tool records in the trusted workspace of its model's project, else in the
    // user workspace; never beside the package.
    auto outside = WorkspaceModel::userFolder();
    if (mWorkspaces && instance && instance->project())
        for (const auto &candidate : mWorkspaces->folders())
            if (mWorkspaces->projectOf(candidate) == instance->project()->id() &&
                mWorkspaces->isTrusted(candidate)) {
                outside = candidate;
                break;
            }
    run->folder = makeFolder(run->script, outside, tool["localId"].toString());
    if (run->folder.isEmpty() || !QDir(run->folder).mkpath("outputs"))
        return refuse(tr("Cannot create a run folder for %1.").arg(title));
    // What History shows as the run's inputs.
    QStringList inputs;
    for (auto it = values.begin(); it != values.end(); ++it) {
        const auto value = it.value();
        QString text;
        if (value.isArray()) {
            QStringList items;
            for (const auto &item : value.toArray())
                items << item.toVariant().toString();
            text = items.join(", ");
        } else if (value.isObject()) {
            text = value.toObject()["title"].toString();
        } else {
            text = value.toVariant().toString();
        }
        inputs << it.key() + " = " + text;
    }
    run->toolRun =
        tools->beginToolRun({run->toolId, tr("Run"), inputs.join("; "), session, generation}, this,
                            [this]() { stop(); });
    if (run->toolRun.isNull()) {
        QDir(run->folder).removeRecursively();
        return refuse(tr("The Analysis Toolbox did not accept a run of %1.").arg(title));
    }
    mConsole->addChannel(QFileInfo(run->folder).fileName(),
                         tr("%1 (tool, %2, %3)")
                             .arg(title, mode, QDateTime::currentDateTime().toString("HH:mm:ss")));
    run->record = python.isEmpty() ? newRecord(run->script, mode, mSession->environment(),
                                               mSession->environmentFolder())
                                   : newRecord(run->script, mode, environment, environmentFolder);
    run->record["folder"] = run->folder;
    run->record["tool"] = QJsonObject{{"id", run->toolId},
                                      {"localId", tool["localId"].toString()},
                                      {"source", tool["source"].toString()},
                                      {"file", path},
                                      {"module", tool["module"].toString()},
                                      {"function", tool["function"].toString()},
                                      {"line", tool["line"].toInt()},
                                      {"isolated", mode == "isolated"},
                                      {"parameters", values}};
    run->record["toolRun"] = run->toolRun.toString(QUuid::WithoutBraces);
    run->record["results"] = QJsonArray();
    if (mode == "isolated") {
        takeSnapshot(run->record, run->folder, instance);
        run->record["engineImage"] = mSession->engineImage();
    }
    return launch(run);
}

QString RunController::startCoupling(const QVariantMap &configuration, QString *why)
{
    const auto refuse = [this, why](const QString &text) {
        mSession->writeLine("error", text);
        if (why)
            *why = text;
        return QString();
    };
    auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime());
    const auto name = configuration["name"].toString();
    const auto driver = configuration["script"].toString();
    const auto mode = configuration["mode"].toString();
    const auto models = configuration["models"].toMap();
    if (!tools)
        return refuse(tr("This SWMMVis cannot run coupling from the Analysis Toolbox."));
    if (mRun)
        return refuse(
            tr("%1 is running; %2 did not start.").arg(QFileInfo(mRun->script).fileName(), name));
    if (mode != "isolated" && mode != "job")
        return refuse(tr("%1: unknown run mode %2.").arg(name, mode));
    if (!QFileInfo(driver).isFile())
        return refuse(
            tr("%1: its driver %2 is not a file.").arg(name, QDir::toNativeSeparators(driver)));
    if (models.isEmpty())
        return refuse(tr("%1 names no models.").arg(name));
    for (auto it = models.cbegin(); it != models.cend(); ++it)
        if (!QFileInfo(it.value().toString()).isFile())
            return refuse(
                tr("%1: the %2 model %3 is not a file.")
                    .arg(name, it.key(), QDir::toNativeSeparators(it.value().toString())));
    // Before Python starts: an untrusted workspace's driver runs no code at all.
    QString environment, reason;
    if (mWorkspaces && !mWorkspaces->checkRun(driver, &environment, &reason))
        return refuse(reason);
    QString python, environmentFolder;
    if (mode == "isolated" &&
        !isolatedPython(driver, environment, &python, &environmentFolder, &reason))
        return refuse(reason);
    if (!mSession->ensureStarted())
        return refuse(tr("Python did not start; Output says why."));
    auto run = std::make_shared<Run>();
    run->script = QFileInfo(driver).absoluteFilePath();
    run->mode = mode;
    run->python = python.isEmpty() ? mSession->pythonExecutable() : python;
    run->toolId = configuration["tool"].toString();
    run->coupling = true;
    run->folder = makeFolder(run->script, {}, WorkspaceModel::slug(name));
    if (run->folder.isEmpty() || !QDir(run->folder).mkpath("outputs"))
        return refuse(tr("Cannot create a run folder for %1.").arg(name));
    // Each role's model: a snapshot of the open model, else a copy of its file.
    QJsonObject roles;
    IModelInstance *first = nullptr;
    QStringList inputs;
    for (auto it = models.cbegin(); it != models.cend(); ++it) {
        const auto source = QFileInfo(it.value().toString()).canonicalFilePath();
        const auto target = run->folder + "/models/" + it.key();
        QDir().mkpath(target);
        IModelInstance *open = nullptr;
        for (auto *candidate : mHost->instances())
            if (candidate->isOpen() &&
                QFileInfo(candidate->inpPath()).canonicalFilePath() == source)
                open = candidate;
        QString inp, error;
        if (open) {
            const auto snapshot = open->snapshot(&error);
            if (!snapshot.isEmpty()) {
                copyTree(QFileInfo(snapshot).path(), target);
                inp = target + "/" + QFileInfo(snapshot).fileName();
            }
        }
        const bool snapshotted = !inp.isEmpty();
        if (!snapshotted) {
            inp = target + "/" + QFileInfo(source).fileName();
            if (!QFile::copy(source, inp)) {
                QDir(run->folder).removeRecursively();
                return refuse(tr("%1: cannot copy the %2 model %3.")
                                  .arg(name, it.key(), QDir::toNativeSeparators(source)));
            }
        }
        if (snapshotted && !first)
            first = open;
        const auto stem = target + "/" + QFileInfo(inp).completeBaseName();
        QJsonObject role{{"inp", inp},       {"rpt", stem + ".rpt"}, {"out", stem + ".out"},
                         {"source", source}, {"open", snapshotted},  {"sha256", sha256Of(source)}};
        if (!error.isEmpty())
            role["snapshotError"] = error;
        roles[it.key()] = role;
        inputs << it.key() + " = " + QFileInfo(source).fileName();
    }
    inputs << tr("interval = %1 s").arg(configuration["interval"].toDouble());
    const QJsonObject coupling{
        {"name", name},
        {"tool", run->toolId},
        {"mode", mode},
        {"interval", configuration["interval"].toDouble()},
        {"parameters", QJsonObject::fromVariantMap(configuration["parameters"].toMap())},
        {"roles", roles}};
    writeJson(run->folder + "/coupling.json", coupling);
    auto *instance = first ? first : mHost->activeInstance();
    QUuid session;
    quint64 generation = 0;
    sessionOf(mHost, instance, &session, &generation);
    run->session = session;
    run->generation = generation;
    run->toolRun =
        tools->beginToolRun({run->toolId, tr("Run"), inputs.join("; "), session, generation}, this,
                            [this]() { stop(); });
    if (run->toolRun.isNull()) {
        QDir(run->folder).removeRecursively();
        return refuse(tr("The Analysis Toolbox did not accept a run of %1; is its workspace "
                         "trusted?")
                          .arg(name));
    }
    mConsole->addChannel(QFileInfo(run->folder).fileName(),
                         tr("%1 (coupling, %2, %3)")
                             .arg(name, mode, QDateTime::currentDateTime().toString("HH:mm:ss")));
    run->record = python.isEmpty() ? newRecord(run->script, mode, mSession->environment(),
                                               mSession->environmentFolder())
                                   : newRecord(run->script, mode, environment, environmentFolder);
    run->record["folder"] = run->folder;
    run->record["coupling"] = coupling;
    run->record["toolRun"] = run->toolRun.toString(QUuid::WithoutBraces);
    run->record["results"] = QJsonArray();
    if (mode == "isolated")
        run->record["engineImage"] = mSession->engineImage();
    return launch(run);
}

void RunController::attachOutputs(Run &run)
{
    // Every output is a File result; an open role's 1D output also goes on its model's map.
    auto *attachment = qobject_cast<IResultsAttachment *>(mHost->lifetime());
    const auto roles = run.record["coupling"].toObject()["roles"].toObject();
    QJsonArray attached, failures;
    for (auto it = roles.begin(); it != roles.end(); ++it) {
        const auto role = it.value().toObject();
        const auto out = role["out"].toString();
        const QDir folder(QFileInfo(role["inp"].toString()).path());
        if (QFileInfo(out).isFile())
            publishTool(
                {{"kind", "file"}, {"title", tr("%1 output").arg(it.key())}, {"path", out}});
        for (const auto &name : folder.entryList({"*.h5"}, QDir::Files, QDir::Name))
            publishTool({{"kind", "file"},
                         {"title", tr("%1 2D output %2").arg(it.key(), name)},
                         {"path", folder.filePath(name)}});
        if (!role["open"].toBool() || !QFileInfo(out).isFile())
            continue;
        IModelInstance *instance = nullptr;
        for (auto *candidate : mHost->instances())
            if (candidate->isOpen() &&
                QFileInfo(candidate->inpPath()).canonicalFilePath() == role["source"].toString())
                instance = candidate;
        QUuid session;
        quint64 generation = 0;
        sessionOf(mHost, instance, &session, &generation);
        QString error = !attachment        ? tr("this SWMMVis cannot attach results")
                        : session.isNull() ? tr("its model is no longer open")
                                           : QString();
        if (error.isEmpty() &&
            attachment->attachResults(session, generation, out, &error).isNull() && error.isEmpty())
            error = tr("SWMMVis did not attach it");
        if (error.isEmpty()) {
            attached.append(out);
        } else {
            failures.append(QJsonObject{{"role", it.key()}, {"out", out}, {"error", error}});
            mSession->writeLine("warning",
                                tr("The %1 output %2 was not shown on its model: %3")
                                    .arg(it.key(), QDir::toNativeSeparators(out), error));
        }
    }
    run.record["attached"] = attached;
    if (!failures.isEmpty())
        run.record["attachFailures"] = failures;
}

void RunController::toolProgress(Run *run, double fraction, const QString &text)
{
    // Only for the run still in progress: a settled toolbox run takes no more updates.
    if (!mRun || mRun.get() != run || run->toolRun.isNull())
        return;
    if (auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime()))
        tools->updateToolRun(run->toolRun, fraction, text);
    auto events = run->record["progressEvents"].toArray();
    if (events.size() < 200) {
        events.append(QJsonObject{{"at", now()}, {"fraction", fraction}, {"text", text}});
        run->record["progressEvents"] = events;
    }
}

void RunController::cancelTool()
{
    auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime());
    if (mRun && !mRun->toolRun.isNull() && tools && tools->cancelToolRun(mRun->toolRun))
        return;
    stop();
}

bool RunController::isolatedPython(const QString &file, const QString &environment, QString *python,
                                   QString *environmentFolder, QString *why) const
{
    python->clear();
    environmentFolder->clear();
    if (environment.isEmpty())
        return true;
    auto *environments = mWorkspaces->environments();
    QString reason;
    // An isolated run can be the first use: `default` is made here if it is not yet.
    if (!environments->prepare(environment, &reason)) {
        *why = tr("%1 did not run: its workspace's environment %2 cannot be used: %3.")
                   .arg(QFileInfo(file).fileName(), environment, reason);
        return false;
    }
    *environmentFolder = environments->path(environment);
    *python = EnvironmentModel::pythonIn(*environmentFolder);
    return true;
}

IJob *RunController::submit(const QString &title, std::function<void(IJobContext &)> work,
                            std::function<void(bool, const QString &)> finished)
{
    // A tool run's job belongs to its Analysis Toolbox run.
    if (!mRun->toolRun.isNull())
        if (auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime()))
            return tools->runToolJob(mRun->toolRun, title, std::move(work), std::move(finished));
    return mHost->runJob(title, std::move(work), std::move(finished));
}

QString RunController::publishTool(const QJsonObject &entry)
{
    auto run = mRun;
    auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime());
    if (!run || run->toolRun.isNull() || !tools)
        return tr("No tool is running.");
    const auto kind = entry["kind"].toString();
    if (kind == "message") {
        auto level = entry["level"].toString();
        if (level != "warning" && level != "error")
            level = "info";
        run->warned = run->warned || level == "warning";
        return tools->appendToolMessage(run->toolRun, level, entry["text"].toString())
                   ? QString()
                   : tr("SWMMVis did not accept the message.");
    }
    ToolResult result;
    result.title = entry["title"].toString();
    result.path = entry["path"].toString();
    if (kind == "value") {
        result.kind = ToolResultKind::Value;
        result.value = entry["value"].toString();
    } else if (kind == "file") {
        result.kind = ToolResultKind::File;
    } else if (kind == "layer") {
        auto *sessions = qobject_cast<ISessionEvents *>(mHost->lifetime());
        auto *instance = sessions ? sessions->resolveSession(run->session) : nullptr;
        auto *project = instance ? instance->project() : nullptr;
        if (!project)
            return tr("No model is open to add the layer %1 to.").arg(result.title);
        static const QStringList rasters{"tif", "tiff", "asc", "vrt", "img", "dem", "nc"};
        QString error;
        const auto id = rasters.contains(QFileInfo(result.path).suffix().toLower())
                            ? project->addRasterLayer(result.path, result.title, &error)
                            : project->addFeatureLayer(result.path, result.title, &error);
        if (id.isEmpty())
            return tr("%1 could not be added as a layer: %2")
                .arg(QDir::toNativeSeparators(result.path), error);
        result.kind = ToolResultKind::Layer;
        result.layerId = id;
        result.sessionId = run->session;
        result.loadGeneration = run->generation;
    } else {
        return tr("Unknown result kind %1.").arg(kind);
    }
    if (!tools->addToolResult(run->toolRun, result))
        return tr("SWMMVis did not accept the result %1.").arg(result.title);
    auto results = run->record["results"].toArray();
    results.append(entry);
    run->record["results"] = results;
    return {};
}

void RunController::settleTool(const Run &run, const QString &status, const QJsonObject &exit)
{
    auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime());
    if (!tools || run.toolRun.isNull())
        return;
    auto detail = exit["error"].toString();
    // A refused input is said as validate said it.
    static const QString refused = QStringLiteral("ToolInputError: ");
    if (detail.startsWith(refused))
        detail = detail.mid(refused.size());
    const auto outcome = status == "succeeded"
                             ? (run.warned ? ToolRunOutcome::Warning : ToolRunOutcome::Succeeded)
                         : status == "stopped" ? ToolRunOutcome::Cancelled
                                               : ToolRunOutcome::Failed;
    if (outcome == ToolRunOutcome::Failed) {
        if (detail.isEmpty())
            detail = status == "crashed" ? tr("The process crashed.")
                                         : tr("Exit code %1.").arg(exit["code"].toInt());
        tools->appendToolMessage(run.toolRun, "error", detail);
    }
    tools->finishToolRun(run.toolRun, outcome,
                         outcome == ToolRunOutcome::Failed ? detail : QString());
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
    const auto name = run->toolId.isEmpty() ? QFileInfo(run->script).fileName() : run->toolId;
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
    if (!run->job) { // A debugged job still waiting for its adapter.
        finish("stopped", {{"error", QStringLiteral("stopped before it started")}});
        return;
    }
    // Deliver KeyboardInterrupt to the job's Python thread, retrying until it has one.
    auto deliver = [this, run]() {
        if (run != mRun || run->interrupted)
            return true;
        const auto thread = run->thread.load();
        run->interrupted = thread && mSession->interrupt(thread) > 0;
        return run->interrupted;
    };
    const bool delivered = deliver();
    // A job paused in the debugger runs again only when its session lets it go: the interrupt,
    // pending by now, lands at its first line.
    if (run->debug && mDebug)
        mDebug->end();
    if (delivered)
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

QString RunController::makeFolder(const QString &script, const QString &outside,
                                  const QString &name) const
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
                      (name.isEmpty() ? file.completeBaseName() : name);
    auto unique = base;
    for (int i = 2; runs.exists(unique); ++i)
        unique = base + "-" + QString::number(i);
    return QDir().mkpath(runs.filePath(unique)) ? runs.filePath(unique) : QString();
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
        // The run imports from the script's folder and this folder (swmmvis._imports).
        {"workspace", mWorkspaces ? mWorkspaces->workspaceOf(script) : QString()},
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
    if (mRun->coupling)
        return "import swmmvis._runner\nswmmvis._runner.run_coupling(" +
               PythonSession::literal(mRun->folder) + ")\n";
    if (!mRun->toolRun.isNull())
        return "import swmmvis._runner\nswmmvis._runner.run_tool(" +
               PythonSession::literal(mRun->folder) + ")\n";
    if (mRun->cellLine > 0)
        return "import swmmvis._runner\nswmmvis._runner.run_cell(" +
               PythonSession::literal(script) + ", " + PythonSession::literal(mRun->folder) + ", " +
               QByteArray::number(mRun->cellLine) + ")\n";
    QByteArray arguments = "[";
    for (const auto &argument : mRun->arguments)
        arguments += PythonSession::literal(argument) + ", ";
    return "import swmmvis._runner\nswmmvis._runner.run_file(" + PythonSession::literal(script) +
           ", " + PythonSession::literal(mRun->folder) + ", " + PythonSession::literal(mRun->mode) +
           ", " + arguments + "], " + QByteArray::number(mRun->debug ? mRun->debugPort : 0) + ")\n";
}

void RunController::startJob()
{
    auto run = mRun;
    if (!run->debug) {
        submitJob();
        return;
    }
    // The adapter first, as for an isolated run, with the GUI thread kept out of tracing
    // (swmmvis._debug). The worker is submitted once the adapter listens: debugpy.connect does
    // not retry. A session that ends before or during the job ends the job.
    QString error;
    if (!mSession->runSource("import swmmvis._debug\nswmmvis._debug.prepare()\n", &error)) {
        finish("failed", {{"error", error}});
        return;
    }
    run->debugPort = mDebug->start();
    if (!run->debugPort) {
        finish("failed", {{"error", tr("the debugger did not start")}});
        return;
    }
    run->record["debug"] = QJsonObject{{"transport", "adapter"}, {"port", run->debugPort}};
    writeRecord();
    run->debugWatch = connect(mDebug, &DebugSession::changed, this, [this, raw = run.get()] {
        if (mRun.get() != raw || raw->stopRequested)
            return;
        if (mDebug->state() == "idle") {
            if (!raw->job) {
                finish("failed", {{"error", tr("the debug adapter ended before the job started")}});
                return;
            }
            mSession->writeLine(
                "warning",
                tr("The debug session ended; stopping %1.").arg(QFileInfo(raw->script).fileName()));
            stop();
        } else if (!raw->job && mDebug->listening()) {
            submitJob();
        }
    });
}

void RunController::submitJob()
{
    auto run = mRun;
    auto *session = mSession;
    const auto source = bootstrap();
    run->job = submit(
        run->toolId.isEmpty() ? tr("Python: %1").arg(QFileInfo(run->script).fileName())
                              : tr("Python tool: %1").arg(run->toolId),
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
    if (run->debug) {
        run->debugPort = mDebug->start();
        if (!run->debugPort) {
            finish("failed", {{"error", tr("the debugger did not start")}});
            return;
        }
        run->record["debug"] = QJsonObject{{"transport", "adapter"}, {"port", run->debugPort}};
        writeRecord();
    }
    const int debugPort = run->debugPort;
    run->job = submit(
        run->toolId.isEmpty() ? tr("Python (isolated): %1").arg(QFileInfo(run->script).fileName())
                              : tr("Python tool (isolated): %1").arg(run->toolId),
        [this, run, console, output, python, debugPort](IJobContext &context) {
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
                    if (values.contains("traceback")) {
                        output->appendLocation("error", values["traceback"].toString(),
                                               values["path"].toString(), values["line"].toInt());
                        if (!run->toolRun.isNull()) // what History says the tool failed with
                            run->exit["error"] =
                                values["traceback"].toString().trimmed().split('\n').last();
                    } else if (values.contains("tool")) {
                        // A tool's result or message: published on the GUI thread now, or
                        // when the run settles, whichever comes first.
                        {
                            QMutexLocker lock(&run->mutex);
                            run->toolEntries << values["tool"].toObject();
                        }
                        QMetaObject::invokeMethod(
                            this, [this, raw = run.get()] { publishPending(raw); },
                            Qt::QueuedConnection);
                    } else {
                        const auto fraction = values["progress"].toDouble();
                        const auto text = values["text"].toString();
                        run->setProgress(fraction, text);
                        if (!run->toolRun.isNull())
                            QMetaObject::invokeMethod(
                                this,
                                [this, raw = run.get(), fraction, text] {
                                    toolProgress(raw, fraction, text);
                                },
                                Qt::QueuedConnection);
                    }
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
            QStringList arguments{"-I", "-B", "-u"};
            if (debugPort)
                // debugpy connects to the adapter (retrying while it starts) and waits for the
                // client before the script runs; the frozen-modules switch quiets its warning.
                arguments << "-Xfrozen_modules=off" << "-m" << "debugpy" << "--connect"
                          << QStringLiteral("127.0.0.1:%1").arg(debugPort) << "--wait-for-client";
            arguments << "-m" << "swmmvis._isolated" << run->folder;
            process.setArguments(arguments);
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

void RunController::publishPending(Run *run)
{
    if (!mRun || mRun.get() != run)
        return;
    QList<QJsonObject> entries;
    {
        QMutexLocker lock(&run->mutex);
        entries.swap(run->toolEntries);
    }
    for (const auto &entry : entries)
        if (const auto why = publishTool(entry); !why.isEmpty())
            mSession->writeLine("warning", why);
}

void RunController::finish(const QString &status, const QJsonObject &exit)
{
    auto run = mRun;
    if (!run)
        return;
    if (run->debugWatch)
        disconnect(std::exchange(run->debugWatch, {}));
    if (run->debug && mDebug)
        mDebug->end();         // the debuggee is gone or going; the adapter is released
    publishPending(run.get()); // an isolated child's last results, before the run settles
    if (run->coupling && status == "succeeded")
        attachOutputs(*run);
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
    settleTool(*run, status, exit);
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
            .arg(run->toolId.isEmpty() ? QFileInfo(run->script).fileName() : run->toolId, status,
                 QDir::toNativeSeparators(run->folder)));
}

void RunController::writeRecord() const
{
    if (mRun)
        writeJson(mRun->folder + "/run.json", mRun->record);
}
}
