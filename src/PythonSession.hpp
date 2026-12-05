/**
 * @file PythonSession.hpp
 * @brief The embedded interpreter's state: not started, running or disabled.
 * @details The single source of truth for Python in this window's process; commands and views read
 * it. The interpreter starts on first use and is never finalized or started again (plan C2). On
 * start it loads the bundled libpython with global symbol visibility, then the bridge library,
 * starts the interpreter, reads the bindings' external-engine marker, imports the engine bindings
 * if the marker names the application's engine, and runs the preflight. A failed preflight
 * disables Python for the rest of the session and names the values it compared. Scripts run on
 * the GUI thread (interactive mode); their calls into the application go to HostApi.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include "RuntimeLayout.hpp"

#include <QObject>
#include <QString>

namespace OpenSWMM::Sdk
{
class IConsole;
}

namespace SwmmvisAutomation
{
class HostApi;

/** @brief Embedded interpreter state for one plugin instance; GUI thread only. */
class PythonSession final : public QObject
{
    Q_OBJECT
    /** @brief `not-started`, `running` or `disabled`. */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** @brief Why Python is disabled; empty otherwise. */
    Q_PROPERTY(QString reason READ reason NOTIFY changed)
    /** @brief Engine ABI tag from the application's manifest. */
    Q_PROPERTY(QString hostAbiTag READ hostAbiTag CONSTANT)
    /** @brief `ENGINE_ABI_TAG` from the bindings' `openswmm/_external_engine.py`, once read. */
    Q_PROPERTY(QString markerAbiTag READ markerAbiTag NOTIFY changed)
    /** @brief `openswmm.engine.abi_tag()` once the bindings are imported. */
    Q_PROPERTY(QString pythonAbiTag READ pythonAbiTag NOTIFY changed)
    /** @brief Engine images counted by the preflight; -1 before it runs. */
    Q_PROPERTY(int engineImages READ engineImages NOTIFY changed)
    /** @brief OpenMP runtimes counted by the preflight; -1 before it runs. */
    Q_PROPERTY(int openMpImages READ openMpImages NOTIFY changed)
    /** @brief Interpreter starts made by this session: 0 or 1. */
    Q_PROPERTY(int starts READ starts NOTIFY changed)
public:
    /** @brief Create a session that has not started Python.
     * @param[in] layout Runtime paths beside the plugin.
     * @param[in] hostAbiTag ExtensionHost::manifest().engineAbiTag.
     * @param[in] console Borrowed Output channel, valid until detach().
     * @param[in] api Handler of Python's calls into the application, valid until detach().
     * @param[in] parent Owner. */
    PythonSession(RuntimeLayout layout, QString hostAbiTag, OpenSWMM::Sdk::IConsole *console,
                  HostApi *api, QObject *parent = nullptr);
    QString state() const { return mState; }
    QString reason() const { return mReason; }
    QString hostAbiTag() const { return mHostAbiTag; }
    QString markerAbiTag() const { return mMarkerAbiTag; }
    QString pythonAbiTag() const { return mPythonAbiTag; }
    int engineImages() const { return mEngineImages; }
    int openMpImages() const { return mOpenMpImages; }
    int starts() const { return mStarts; }
    /** @brief Start Python if it has not started, then have Python print
     * `openswmm.engine.abi_tag()` to Output. A disabled session prints why instead. */
    void printEngineAbiTag();
    /** @brief Start Python if needed and run a script file on the GUI thread as `__main__`.
     * @details Its printed output and any traceback go to Output. Engine scopes the script left
     * open are ended afterwards. Refused while another script runs.
     * @param[in] path Script file. @return True when the script finished without an exception. */
    Q_INVOKABLE bool runFile(const QString &path);
    /** @brief Stop Python from calling into this plugin; call before the plugin unloads. */
    void detach();

signals:
    /** @brief A property changed. */
    void changed();

private:
    bool start();
    void disable(const QString &reason);
    void write(const QString &level, const QString &text);
    static void receive(void *context, const char *utf8, size_t size);
    static int handleCall(void *context, const char *method, const char *arguments, size_t size,
                          void (*reply)(void *, const char *, size_t), void *replyContext);

    RuntimeLayout mLayout;
    QString mHostAbiTag;
    OpenSWMM::Sdk::IConsole *mConsole = nullptr;
    HostApi *mApi = nullptr;
    bool mBusy = false; ///< A script or check is running; Python may be waiting in an event loop.
    QString mState = QStringLiteral("not-started");
    QString mReason;
    QString mMarkerAbiTag;
    QString mPythonAbiTag;
    int mEngineImages = -1;
    int mOpenMpImages = -1;
    int mStarts = 0;
    void *mRun = nullptr;    ///< swmmvis_bridge_run_fn once started.
    void *mDetach = nullptr; ///< swmmvis_bridge_detach_fn once started.
};
}
