/**
 * @file HostApi.cpp
 * @brief The application calls Python makes; see HostApi.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "HostApi.hpp"

#include "Participants.hpp"
#include "PythonExtensions.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IActivityEvents.hpp>
#include <sdk/IApplicationServices.hpp>
#include <sdk/IEngineLease.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IModelRuns.hpp>
#include <sdk/INativeEditScope.hpp>
#include <sdk/ISessionEvents.hpp>

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QThread>
#include <QTimer>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
/** @brief A refused call; its text goes back to Python. */
struct Refusal {
    QString text;
};
QString text(const QUuid &id)
{
    return id.toString(QUuid::WithoutBraces);
}
QJsonObject describe(IModelInstance *instance)
{
    return {
        {"id", text(instance->id())}, {"title", instance->title()}, {"path", instance->inpPath()}};
}
QString phaseName(ProcessPhase phase)
{
    switch (phase) {
    case ProcessPhase::Queued:
        return QStringLiteral("queued");
    case ProcessPhase::Running:
        return QStringLiteral("running");
    case ProcessPhase::Succeeded:
        return QStringLiteral("succeeded");
    case ProcessPhase::Failed:
        return QStringLiteral("failed");
    case ProcessPhase::Cancelled:
        return QStringLiteral("cancelled");
    }
    return {};
}
// Selection kinds are SelectionManager object kinds; SDK 1.13 does not list them.
const char *const selectionKinds[] = {nullptr, "nodes", "links", "subcatchments", "gages"};
}

/** @brief One open read lease or native edit. */
struct HostApi::Scope {
    std::unique_ptr<IEngineLease> lease;
    std::unique_ptr<INativeEditScope> edit;
};

HostApi::HostApi(ExtensionHost *host, QObject *parent)
    : QObject(parent), mHost(host), mRuns(qobject_cast<IModelRuns *>(host->lifetime())),
      mSessions(qobject_cast<ISessionEvents *>(host->lifetime())),
      mActivity(qobject_cast<IActivityEvents *>(host->lifetime()))
{
}

HostApi::~HostApi() = default;

int HostApi::call(const QString &method, const QByteArray &arguments, QByteArray *reply)
{
    const bool gui = QThread::currentThread() == thread();
    if (method == "Host.on_gui_thread") {
        *reply = gui ? R"({"result":true})" : R"({"result":false})";
        return Ok;
    }
    // A participant's run.log(): queued for the GUI thread, so it never waits.
    if (method == "Participants.log") {
        const auto values = QJsonDocument::fromJson(arguments).object();
        if (mParticipants)
            mParticipants->log(values["id"].toString(), values["operation"].toString(),
                               values["text"].toString());
        *reply = R"({"result":null})";
        return Ok;
    }
    // A run participant's thread: the GUI thread may be waiting for this run.
    if (Participants::callInProgress()) {
        *reply = tr("SWMMVis calls are not available inside a run participant; use run.log() or "
                    "act after the run (%1).")
                     .arg(method)
                     .toUtf8();
        return Refused;
    }
    if (method == "Run.progress") {
        const auto values = QJsonDocument::fromJson(arguments).object();
        if (mProgress)
            mProgress(values["fraction"].toDouble(), values["text"].toString());
        *reply = R"({"result":null})";
        return Ok;
    }
    if (method == "Run.cancelled") {
        *reply = mCancelled && mCancelled() ? R"({"result":true})" : R"({"result":false})";
        return Ok;
    }
    if (method.startsWith(QLatin1String("Console."))) {
        if (mConsole)
            mConsole(method, QJsonDocument::fromJson(arguments).object());
        *reply = R"({"result":null})";
        return Ok;
    }
    if (method == "Output.location") {
        const auto values = QJsonDocument::fromJson(arguments).object();
        mHost->console()->appendLocation(values["level"].toString(), values["text"].toString(),
                                         values["path"].toString(), values["line"].toInt());
        *reply = R"({"result":null})";
        return Ok;
    }
    if (gui)
        return answer(method, arguments, reply);
    if (method == "Instance.solver" || method == "Instance.native_edit" || method == "Scope.end") {
        *reply =
            tr("%1() lends the live engine and works only on the SWMMVis GUI thread; this call "
               "came from another thread (a job). From a job, change the model with "
               "inst.apply(label, fn), which runs fn on the GUI thread inside one undoable "
               "edit.")
                .arg(method)
                .toUtf8();
        return WrongThread;
    }
    if (method == "Run.wait") {
        *reply = tr("Run.wait() runs on the GUI thread only.").toUtf8();
        return WrongThread;
    }
    // Everything else is answered by the GUI thread while this thread waits.
    int status = Refused;
    const bool posted = QMetaObject::invokeMethod(
        this, [&]() { status = answer(method, arguments, reply); }, Qt::BlockingQueuedConnection);
    if (!posted)
        *reply = tr("SWMMVis could not answer %1 on its GUI thread.").arg(method).toUtf8();
    return posted ? status : int(Refused);
}

