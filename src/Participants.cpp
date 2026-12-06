/**
 * @file Participants.cpp
 * @brief Python participants in SWMMVis's own runs (coupling mode B).
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "Participants.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IRunParticipants.hpp>
#include <sdk/ISessionEvents.hpp>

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

/** @brief The IRunParticipant the application calls; forwards to the Python adapter. */
class PythonParticipant final : public IRunParticipant
{
public:
    PythonParticipant(void *python, swmmvis_bridge_participant_call_fn call)
        : mPython(python), mCall(call)
    {
    }
    bool prepare(const RunStep &step, QString *error) override
    {
        char text[4096] = {};
        if (invoke("prepare", step, nullptr, text, sizeof text) == 0)
            return true;
        if (error)
            *error = QString::fromUtf8(text);
        return false;
    }
    void beforeStep(const RunStep &step) override { raise("before_step", step, nullptr); }
    void afterStep(const RunStep &step) override { raise("after_step", step, nullptr); }
    void finish(const RunStep &step, ProcessPhase outcome) override
    {
        raise("finish", step, outcomeText(outcome));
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
        if (invoke(method, step, outcome, text, sizeof text) != 0)
            throw std::runtime_error(text);
    }

    void *mPython;
    swmmvis_bridge_participant_call_fn mCall;
};

/** @brief One attachment: the registration, its context and the Python reference. */
struct Participants::Attachment {
    QUuid session;
    QString model;
    void *python = nullptr;
    std::unique_ptr<PythonParticipant> participant;
    std::unique_ptr<QObject> context; ///< Ends the registration if it is destroyed first.
};

Participants::Participants(ExtensionHost *host, QObject *parent)
    : QObject(parent), mHost(host),
      mParticipants(qobject_cast<IRunParticipants *>(host->lifetime())),
      mSessions(qobject_cast<ISessionEvents *>(host->lifetime()))
{
    // The application ends a registration when its session closes; release the Python side.
    if (mSessions)
        mSessions->observeState(
            this, {{StateEventKind::SessionClosed}, {}}, [this](const StateEvent &event) {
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
    auto attachment = std::make_shared<Attachment>();
    attachment->session = session;
    attachment->model = instance->title();
    attachment->participant = std::make_unique<PythonParticipant>(python, mCall);
    attachment->context = std::make_unique<QObject>();
    QString error;
    if (!mParticipants->registerRunParticipant(session, attachment->participant.get(),
                                               attachment->context.get(), interval, &error))
        return refuse(error);
    attachment->python = python;
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    mAttachments.insert(id, attachment);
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
}
}
