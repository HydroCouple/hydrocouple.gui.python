/**
 * @file Participants.cpp
 * @brief Python participants in SWMMVis's own runs (coupling mode B).
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "Participants.hpp"
#include "PythonSession.hpp"
#include "WorkspaceModel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IRunParticipants.hpp>
#include <sdk/ISessionEvents.hpp>
#include <sdk/IToolRuns.hpp>

#include <QFileInfo>
#include <QJsonDocument>
#include <QThread>

#include <stdexcept>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
thread_local bool tInParticipant = false;

/** @brief Marks this thread as inside a participant call for its scope. */
struct InCall {
    InCall() { tInParticipant = true; }
    ~InCall() { tInParticipant = false; }
};

const char *outcomeText(ProcessPhase phase)
{
    switch (phase) {
    case ProcessPhase::Succeeded:
        return "succeeded";
    case ProcessPhase::Cancelled:
        return "cancelled";
    default:
        return "failed";
    }
}
}

/** @brief The IRunParticipant the application calls; forwards to the Python adapter and posts the
 * run's History record to the GUI thread, in call order. */
class PythonParticipant final : public IRunParticipant
{
public:
    PythonParticipant(void *python, swmmvis_bridge_participant_call_fn call, Participants *owner,
                      QString id)
        : mPython(python), mCall(call), mOwner(owner), mId(std::move(id))
    {
    }
    bool prepare(const RunStep &step, QString *error) override
    {
        const auto operation = step.operationId.toString(QUuid::WithoutBraces);
        post([id = mId, operation](Participants *owner) { owner->beginRecord(id, operation); });
        char text[4096] = {};
        if (invoke("prepare", step, nullptr, text, sizeof text) == 0)
            return true;
        const auto why = QString::fromUtf8(text);
        post([id = mId, operation, why](Participants *owner) {
            owner->endRecord(id, operation, "failed", why);
        });
        if (error)
            *error = why;
        return false;
    }
    void beforeStep(const RunStep &step) override { raise("before_step", step, nullptr); }
    void afterStep(const RunStep &step) override { raise("after_step", step, nullptr); }
    void finish(const RunStep &step, ProcessPhase phase) override
    {
        const auto operation = step.operationId.toString(QUuid::WithoutBraces);
        const QString outcome = QString::fromLatin1(outcomeText(phase));
        char text[4096] = {};
        const bool ok = invoke("finish", step, outcomeText(phase), text, sizeof text) == 0;
        const auto error = ok ? QString() : QString::fromUtf8(text);
        post([id = mId, operation, outcome, error](Participants *owner) {
            owner->endRecord(id, operation, error.isEmpty() ? outcome : "failed", error);
        });
        if (!ok)
            throw std::runtime_error(text);
    }

private:
    int invoke(const char *method, const RunStep &step, const char *outcome, char *error,
               size_t size)
    {
        const auto operation = step.operationId.toString(QUuid::WithoutBraces).toUtf8();
        const swmmvis_bridge_step value{step.engine, step.simSeconds, step.dtSeconds,
                                        operation.constData()};
        InCall inCall;
        return mCall(mPython, method, &value, outcome, error, size);
    }
    void raise(const char *method, const RunStep &step, const char *outcome)
    {
        char text[4096] = {};
        if (invoke(method, step, outcome, text, sizeof text) == 0)
            return;
        const auto operation = step.operationId.toString(QUuid::WithoutBraces);
        const auto why = QString::fromUtf8(text);
        post([id = mId, operation, why](Participants *owner) {
            owner->appendRecord(id, operation, "error", why);
        });
        throw std::runtime_error(text);
    }
    /** @brief Queue work for the owner on the GUI thread. The owner outlives every call: it
     * ends all registrations, which waits for calls in progress, before it is destroyed. */
    template <typename Work> void post(Work work)
    {
        QMetaObject::invokeMethod(
            mOwner, [owner = mOwner, work]() { work(owner); }, Qt::QueuedConnection);
    }

    void *mPython;
    swmmvis_bridge_participant_call_fn mCall;
    Participants *mOwner;
    QString mId;
};

/** @brief One attachment: the registration, its context and the Python reference. */
struct Participants::Attachment {
    QUuid session;
    QString model;
    QString name; ///< The run configuration's name, if attached from one.
    QString tool; ///< Its History tool id; empty for none.
    double interval = 0.;
    QHash<QString, QUuid> records; ///< Open History records by run operation id.
    void *python = nullptr;
    std::unique_ptr<PythonParticipant> participant;
    std::unique_ptr<QObject> context; ///< Ends the registration if it is destroyed first.
};