void HostApi::setCancelledSink(std::function<bool()> sink)
{
    mCancelled = std::move(sink);
}

void HostApi::setToolSink(std::function<QString(const QJsonObject &)> sink)
{
    mTool = std::move(sink);
}

void HostApi::setCatalogSink(
    std::function<QJsonValue(const QString &, const QJsonObject &, QString *)> sink)
{
    mCatalog = std::move(sink);
}

void HostApi::setBreakpointsSink(std::function<QJsonObject()> sink)
{
    mBreakpoints = std::move(sink);
}

void HostApi::setProgressSink(std::function<void(double, const QString &)> sink)
{
    mProgress = std::move(sink);
}

void HostApi::setConsoleSink(std::function<void(const QString &, const QJsonObject &)> sink)
{
    mConsole = std::move(sink);
}

int HostApi::answer(const QString &method, const QByteArray &arguments, QByteArray *reply)
{
    try {
        const auto document = QJsonDocument::fromJson(arguments);
        if (!document.isObject())
            throw Refusal{tr("The arguments of %1 are not a JSON object.").arg(method)};
        const QJsonObject result{{"result", dispatch(method, document.object())}};
        *reply = QJsonDocument(result).toJson(QJsonDocument::Compact);
        return Ok;
    } catch (const Refusal &refusal) {
        *reply = refusal.text.toUtf8();
        return Refused;
    }
}

int HostApi::closeScopes()
{
    const int open = int(mScopes.size());
    for (auto &[id, scope] : mScopes)
        if (scope->edit)
            scope->edit->abort();
    mScopes.clear();
    return open;
}

