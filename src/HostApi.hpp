/**
 * @file HostApi.hpp
 * @brief The application calls Python makes through `_swmmvis.call(method, arguments)`.
 * @details Each method takes a JSON object and answers `{"result": value}` or an error text.
 * Every method uses SDK objects, so every method runs on the GUI thread only; a call from another
 * thread is refused with status WrongThread. `Instance.solver` and `Instance.native_edit` open a
 * scope (a read lease or a native edit) that Python ends with `Scope.end`; `Run.wait` refuses to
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

private:
    struct Scope;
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
};
}
