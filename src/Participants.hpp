/**
 * @file Participants.hpp
 * @brief Python participants in SWMMVis's own runs (coupling mode B), through IRunParticipants.
 * @details `swmmvis.participants.attach()` hands a Python adapter to the plugin on the GUI thread.
 * Participants registers one IRunParticipant for the active model's session; the application
 * then calls it on each run's thread, and it calls the Python adapter through the bridge, which
 * takes the GIL. While such a call is in progress on a thread, callInProgress() is true there, so
 * the plugin refuses calls into the application from it: the GUI thread may be waiting for the
 * run. Registrations are ended with no GIL held on the ending thread.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once

#include "bridge/swmmvis_bridge.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUuid>

#include <memory>

namespace OpenSWMM::Sdk
{
class ExtensionHost;
class IRunParticipants;
class ISessionEvents;
}

namespace SwmmvisAutomation
{
class PythonParticipant;

/** @brief The plugin's attached Python participants; GUI thread. */
class Participants final : public QObject
{
    Q_OBJECT
public:
    /** @param[in] host Borrowed host, valid until shutdown. @param[in] parent Owner. */
    explicit Participants(OpenSWMM::Sdk::ExtensionHost *host, QObject *parent = nullptr);
    ~Participants() override;
    /** @brief The bridge functions that call and release Python adapters, once Python started. */
    void setBridge(swmmvis_bridge_participant_call_fn call,
                   swmmvis_bridge_participant_release_fn release);
    /** @brief Attach a Python adapter to the active model's runs.
     * @param[in] python New reference, owned on success. @param[in] interval Simulated seconds.
     * @param[out] reply `{"id", "model"}` on success, otherwise the reason.
     * @return True when attached. */
    bool attach(void *python, double interval, QByteArray *reply);
    /** @brief End an attachment. @param[in] id Its identity. @param[out] error Why not.
     * @return True when it was attached. */
    bool detach(const QString &id, QString *error);
    /** @brief End every attachment (plugin shutdown). */
    void detachAll();
    /** @return Whether this thread is inside a participant call. */
    static bool callInProgress();

private:
    struct Attachment;
    void end(const QString &id);

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    OpenSWMM::Sdk::IRunParticipants *mParticipants = nullptr;
    OpenSWMM::Sdk::ISessionEvents *mSessions = nullptr;
    swmmvis_bridge_participant_call_fn mCall = nullptr;
    swmmvis_bridge_participant_release_fn mRelease = nullptr;
    QHash<QString, std::shared_ptr<Attachment>> mAttachments;
};
}