QJsonValue HostApi::dispatch(const QString &method, const QJsonObject &arguments)
{
    if (method == "Tool.publish") {
        const auto why = mTool ? mTool(arguments) : tr("No tool is running.");
        if (!why.isEmpty())
            throw Refusal{why};
        return {};
    }
    if (method.startsWith(QLatin1String("Tools."))) {
        QString why = mCatalog ? QString() : tr("Python tools are not available.");
        const auto value = mCatalog ? mCatalog(method, arguments, &why) : QJsonValue();
        if (!why.isEmpty())
            throw Refusal{why};
        return value;
    }
    if (method == "Debug.breakpoints")
        return mBreakpoints ? mBreakpoints() : QJsonObject{};
    if (method == "Ui.status") {
        if (mExtensions)
            mExtensions->setStatus(arguments["name"].toString(), arguments["state"].toString(),
                                   arguments["reason"].toString());
        return {};
    }
    if (method == "Participants.configure") {
        QString why = tr("Run participants are unavailable.");
        if (!mParticipants ||
            !mParticipants->configure(arguments["id"].toString(), arguments["name"].toString(),
                                      arguments["tool"].toString(), &why))
            throw Refusal{why};
        return {};
    }
    if (method == "Participants.detach") {
        QString why = tr("Run participants are unavailable.");
        if (!mParticipants || !mParticipants->detach(arguments["id"].toString(), &why))
            throw Refusal{why};
        return {};
    }
    if (method == "App.instances") {
        QJsonArray instances;
        for (auto *candidate : mHost->instances())
            if (candidate->isOpen())
                instances.append(describe(candidate));
        return instances;
    }
    if (method == "App.active_instance") {
        auto *active = mHost->activeInstance();
        return active && active->isOpen() ? QJsonValue(describe(active)) : QJsonValue();
    }
    if (method == "Instance.selection") {
        QJsonObject names{{"nodes", QJsonArray()},
                          {"links", QJsonArray()},
                          {"subcatchments", QJsonArray()},
                          {"gages", QJsonArray()}};
        for (const auto &entry : instance(arguments)->selection()) {
            const int kind = entry.value("type").toInt();
            if (kind >= 1 && kind <= 4) {
                auto list = names[selectionKinds[kind]].toArray();
                list.append(entry.value("name").toString());
                names[selectionKinds[kind]] = list;
            }
        }
        return names;
    }
    if (method == "Instance.select") {
        auto *model = instance(arguments);
        QList<QVariantMap> objects;
        for (int kind = 1; kind <= 4; ++kind)
            for (const auto &name : arguments[selectionKinds[kind]].toArray())
                objects.append({{"type", kind}, {"name", name.toString()}});
        model->select(objects);
        return {};
    }
    if (method == "Instance.attributes")
        return QJsonObject::fromVariantMap(instance(arguments)->attributes(
            arguments["category"].toString(), arguments["name"].toString()));
    if (method == "Instance.snapshot") {
        QString error;
        const auto path = instance(arguments)->snapshot(&error);
        if (path.isEmpty())
            throw Refusal{tr("SWMMVis could not write a snapshot: %1").arg(error)};
        return path;
    }
    if (method == "Instance.solver")
        return openScope(arguments, {});
    if (method == "Instance.native_edit") {
        const auto label = arguments["label"].toString();
        if (label.isEmpty())
            throw Refusal{tr("inst.native_edit(label) needs a label for its undo step.")};
        return openScope(arguments, label);
    }
    if (method == "Scope.end")
        return endScope(arguments);
    if (method == "Instance.run")
        return startRun(arguments);
    if (method == "Run.status")
        return runStatus(arguments);
    if (method == "Run.wait")
        return waitForRun(arguments);
    if (method == "Run.artifacts") {
        if (!mRuns)
            throw Refusal{tr("This SWMMVis offers no runs with options (SDK 1.13).")};
        const auto files = mRuns->runArtifacts(QUuid(arguments["operation"].toString()));
        return QJsonObject{{"inp", files.inputPath},
                           {"rpt", files.reportPath},
                           {"out", files.outputPath},
                           {"surface", files.surfaceOutputPath},
                           {"other", QJsonArray::fromStringList(files.other)},
                           {"complete", files.complete}};
    }
    if (method == "Plots.variables") {
        QJsonArray variables;
        for (const auto &variable :
             mHost->plots()->variables(instance(arguments), arguments["category"].toString()))
            variables.append(QJsonObject::fromVariantMap(variable));
        return variables;
    }
    if (method == "Plots.time_series") {
        if (!mHost->plots()->timeSeries(instance(arguments), arguments["category"].toString(),
                                        arguments["name"].toString(), arguments["key"].toString()))
            throw Refusal{tr("SWMMVis could not plot %1 %2: the model needs active results "
                             "with that object and variable.")
                              .arg(arguments["category"].toString(), arguments["name"].toString())};
        return {};
    }
    throw Refusal{tr("SWMMVis Automation has no call %1.").arg(method)};
}

IModelInstance *HostApi::instance(const QJsonObject &arguments) const
{
    const QUuid id(arguments["instance"].toString());
    for (auto *candidate : mHost->instances())
        if (candidate->id() == id) {
            if (!candidate->isOpen())
                throw Refusal{tr("The model %1 is closed.").arg(candidate->title())};
            return candidate;
        }
    throw Refusal{tr("No open model has the id %1.").arg(text(id))};
}

