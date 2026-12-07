/**
 * @file DebugSession.hpp
 * @brief One debug session at a time: the adapter, what is paused where, and the step commands.
 * @details start() runs debugpy's adapter (`python -I -B -m debugpy.adapter`, the base runtime's
 * Python) as a child whose standard streams carry the Debug Adapter Protocol (DebugAdapter), sends
 * `initialize` and then `attach` with `listen` on a free port of 127.0.0.1, and returns the port.
 * The debuggee connects to it: an isolated run started with `-m debugpy --connect 127.0.0.1:<port>
 * --wait-for-client` (RunController). When it has, the adapter's `initialized` event arrives: every
 * file's breakpoints (BreakpointModel) are sent, then `configurationDone`, and the debuggee runs.
 * `stopped` fetches the top stack frame to tell which file and line is paused; Continue, Step
 * Over, Step Into and Step Out resume. A breakpoint changed during the session is sent again; what
 * the adapter could not bind is marked unverified in the model until the session ends. The run's
 * owner calls end() when the run is over: `disconnect` with `terminateDebuggee` false (the owner
 * ends the debuggee), and the adapter exits when its standard input closes.
 *
 * States: `idle`; `starting` (the adapter runs, the debuggee has not connected); `running`;
 * `paused` (pausedPath() and pausedLine() say where); `ending` (the debuggee ended or end() was
 * called, the adapter is being released). The adapter's own messages go to the Python Console's
 * `debugger` channel; failures also go to Output. Setting `debugJustMyCode` (default true) keeps
 * stepping out of library code. objectName `ext.<id>.debug`; GUI thread.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QJsonObject>
#include <QObject>
#include <QString>

class QIODevice;
class QProcess;

namespace OpenSWMM::Sdk
{
class ExtensionHost;
}

namespace SwmmvisAutomation
{
class BreakpointModel;
class ConsoleModel;
class DebugAdapter;

/** @brief The plugin's debug session; GUI thread. */
class DebugSession final : public QObject
{
    Q_OBJECT
    /** @brief `idle`, `starting`, `running`, `paused` or `ending`. */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** @brief The file paused in, as the adapter names it; empty unless paused. */
    Q_PROPERTY(QString pausedPath READ pausedPath NOTIFY changed)
    /** @brief The one-based line paused at; 0 unless paused. */
    Q_PROPERTY(int pausedLine READ pausedLine NOTIFY changed)
    /** @brief The port the debuggee connects to; 0 when idle. */
    Q_PROPERTY(int port READ port NOTIFY changed)
public:
    /** @brief Create the session, idle. All pointers are borrowed and outlive it.
     * @param[in] basePython The base runtime's `python3`, which runs the adapter. */
    DebugSession(OpenSWMM::Sdk::ExtensionHost *host, ConsoleModel *console,
                 BreakpointModel *breakpoints, QString basePython, QObject *parent = nullptr);
    ~DebugSession() override;
    QString state() const { return mState; }
    QString pausedPath() const { return mPausedPath; }
    int pausedLine() const { return mPausedLine; }
    int port() const { return mPort; }
    /** @brief The thread paused, as the adapter numbers it; 0 unless paused. */
    int threadId() const { return mThreadId; }
    /** @brief Start the adapter, listening for the debuggee. @return The port it listens on, or
     * 0 when it did not start (Output says why). */
    int start();
    /** @brief Drive a session over an open device that speaks DAP (a test's adapter), telling it
     * to listen on port. */
    void startOn(QIODevice *device, int port);
    /** @brief Run on to the next breakpoint. */
    Q_INVOKABLE void continueRun();
    /** @brief Run the current line. */
    Q_INVOKABLE void stepOver();
    /** @brief Enter the call on the current line. */
    Q_INVOKABLE void stepInto();
    /** @brief Run to the end of the current function. */
    Q_INVOKABLE void stepOut();
    /** @brief End the session, leaving the debuggee to its owner; the adapter exits. */
    Q_INVOKABLE void end();

signals:
    /** @brief A property changed. */
    void changed();

private:
    void setState(const QString &state);
    void handleEvent(const QString &name, const QJsonObject &body);
    void sendBreakpoints(const QString &path);
    void step(const QString &command);
    void fail(const QString &message);
    void finishSession();
    void closeAdapter();
    void log(const QString &text);

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    ConsoleModel *mConsole = nullptr;
    BreakpointModel *mBreakpoints = nullptr;
    QString mBasePython;
    QProcess *mProcess = nullptr; ///< The adapter started by start(); null for startOn().
    DebugAdapter *mAdapter = nullptr;
    QString mState = QStringLiteral("idle");
    int mPort = 0;
    int mThreadId = 0;
    QString mPausedPath;
    int mPausedLine = 0;
    bool mConfigured = false; ///< configurationDone was answered: breakpoint changes are sent.
};
}
