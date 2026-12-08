/**
 * @file DebugSession.cpp
 * @brief The plugin's debug session; see DebugSession.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "DebugSession.hpp"
#include "BreakpointModel.hpp"
#include "ConsoleModel.hpp"
#include "DebugAdapter.hpp"
#include "DebugVariables.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/ISettings.hpp>

#include <QHostAddress>
#include <QJsonArray>
#include <QPointer>
#include <QProcess>
#include <QTcpServer>
#include <QTimer>
#include <QVariantMap>

#include <utility>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
const char *const logChannel = "debugger";
const char *const justMyCodeKey = "debugJustMyCode";
}

DebugSession::DebugSession(ExtensionHost *host, ConsoleModel *console, BreakpointModel *breakpoints,
                           QString basePython, QObject *parent)
    : QObject(parent), mHost(host), mConsole(console), mBreakpoints(breakpoints),
      mBasePython(std::move(basePython))
{
    // The variables tree asks the adapter for a node's children when a view expands it.
    mVariables = new DebugVariables(
        [this](int reference, const DebugVariables::Done &done) {
            if (!mAdapter || mState != "paused") {
                done(false, {});
                return;
            }
            mAdapter->request("variables", {{"variablesReference", reference}},
                              [done](bool ok, const QJsonObject &body, const QString &) {
                                  done(ok, body["variables"].toArray());
                              });
        },
        this);
    // A file's breakpoints changed while a session runs: the adapter gets that file again.
    connect(mBreakpoints, &BreakpointModel::changed, this, [this](const QString &path) {
        if (mConfigured && mAdapter && mState != "idle" && mState != "ending")
            sendBreakpoints(path);
    });
}

DebugSession::~DebugSession()
{
    // The adapter goes first, while its device (a child made before it) is still alive.
    if (auto *adapter = std::exchange(mAdapter, nullptr)) {
        disconnect(adapter, nullptr, this, nullptr);
        adapter->abandon();
        delete adapter;
    }
    if (mProcess && mProcess->state() != QProcess::NotRunning) {
        disconnect(mProcess, nullptr, this, nullptr);
        mProcess->kill();
        mProcess->waitForFinished(1000);
    }
}

int DebugSession::start()
{
    if (mState != "idle") {
        mHost->console()->append("error", tr("A debug session is already active."));
        return 0;
    }
    // A free port of the loopback interface; the debuggee connects to it, retrying while the
    // adapter starts.
    QTcpServer probe;
    if (!probe.listen(QHostAddress::LocalHost, 0)) {
        mHost->console()->append("error",
                                 tr("No port for the debugger: %1").arg(probe.errorString()));
        return 0;
    }
    const int port = probe.serverPort();
    probe.close();
    auto *process = new QProcess(this);
    auto variables = QProcessEnvironment::systemEnvironment();
    for (const auto *name : {"PYTHONHOME", "PYTHONPATH", "PYTHONSTARTUP"})
        variables.remove(name);
    variables.insert("PYTHONDONTWRITEBYTECODE", "1");
    variables.insert("PYTHONNOUSERSITE", "1");
    process->setProcessEnvironment(variables);
    process->setProgram(mBasePython);
    process->setArguments({"-I", "-B", "-m", "debugpy.adapter"});
    connect(process, &QProcess::readyReadStandardError, this, [this, process]() {
        for (const auto &line : QString::fromUtf8(process->readAllStandardError()).split('\n'))
            if (!line.trimmed().isEmpty())
                log(line);
    });
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus) {
        log(tr("The debug adapter ended (exit code %1).").arg(code));
        if (process == mProcess) {
            mProcess = nullptr;
            if (mState != "idle")
                finishSession();
        }
        process->deleteLater();
    });
    log(tr("Starting the debug adapter; the debuggee connects to port %1.").arg(port));
    process->start();
    if (!process->waitForStarted(5000)) {
        mHost->console()->append(
            "error", tr("The debug adapter did not start: %1").arg(process->errorString()));
        log(tr("The debug adapter did not start: %1").arg(process->errorString()));
        process->deleteLater();
        return 0;
    }
    mProcess = process;
    startOn(process, port);
    return port;
}

void DebugSession::startOn(QIODevice *device, int port)
{
    mPort = port;
    mListening = false;
    mConfigured = false;
    clearPause();
    mAdapter = new DebugAdapter(device, this);
    connect(mAdapter, &DebugAdapter::event, this, &DebugSession::handleEvent);
    connect(mAdapter, &DebugAdapter::closed, this, [this]() {
        if (mState == "idle")
            return;
        if (mState != "ending")
            log(tr("The debug adapter closed."));
        finishSession();
    });
    setState("starting");
    const QJsonObject capabilities{
        {"clientID", "swmmvis"},       {"clientName", "SWMMVis Automation"},
        {"adapterID", "debugpy"},      {"pathFormat", "path"},
        {"linesStartAt1", true},       {"columnsStartAt1", true},
        {"supportsVariableType", true}};
    mAdapter->request(
        "initialize", capabilities, [this](bool ok, const QJsonObject &, const QString &message) {
            if (!ok) {
                fail(tr("The debugger did not initialize: %1").arg(message));
                return;
            }
            const QJsonObject attach{
                {"listen", QJsonObject{{"host", "127.0.0.1"}, {"port", mPort}}},
                {"justMyCode", mHost->settings()->value(justMyCodeKey, true).toBool()}};
            mAdapter->request("attach", attach,
                              [this](bool ok, const QJsonObject &, const QString &message) {
                                  if (!ok)
                                      fail(tr("Attaching the debugger failed: %1").arg(message));
                              });
        });
}

void DebugSession::continueRun()
{
    step("continue");
}

void DebugSession::stepOver()
{
    step("next");
}

void DebugSession::stepInto()
{
    step("stepIn");
}

void DebugSession::stepOut()
{
    step("stepOut");
}

void DebugSession::end()
{
    if (mState == "idle")
        return;
    clearPause();
    if (!mAdapter || !mAdapter->isOpen()) {
        finishSession();
        return;
    }
    setState("ending");
    // The debuggee belongs to the run that started it; only the adapter is released. One that
    // does not answer is let go after a second.
    QPointer<DebugAdapter> adapter(mAdapter);
    mAdapter->request("disconnect", {{"terminateDebuggee", false}},
                      [this, adapter](bool, const QJsonObject &, const QString &) {
                          if (adapter && adapter == mAdapter)
                              finishSession();
                      });
    QTimer::singleShot(1000, this, [this, adapter]() {
        if (adapter && adapter == mAdapter)
            finishSession();
    });
}

void DebugSession::setState(const QString &state)
{
    mState = state;
    emit changed();
}

void DebugSession::handleEvent(const QString &name, const QJsonObject &body)
{
    if (name == "initialized") {
        // The debuggee has connected: its breakpoints, then let it run.
        for (const auto &path : mBreakpoints->paths())
            sendBreakpoints(path);
        mAdapter->request(
            "configurationDone", {}, [this](bool ok, const QJsonObject &, const QString &message) {
                if (!ok) {
                    fail(tr("The debugger refused the configuration: %1").arg(message));
                    return;
                }
                mConfigured = true;
                if (mState == "starting")
                    setState("running");
            });
    } else if (name == "stopped") {
        mThreadId = body["threadId"].toInt();
        const int thread = mThreadId;
        // The whole stack: the top frame says where the debuggee is paused, and is the
        // frame whose variables are shown first.
        mAdapter->request("stackTrace", {{"threadId", thread}},
                          [this, thread](bool ok, const QJsonObject &body, const QString &message) {
                              if (mState == "idle" || mState == "ending" || mThreadId != thread)
                                  return;
                              if (!ok)
                                  log(tr("The stack could not be read: %1").arg(message));
                              mFrames.clear();
                              if (ok)
                                  for (const auto &value : body["stackFrames"].toArray()) {
                                      const auto frame = value.toObject();
                                      mFrames << QVariantMap{
                                          {"id", frame["id"].toInt()},
                                          {"name", frame["name"].toString()},
                                          {"path", frame["source"].toObject()["path"].toString()},
                                          {"line", frame["line"].toInt()}};
                                  }
                              if (!mFrames.isEmpty()) {
                                  const auto top = mFrames.first().toMap();
                                  mPausedPath = top["path"].toString();
                                  mPausedLine = top["line"].toInt();
                                  mFrameId = top["id"].toInt();
                              }
                              setState("paused");
                              fetchScopes();
                          });
        mAdapter->request("threads", {},
                          [this, thread](bool ok, const QJsonObject &body, const QString &message) {
                              if (!ok)
                                  log(tr("The threads could not be read: %1").arg(message));
                              if (!ok || mState != "paused" || mThreadId != thread)
                                  return;
                              for (const auto &value : body["threads"].toArray())
                                  if (value.toObject()["id"].toInt() == thread) {
                                      mThreadName = value.toObject()["name"].toString();
                                      emit changed();
                                  }
                          });
    } else if (name == "continued") {
        // Sent for the session's own steps too; a resume the session did not ask for ends the
        // pause it shows.
        if (mState == "paused") {
            clearPause();
            setState("running");
        }
    } else if (name == "debugpyWaitingForServer") {
        // debugpy's own event: the listen address is open, so a job may connect to it now.
        mListening = true;
        emit changed();
    } else if (name == "terminated" || name == "exited") {
        clearPause();
        if (mState != "idle")
            setState("ending");
    } else if (name == "output") {
        if (body["category"].toString() != "telemetry")
            if (const auto text = body["output"].toString().trimmed(); !text.isEmpty())
                log(text);
    }
    // `continued` also arrives for the adapter's own resumes; this session's state follows its
    // requests and `stopped` instead.
}

void DebugSession::sendBreakpoints(const QString &path)
{
    const auto lines = mBreakpoints->lines(path);
    QJsonArray breakpoints;
    for (const int line : lines)
        breakpoints.append(QJsonObject{{"line", line}});
    const QJsonObject arguments{{"source", QJsonObject{{"path", path}}},
                                {"breakpoints", breakpoints}};
    mAdapter->request("setBreakpoints", arguments,
                      [this, path, lines](bool ok, const QJsonObject &body, const QString &) {
                          if (!ok) {
                              mBreakpoints->setUnverified(path, lines);
                              return;
                          }
                          QList<int> unverified;
                          const auto results = body["breakpoints"].toArray();
                          for (int i = 0; i < results.size() && i < lines.size(); ++i)
                              if (!results[i].toObject()["verified"].toBool())
                                  unverified << lines[i];
                          mBreakpoints->setUnverified(path, unverified);
                      });
}

void DebugSession::selectFrame(int frameId)
{
    if (mState != "paused" || frameId == mFrameId)
        return;
    for (const auto &value : std::as_const(mFrames)) {
        const auto frame = value.toMap();
        if (frame["id"].toInt() != frameId)
            continue;
        mFrameId = frameId;
        emit frameSelected(frame["path"].toString(), frame["line"].toInt());
        emit changed();
        fetchScopes();
        return;
    }
}

void DebugSession::evaluate(const QString &expression)
{
    if (mState != "paused" || !mAdapter) {
        emit evaluated(expression, false, tr("Nothing is paused."), {});
        return;
    }
    const QJsonObject arguments{
        {"expression", expression}, {"frameId", mFrameId}, {"context", "repl"}};
    mAdapter->request("evaluate", arguments,
                      [this, expression](bool ok, const QJsonObject &body, const QString &message) {
                          emit evaluated(expression, ok, ok ? body["result"].toString() : message,
                                         body["type"].toString());
                      });
}

void DebugSession::fetchScopes()
{
    mVariables->clear();
    if (!mAdapter || mState != "paused" || !mFrameId)
        return;
    const int frame = mFrameId;
    mAdapter->request("scopes", {{"frameId", frame}},
                      [this, frame](bool ok, const QJsonObject &body, const QString &message) {
                          if (!ok)
                              log(tr("No variables for the frame: %1").arg(message));
                          else if (mState == "paused" && mFrameId == frame)
                              mVariables->setScopes(body["scopes"].toArray());
                      });
}

void DebugSession::clearPause()
{
    mPausedPath.clear();
    mPausedLine = 0;
    mThreadId = 0;
    mThreadName.clear();
    mFrames.clear();
    mFrameId = 0;
    mVariables->clear();
}

void DebugSession::step(const QString &command)
{
    if (mState != "paused" || !mAdapter)
        return;
    const int thread = mThreadId;
    clearPause();
    setState("running");
    mAdapter->request(command, {{"threadId", thread}},
                      [this, command](bool ok, const QJsonObject &, const QString &message) {
                          if (!ok)
                              log(tr("%1 failed: %2").arg(command, message));
                      });
}

void DebugSession::fail(const QString &message)
{
    mHost->console()->append("error", message);
    log(message);
    end();
}

void DebugSession::finishSession()
{
    closeAdapter();
    mBreakpoints->clearUnverified();
    mConfigured = false;
    clearPause();
    mPort = 0;
    mListening = false;
    setState("idle");
}

void DebugSession::closeAdapter()
{
    if (mAdapter) {
        disconnect(mAdapter, nullptr, this, nullptr);
        mAdapter->abandon();
        mAdapter->deleteLater();
        mAdapter = nullptr;
    }
    if (auto *process = std::exchange(mProcess, nullptr)) {
        // The adapter exits when its standard input closes; one that does not is killed.
        process->closeWriteChannel();
        QTimer::singleShot(1000, process, [process]() {
            if (process->state() != QProcess::NotRunning)
                process->kill();
        });
    }
}

void DebugSession::log(const QString &text)
{
    if (!mConsole)
        return;
    mConsole->addChannel(logChannel, tr("Debugger"));
    mConsole->append(logChannel, text);
}
}
