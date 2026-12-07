/**
 * @file RunController.hpp
 * @brief Runs scripts in one of three modes and keeps a record of each run.
 * @details One run at a time. Modes:
 * - `interactive`: on the GUI thread, in process; returns when the script ends.
 * - `job`: on an ExtensionHost::runJob() worker, in process; listed in Simulation Status.
 * - `isolated`: the session's `python` (its environment's, or the runtime's) in a child process,
 *   watched by a runJob() worker; it gets a snapshot of the active model and reports progress as
 *   JSON lines.
 *
 * A script inside a workspace that is not trusted does not run, and Python does not start for it;
 * Output says why. An isolated run of a workspace's script uses the workspace's environment
 * (WorkspaceModel::effectiveEnvironment); in-process runs use the environment Python runs in.
 * Arguments reach the script as `sys.argv[1:]` in every mode.
 *
 * startCell() runs code from a file (an editor's cell or selection) on the GUI thread in the
 * Python Console's namespace, so cells share names as in a notebook. Its traceback gives the
 * file's line numbers. Its record is an interactive run's, with `cell.py` (the code) and `cell`
 * (`origin`, `firstLine`, `sha256` of the code) in `run.json`; it is kept in the file's workspace,
 * or in the user workspace for a file outside every workspace.
 *
 * Each run prints to its own Python Console channel, named after its run folder, and to
 * `stdout.log`; a traceback also goes to Output, located at the script line it came from.
 *
 * Every run writes `<workspace>/.swmmvis/runs/<UTC time>-<script name>/` (for a script outside
 * every workspace, `<script folder>/.swmmvis/runs/...`) with `run.json`
 * (script and its SHA-256, arguments, mode, times, status, exit, Python, environment and package versions,
 * engine ABI tag, application version, autosaves, snapshot), `stdout.log`, `outputs/` and, for isolated runs,
 * `snapshot/`. Before an interactive or job run, every project with an open model is autosaved.
 * While a run is active, `RUNNING` in its folder and the plugin setting `activeRun` mark it; if
 * the application ends without clearing them, the next start marks the run `crashed`.
 *
 * Stop: a job gets KeyboardInterrupt at its next Python bytecode; an isolated run is terminated,
 * then killed after 2 s. An interactive run holds the GUI thread and cannot be stopped.
 *
 * An isolated run or a job can be debugged (start() with debug). Isolated: DebugSession starts
 * debugpy's adapter, and the child runs `-m debugpy --connect 127.0.0.1:<port> --wait-for-client`
 * before `swmmvis._isolated`, so it pauses at the editor's breakpoints; Stop ends the child as it
 * always does, paused or not. Job: the same adapter, and the worker connects SWMMVis's own
 * interpreter to it (`swmmvis._debug.connect`) once the adapter listens, then waits for the
 * breakpoints before the script runs; the GUI thread is kept out of tracing. Stop sets the
 * KeyboardInterrupt first and then ends the session, whose `disconnect` lets the paused thread
 * go, so the interrupt lands at its first line. A session that ends while the job runs stops the
 * job. `run.json` gains `debug` (`transport`, `port`); the session ends with the run, and the
 * adapter's exit releases the interpreter for the next one. Interactive runs cannot be debugged:
 * a pause would hold the window.
 *
 * startTool() runs a Python tool (ToolCatalog) with its parameters: a job, or an isolated run when
 * the tool asks. It is also an Analysis Toolbox run (IToolRuns): its job runs under that run, its
 * progress, messages and results (`ctx.result_value`, `result_file`, `result_layer`) appear in
 * History, and History's Cancel stops it as Stop does. The record gains `tool` (id, file, module,
 * function, line, parameters) and `results`. Its folder is named after the tool's id; a package's
 * tool records in the trusted workspace of its model's project, else the user workspace. When the
 * job ends, the toolbox run settles: Completed (with warnings if the tool posted one), Canceled
 * when stopped, else Failed with the error.
 *
 * startCoupling() runs a coupling configuration (WorkspaceModel) the same way, under the toolbox
 * entry ToolCatalog lists for it. Each role's model goes into `<run>/models/<role>/`: a snapshot
 * when the model is open, else a copy of its file. `coupling.json` names the roles' files, the
 * interval and the parameters, and the driver runs as `__main__`, isolated by default, with a
 * ToolContext as its current run. When it succeeds, every role's output is a File result in
 * History, and an open role's `.out` is attached to its model through IResultsAttachment, as a
 * finished run's results are (`run.json` `attached`, and `attachFailures` with the reasons). For
 * tool and coupling runs, `run.json` `progressEvents` keeps each progress update as the GUI
 * received it (at most 200).
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>
#include <memory>

namespace OpenSWMM::Sdk
{
class ExtensionHost;
class IJob;
class IJobContext;
}

namespace SwmmvisAutomation
{
class ConsoleModel;
class DebugSession;
class HostApi;
class PythonSession;
class WorkspaceModel;

/** @brief The plugin's script runs; GUI thread. */
class RunController final : public QObject
{
    Q_OBJECT
    /** @brief `idle`, `running` or `stopping`. */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** @brief The current run's folder, or the last one's. */
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    /** @brief The current or last run's mode. */
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    /** @brief The id of the tool the current run runs; empty when none. */
    Q_PROPERTY(QString tool READ tool NOTIFY changed)
public:
    /** @brief Create the controller. @param[in] host Borrowed host. @param[in] session Python.
     * @param[in] api Python's calls into the application. @param[in] console Run channels.
     * @param[in] parent Owner. */
    RunController(OpenSWMM::Sdk::ExtensionHost *host, PythonSession *session, HostApi *api,
                  ConsoleModel *console, QObject *parent = nullptr);
    ~RunController() override;
    QString state() const;
    QString folder() const;
    QString mode() const;
    QString tool() const;
    /** @brief Refuse scripts of untrusted workspaces and give isolated runs their workspace's
     * environment. @param[in] workspaces Borrowed; outlives the controller. */
    void setWorkspaces(WorkspaceModel *workspaces) { mWorkspaces = workspaces; }
    /** @brief Debug isolated runs through debug. @param[in] debug Borrowed; outlives this. */
    void setDebugSession(DebugSession *debug) { mDebug = debug; }
    /** @brief Start a run of a script. An interactive run has ended when this returns.
     * @param[in] script Python file. @param[in] mode `interactive`, `job` or `isolated`.
     * @param[in] arguments The script's `sys.argv[1:]`. @param[in] debug Pause at breakpoints;
     * isolated runs and jobs, and only while no debug session is active.
     * @return The run folder, or empty when the run was refused (Output says why). */
    Q_INVOKABLE QString start(const QString &script, const QString &mode,
                              const QStringList &arguments = {}, bool debug = false);
    /** @brief Run code from a file in the Python Console's namespace; it has ended when this
     * returns. @param[in] origin The file. @param[in] code Its lines from firstLine on.
     * @param[in] firstLine One-based line of origin the code starts at.
     * @return The run folder, or empty when the run was refused (Output says why). */
    QString startCell(const QString &origin, const QString &code, int firstLine);
    /** @brief Run a tool, as a job or, when it asks, isolated.
     * @param[in] tool The tool as ToolCatalog lists it. @param[in] values Its parameters' values
     * by name, as JSON. @param[in] instanceId The model it works on (`IModelInstance::id()`);
     * empty for the active model. @param[out] why Why it did not start.
     * @return The run folder, or empty when the run was refused. */
    QString startTool(const QVariantMap &tool, const QJsonObject &values, const QString &instanceId,
                      QString *why);
    /** @brief Run a coupling configuration as WorkspaceModel lists it.
     * @param[out] why Why it did not start (also written to Output); may be null.
     * @return The run folder, or empty when the run was refused. */
    QString startCoupling(const QVariantMap &configuration, QString *why);
    /** @brief Cancel the running tool through its Analysis Toolbox run (as History's Cancel). */
    void cancelTool();
    /** @brief Stop the job or isolated run in progress. */
    Q_INVOKABLE void stop();
    /** @brief Mark the run named by the `activeRun` setting as crashed and report it. Called at
     * start, when that setting can only be left over from an application that ended mid-run. */
    Q_INVOKABLE void recoverCrashedRun();

signals:
    /** @brief A property changed. */
    void changed();

private:
    struct Run;
    QString makeFolder(const QString &script, const QString &outside = {},
                       const QString &name = {}) const;
    bool isolatedPython(const QString &file, const QString &environment, QString *python,
                        QString *environmentFolder, QString *why) const;
    OpenSWMM::Sdk::IJob *submit(const QString &title,
                                std::function<void(OpenSWMM::Sdk::IJobContext &)> work,
                                std::function<void(bool, const QString &)> finished);
    QString publishTool(const QJsonObject &entry);
    void toolProgress(Run *run, double fraction, const QString &text);
    void publishPending(Run *run);
    void attachOutputs(Run &run);
    void settleTool(const Run &run, const QString &status, const QJsonObject &exit);
    QString launch(const std::shared_ptr<Run> &run);
    void autosave(Run &run);
    QJsonObject newRecord(const QString &script, const QString &mode, const QString &environment,
                          const QString &environmentFolder) const;
    QByteArray bootstrap() const;
    void startJob();
    void submitJob();
    void startIsolated();
    void finish(const QString &status, const QJsonObject &exit);
    void writeRecord() const;

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    PythonSession *mSession = nullptr;
    HostApi *mApi = nullptr;
    ConsoleModel *mConsole = nullptr;
    WorkspaceModel *mWorkspaces = nullptr;
    DebugSession *mDebug = nullptr;
    std::shared_ptr<Run> mRun;           ///< The current run; null when idle.
    std::shared_ptr<Run> mLast;          ///< The last run, for folder() and mode().
    std::atomic<Run *> mActive{nullptr}; ///< mRun for other threads; cleared after its worker.
};
}