Participants::Participants(ExtensionHost *host, QObject *parent)
    : QObject(parent), mHost(host),
      mParticipants(qobject_cast<IRunParticipants *>(host->lifetime())),
      mSessions(qobject_cast<ISessionEvents *>(host->lifetime()))
{
    // A closing model's runs are over: end its attachments (the application ends the
    // registration itself when the window goes) and release the Python side.
    if (mSessions)
        mSessions->observeState(
            this, {{StateEventKind::SessionClosing, StateEventKind::SessionClosed}, {}},
            [this](const StateEvent &event) {
                QStringList ended;
                for (auto it = mAttachments.cbegin(); it != mAttachments.cend(); ++it)
                    if (it.value()->session == event.session.sessionId)
                        ended << it.key();
                for (const auto &id : ended)
                    end(id);
            });
}

Participants::~Participants()
{
    detachAll();
}

void Participants::setBridge(swmmvis_bridge_participant_call_fn call,
                             swmmvis_bridge_participant_release_fn release)
{
    mCall = call;
    mRelease = release;
}

bool Participants::callInProgress()
{
    return tInParticipant;
}

bool Participants::attach(void *python, double interval, QByteArray *reply)
{
    const auto refuse = [reply](const QString &text) {
        *reply = text.toUtf8();
        return false;
    };
    if (QThread::currentThread() != thread())
        return refuse(tr("attach() runs on the SWMMVis GUI thread only."));
    if (!mParticipants || !mSessions)
        return refuse(tr("This SWMMVis has no run participants (SDK 1.13 IRunParticipants)."));
    if (!mCall || !mRelease)
        return refuse(tr("Python has not started."));
    auto *instance = mHost->activeInstance();
    QUuid session;
    if (instance)
        for (const auto &state : mSessions->stateSnapshot().sessions)
            if (mSessions->resolveSession(state.sessionId) == instance)
                session = state.sessionId;
    if (session.isNull())
        return refuse(tr("Open a model first: a participant is attached to the active model."));
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto attachment = std::make_shared<Attachment>();
    attachment->session = session;
    attachment->model = instance->title();
    attachment->interval = interval;
    attachment->participant = std::make_unique<PythonParticipant>(python, mCall, this, id);
    attachment->context = std::make_unique<QObject>();
    QString error;
    if (!mParticipants->registerRunParticipant(session, attachment->participant.get(),
                                               attachment->context.get(), interval, &error))
        return refuse(error);
    attachment->python = python;
    mAttachments.insert(id, attachment);
    emit changed();
    *reply = QJsonDocument(
                 QJsonObject{{"result", QJsonObject{{"id", id}, {"model", attachment->model}}}})
                 .toJson(QJsonDocument::Compact);
    return true;
}

bool Participants::detach(const QString &id, QString *error)
{
    if (!mAttachments.contains(id)) {
        if (error)
            *error = tr("No participant is attached as %1.").arg(id);
        return false;
    }
    end(id);
    return true;
}

void Participants::detachAll()
{
    const auto ids = mAttachments.keys();
    for (const auto &id : ids)
        end(id);
}

void Participants::end(const QString &id)
{
    const auto attachment = mAttachments.take(id);
    if (!attachment)
        return;
    // No GIL is held here (calls from Python release it first), so a run-thread call waiting for
    // the GIL can finish and let the unregister return.
    if (mParticipants)
        mParticipants->unregisterRunParticipant(attachment->session, attachment->participant.get());
    if (mRelease && attachment->python)
        mRelease(attachment->python);
    // Records of runs still in progress: the participant is not called again.
    if (auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime()))
        for (const auto &record : std::as_const(attachment->records))
            tools->finishToolRun(record, ToolRunOutcome::Cancelled, tr("Detached during the run."));
    emit changed();
}

void Participants::setServices(WorkspaceModel *workspaces, PythonSession *session)
{
    mWorkspaces = workspaces;
    mSession = session;
}

