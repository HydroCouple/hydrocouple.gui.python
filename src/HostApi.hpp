/**
 * @file HostApi.hpp
 * @brief The application calls Python makes through `_swmmvis.call(method, arguments)`.
 * @details Each method takes a JSON object and answers `{"result": value}` or an error text.
 * Methods use SDK objects, so they run on the GUI thread: a call from another thread (a job) waits
 * while the GUI thread answers it. The calls that lend the live engine (`Instance.solver`,
 * `Instance.native_edit`, `Scope.end`) and `Run.wait` are refused off the GUI thread with status
 * WrongThread; a job edits the model with `inst.apply`, which runs on the GUI thread. Some calls
 * answer on any thread: `Host.on_gui_thread`, `Run.progress`, `Run.cancelled` (whether the
 * current run was asked to stop), `Output.location` (a located line in the plugin's Output) and
 * every `Console.` call (to the console sink). `Tool.publish` hands a tool's result or message to
 * the tool sink on the GUI thread; `Tools.get` and `Tools.list` ask the catalog sink. `Instance.solver` and
 * `Instance.native_edit` open a scope that Python ends with `Scope.end`; `Run.wait` refuses to
 * wait while a scope is open, because the SDK forbids an event loop inside one.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>

#include <functional>
#include <map>
#include <memory>

namespace OpenSWMM::Sdk
{
class ExtensionHost;
class IActivityEvents;
class IEngineLease;
class IModelInstance;
class IModelRuns;
class INativeEditScope;
class ISessionEvents;
}

namespace SwmmvisAutomation
{
class Participants;
class PythonExtensions;
/** @brief Dispatches Python's calls to the SDK; lives on the GUI thread. */
class HostApi final : public QObject
{
    Q_OBJECT
public:
    /** @brief Call outcome, as `_swmmvis.call` returns it to Python. */
    enum Status { Ok = 0, Refused = 1, WrongThread = 2 };
    /** @brief Create the dispatcher. @param[in] host Borrowed host. @param[in] parent Owner. */
    HostApi(OpenSWMM::Sdk::ExtensionHost *host, QObject *parent = nullptr);
    ~HostApi() override;
    /** @brief Handle one call; any thread.
     * @param[in] method Method name, such as `Instance.solver`.
     * @param[in] arguments UTF-8 JSON object.
     * @param[out] reply `{"result": value}` as UTF-8 JSON on success, otherwise the error text.
     * @return A Status. */
    int call(const QString &method, const QByteArray &arguments, QByteArray *reply);
    /** @brief End every open scope: abort edits and release leases. GUI thread.
     * @return The number of scopes that were open. */
    int closeScopes();
    /** @brief Receiver of `Run.progress`, called on the calling Python thread. */
    void setProgressSink(std::function<void(double, const QString &)> sink);
    /** @brief Receiver of `Console.` calls (method, arguments), called on the calling thread. */
    void setConsoleSink(std::function<void(const QString &, const QJsonObject &)> sink);
    /** @brief Answer of `Run.cancelled`, called on the calling Python thread. */
    void setCancelledSink(std::function<bool()> sink);
    /** @brief Receiver of `Tool.publish` on the GUI thread; returns why it was refused, or empty. */
    void setToolSink(std::function<QString(const QJsonObject &)> sink);
    /** @brief Answer of `Tools.` calls (method, arguments, why) on the GUI thread; why set when
     * refused. */
    void
    setCatalogSink(std::function<QJsonValue(const QString &, const QJsonObject &, QString *)> sink);
    /** @brief Answer of `Debug.breakpoints` (file to lines) on the GUI thread. */
    void setBreakpointsSink(std::function<QJsonObject()> sink);
    /** @brief The attached run participants, for `Participants.detach`. @param[in] participants
     * Borrowed; outlives the calls. */
    void setParticipants(Participants *participants) { mParticipants = participants; }
    /** @brief The Python extensions, for `Ui.status`. @param[in] extensions Borrowed. */
    void setExtensions(PythonExtensions *extensions) { mExtensions = extensions; }

private:
    Participants *mParticipants = nullptr;   ///< Borrowed; may be null.
    PythonExtensions *mExtensions = nullptr; ///< Borrowed; may be null.
    struct Scope;
    int answer(const QString &method, const QByteArray &arguments, QByteArray *reply);
    QJsonValue dispatch(const QString &method, const QJsonObject &arguments);
    OpenSWMM::Sdk::IModelInstance *instance(const QJsonObject &arguments) const;
    QJsonValue openScope(const QJsonObject &arguments, const QString &label);
    QJsonValue endScope(const QJsonObject &arguments);
    QJsonValue startRun(const QJsonObject &arguments);
    QJsonValue runStatus(const QJsonObject &arguments) const;
    QJsonValue waitForRun(const QJsonObject &arguments);

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    OpenSWMM::Sdk::IModelRuns *mRuns = nullptr;
    OpenSWMM::Sdk::ISessionEvents *mSessions = nullptr;
    OpenSWMM::Sdk::IActivityEvents *mActivity = nullptr;
    std::map<qint64, std::unique_ptr<Scope>> mScopes;
    qint64 mNextScope = 1;
    std::function<void(double, const QString &)> mProgress;
    std::function<void(const QString &, const QJsonObject &)> mConsole;
    std::function<bool()> mCancelled;
    std::function<QString(const QJsonObject &)> mTool;
    std::function<QJsonValue(const QString &, const QJsonObject &, QString *)> mCatalog;
    std::function<QJsonObject()> mBreakpoints;
};
}