QJsonValue HostApi::openScope(const QJsonObject &arguments, const QString &label)
{
    auto *model = instance(arguments);
    auto scope = std::make_unique<Scope>();
    QString error;
    void *engine = nullptr;
    if (label.isEmpty()) {
        scope->lease = model->acquireLease(LeaseKind::Read, &error);
        engine = scope->lease ? scope->lease->engine() : nullptr;
    } else {
        scope->edit = model->nativeEdit(label, &error);
        engine = scope->edit ? scope->edit->engine() : nullptr;
    }
    if (!engine)
        throw Refusal{tr("SWMMVis did not lend the engine of %1: %2").arg(model->title(), error)};
    const qint64 id = mNextScope++;
    mScopes[id] = std::move(scope);
    // A string: JSON numbers are doubles and cannot hold every address.
    return QJsonObject{{"scope", id}, {"engine", QString::number(quintptr(engine))}};
}

QJsonValue HostApi::endScope(const QJsonObject &arguments)
{
    const auto found = mScopes.find(arguments["scope"].toInteger());
    if (found == mScopes.end())
        throw Refusal{tr("That engine scope has already ended.")};
    auto scope = std::move(found->second);
    mScopes.erase(found);
    QString error;
    if (scope->edit && arguments["commit"].toBool() && !scope->edit->commit(&error))
        throw Refusal{tr("SWMMVis did not commit the edit: %1").arg(error)};
    if (scope->edit && !arguments["commit"].toBool())
        scope->edit->abort(&error);
    return {};
}

QJsonValue HostApi::startRun(const QJsonObject &arguments)
{
    auto *model = instance(arguments);
    if (!mRuns || !mSessions)
        throw Refusal{tr("This SWMMVis offers no runs with options (SDK 1.13).")};
    RunRequest request;
    for (const auto &session : mSessions->stateSnapshot().sessions)
        if (session.status == SessionStatus::Ready &&
            mSessions->resolveSession(session.sessionId) == model) {
            request.sessionId = session.sessionId;
            request.loadGeneration = session.loadGeneration;
        }
    if (request.sessionId.isNull())
        throw Refusal{tr("The model %1 is not ready to run.").arg(model->title())};
    request.label = arguments["label"].toString();
    request.interactive = arguments["interactive"].toBool();
    request.overwriteOutputs = arguments["overwrite"].toBool();
    QString error;
    const auto operation = mRuns->startRun(request, &error);
    if (operation.isNull())
        throw Refusal{tr("SWMMVis refused the run: %1").arg(error)};
    return QJsonObject{{"operation", text(operation)}};
}

QJsonValue HostApi::runStatus(const QJsonObject &arguments) const
{
    if (!mActivity)
        throw Refusal{tr("This SWMMVis offers no activity events (SDK 1.13).")};
    const QUuid id(arguments["operation"].toString());
    for (const auto &process : mActivity->activitySnapshot().processes)
        if (process.operationId == id)
            return QJsonObject{{"phase", phaseName(process.phase)}, {"error", process.error}};
    throw Refusal{tr("SWMMVis has no run %1.").arg(text(id))};
}

QJsonValue HostApi::waitForRun(const QJsonObject &arguments)
{
    if (!mScopes.empty())
        throw Refusal{tr("run.wait() cannot wait inside inst.solver() or inst.native_edit(): "
                         "waiting lets the application handle events, which the engine's lender "
                         "forbids. Wait after the with block.")};
    const QUuid id(arguments["operation"].toString());
    const auto terminal = [this, &arguments] {
        const auto phase = runStatus(arguments).toObject()["phase"].toString();
        return phase != "queued" && phase != "running";
    };
    if (!terminal()) {
        QEventLoop loop;
        mActivity->observeActivity(&loop, {{ActivityEventKind::OperationFinished}, id, {}},
                                   [&loop](const ActivityEvent &) { loop.quit(); });
        const double timeout = arguments["timeout"].toDouble(-1);
        if (timeout >= 0)
            QTimer::singleShot(int(timeout * 1000), &loop, &QEventLoop::quit);
        // The run may have settled between the first look and the subscription.
        if (!terminal())
            loop.exec();
    }
    return runStatus(arguments);
}
}