bool Participants::attachConfiguration(const QVariantMap &configuration, QString *why)
{
    const auto refuse = [why](const QString &text) {
        if (why)
            *why = text;
        return false;
    };
    const auto name = configuration["name"].toString();
    const auto tool = configuration["tool"].toString();
    const auto driver = configuration["script"].toString();
    if (!attachedModel(tool).isEmpty())
        return refuse(tr("%1 is already attached to %2.").arg(name, attachedModel(tool)));
    if (!mHost->activeInstance())
        return refuse(tr("Open a model first: a participant is attached to the active model."));
    if (!QFileInfo(driver).isFile())
        return refuse(tr("%1: its driver %2 is not a file.").arg(name, driver));
    // Before Python starts: an untrusted workspace's driver runs no code at all.
    QString environment, reason;
    if (mWorkspaces && !mWorkspaces->checkRun(driver, &environment, &reason))
        return refuse(reason);
    if (!mSession || !mSession->ensureStarted())
        return refuse(tr("Python did not start; Output says why."));
    const auto parameters =
        QJsonDocument(QJsonObject::fromVariantMap(configuration["parameters"].toMap()))
            .toJson(QJsonDocument::Compact);
    const QByteArray source = "import swmmvis.participants as _participants\n"
                              "_participants._attach_configuration(" +
                              PythonSession::literal(driver) + ", " + PythonSession::literal(name) +
                              ", " +
                              QByteArray::number(configuration["interval"].toDouble(), 'g', 17) +
                              ", " + PythonSession::literal(QString::fromUtf8(parameters)) + ", " +
                              PythonSession::literal(tool) + ", " +
                              PythonSession::literal(configuration["workspace"].toString()) + ")\n";
    QString error;
    if (!mSession->runSource(source, &error))
        return refuse(tr("%1 did not attach: %2").arg(name, error));
    if (attachedModel(tool).isEmpty())
        return refuse(tr("%1 did not attach.").arg(name));
    return true;
}

bool Participants::detachConfiguration(const QString &tool)
{
    for (auto it = mAttachments.cbegin(); it != mAttachments.cend(); ++it)
        if (!tool.isEmpty() && it.value()->tool == tool) {
            const QString id = it.key(); // end() removes the entry
            end(id);
            return true;
        }
    return false;
}

QString Participants::attachedModel(const QString &tool) const
{
    for (const auto &attachment : mAttachments)
        if (!tool.isEmpty() && attachment->tool == tool)
            return attachment->model;
    return {};
}

bool Participants::configure(const QString &id, const QString &name, const QString &tool,
                             QString *why)
{
    const auto attachment = mAttachments.value(id);
    if (!attachment) {
        if (why)
            *why = tr("No participant is attached as %1.").arg(id);
        return false;
    }
    attachment->name = name;
    attachment->tool = tool;
    emit changed();
    return true;
}

void Participants::log(const QString &id, const QString &operation, const QString &text)
{
    QMetaObject::invokeMethod(
        this, [this, id, operation, text]() { appendRecord(id, operation, "info", text); },
        Qt::QueuedConnection);
}

void Participants::beginRecord(const QString &id, const QString &operation)
{
    const auto attachment = mAttachments.value(id);
    auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime());
    if (!attachment || attachment->tool.isEmpty() || !tools)
        return;
    ToolRunRequest request;
    request.toolId = attachment->tool;
    request.title = tr("Run of %1").arg(attachment->model);
    request.inputs = attachment->interval > 0
                         ? tr("Called every %1 simulated s").arg(attachment->interval)
                         : tr("Called at every step");
    request.sessionId = attachment->session;
    const auto record = tools->beginToolRun(request, this);
    if (!record.isNull())
        attachment->records.insert(operation, record);
}

void Participants::appendRecord(const QString &id, const QString &operation, const QString &level,
                                const QString &text)
{
    const auto attachment = mAttachments.value(id);
    auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime());
    const auto record = attachment ? attachment->records.value(operation) : QUuid();
    if (tools && !record.isNull())
        tools->appendToolMessage(record, level, text); // also mirrored to the logs
    else
        mHost->console()->append(level, text);
}

void Participants::endRecord(const QString &id, const QString &operation, const QString &outcome,
                             const QString &error)
{
    const auto attachment = mAttachments.value(id);
    auto *tools = qobject_cast<IToolRuns *>(mHost->lifetime());
    if (!attachment || !tools)
        return;
    const auto record = attachment->records.take(operation);
    if (record.isNull())
        return;
    if (outcome == "succeeded")
        tools->finishToolRun(record, ToolRunOutcome::Succeeded, tr("The run succeeded."));
    else if (outcome == "cancelled")
        tools->finishToolRun(record, ToolRunOutcome::Cancelled, tr("The run was canceled."));
    else
        tools->finishToolRun(record, ToolRunOutcome::Failed,
                             error.isEmpty() ? tr("The run failed.") : error);
}
}
