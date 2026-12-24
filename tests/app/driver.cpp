/**
 * @file driver.cpp
 * @brief Test extension that drives SWMMVis Automation inside the real application.
 * @details Loaded beside the plugin by run_app_test.cmake; AUTOMATION_TEST_SCENARIO picks what it
 * does, writes report.json and exits the application.
 * - `first-use` (default): records the loaded images, triggers the plugin's "Check Python" command
 *   twice and reads the plugin's session state and Output pane. Image counting is its own code,
 *   not the plugin's.
 * - `section4`: waits for the model opened at startup, selects weir W1, has the plugin run a copy
 *   of AUTOMATION_TEST_SCRIPT interactively, then checks the script's record, the model's
 *   attributes and revisions, the run in Simulation Status, and that one undo restores the model.
 * - `modes`: waits for the model, copies the scripts of AUTOMATION_TEST_SCRIPTS into the run
 *   folder and runs them through the plugin's run controller: an interactive run, a job that is
 *   refused the live engine and edits it with inst.apply, a job and an isolated run that are
 *   stopped (timed), an isolated run of the handed-over snapshot, an isolated run that crashes,
 *   a simulated run left behind by an application crash, and AUTOMATION_TEST_SCRIPTS/argv_probe.py
 *   in each mode with arguments that must reach it unchanged as `sys.argv[1:]`. Each run's record
 *   is checked.
 * - `console`: waits for the model and types into the plugin's Python Console: an import of a
 *   stdlib module without bytecode (none may be written), a single line, a multi-line definition
 *   and a failing line. It then runs AUTOMATION_TEST_SCRIPTS/console_run.py
 *   in each mode and checks that its print lands in the run's channel and stdout.log, and that its
 *   traceback reaches Output located at the failing line.
 * - `environments`: waits for the model and drives the plugin's environment controller: creates
 *   two environments in the run folder, installs a package into one, makes it the default before
 *   Python starts and runs AUTOMATION_TEST_SCRIPTS/env_probe.py as a job in it; forces a protected
 *   package into the other and checks that it is reported Incompatible; changes the default after
 *   first use and checks the restart prompt; reads the Preferences page; removes one environment.
 *   Throughout, the status bar item "Python 3.13 · environment <name>" sits before Engine and
 *   follows the default before Python starts, then where Python runs, its tooltip naming a choice
 *   that needs a restart.
 * - `workspaces` (launch 1 of 2): waits for the model; the project's workspace `<run>/scripts`
 *   is listed untrusted; a script there is refused before Python starts and Sync is refused;
 *   then binds it to a new environment `ws`, trusts it from the Workspace dock's banner, Syncs a
 *   local wheel and runs its run configuration (with arguments) from the dock; an added folder
 *   bound to the base runs isolated in the base; a script in a sub-folder records its run in
 *   the workspace's runs folder; saves the project.
 * - `workspaces-reopen` (launch 2, the saved `.oswp` opened): the workspace, its binding and
 *   trust come back, and Python starts in `ws` because of the project.
 * - `editor` (launch 1 of 2): waits for the model; opens `<run>/scripts/cells.py` in the plugin's
 *   editor, types, saves (ruff formats it and its lint reaches the document and the Problems
 *   channel); Run Cell and Run Selection run only their lines in the console's namespace, and a
 *   cell's traceback is located at the file's line; comment toggle and go to line; a file of an
 *   untrusted folder does not run; a file whose workspace names another environment than Python's
 *   gets the mismatch box; a dark palette on the main window changes the keyword color; moves the
 *   cursor and saves the project.
 * - `editor-reopen` (launch 2): the editor returns with its file and cursor.
 * - `language`: waits for the model; environments `alpha` (with `demo_pkg`) and `beta` bound to two
 *   trusted folders; completion after `openswmm.engine.` offers `Solver` in both; `import demo_`
 *   completes `demo_pkg` under alpha only; hover and Go to Definition on `Solver`; signature help;
 *   Rename; Organize Imports; an untrusted folder's file gets no completion and no server.
 * - `tools`: waits for the model; a tool file in the project's workspace `<run>/scripts/tools`
 *   registers nothing while the workspace is untrusted; once trusted, the tool is in the Analysis
 *   Toolbox under Python tools › workspace › toolset with its title and tags, its import-time
 *   marker was never written and Python has not started; editing its title and tags updates it,
 *   a new file adds a tool, a deleted one removes it, and a file with an error is reported in
 *   Output; 200 generated tools in an added trusted folder register with no tool dock or panel
 *   created; distrusting that folder removes them.
 * - `tools-run`: waits for the model; copies AUTOMATION_TEST_SCRIPTS/tools/run_tools.py into the
 *   project's trusted workspace and opens its tools from the Analysis Toolbox: a panel with one
 *   field of each parameter type, its defaults and the selection, which refuses to run without a
 *   required value; a run whose History entry has a value, a file and the returned value, and
 *   whose record has the tool's parameters; a slow run canceled from History within 1 s, keeping
 *   the file it published first; an isolated run; a refused validation; a raising tool located in
 *   Output; a layer result added to the project; Edit Source opens the file at the tool. The
 *   panel is laid out as the mockup's (UI-3): the tool's description as its help line, each
 *   label above its field and the field's help below it, then "Run isolated (separate process)"
 *   (checked when the tool asks to be isolated) and the buttons right after the form; a job tool
 *   run with that box checked runs isolated.
 * - `tools-compose` (launch 1 of 2): waits for the model; before Python starts, an environment
 *   `toolenv` with a test package advertising a `swmmvis.tools` entry point is made the default,
 *   and the package's tool appears in the toolbox; with run_tools.py in the trusted project
 *   workspace and J1, J2 selected, AUTOMATION_TEST_SCRIPTS/compose_tools.py runs as a job and
 *   calls tools with app.tools.run; New Tool and Save Script as Tool make tools that run from
 *   their panels; the package's tool runs from its panel.
 * - `tools-compose-reopen` (launch 2): the Plugins dialog lists the package under SWMMVis
 *   Automation, and its tool is in the toolbox.
 * - `coupling`: waits for the model; an added folder holds the two-engine exchange template, the
 *   receiver model and two coupling configurations; once trusted, "Exchange" is in the toolbox
 *   under Python tools › Coupling and runs isolated from the Workspace dock: History has it
 *   Completed with the receipts, receipts.json conserves, progress reached the GUI during the
 *   run, and coupling.json names the snapshot and the copy; the run's upstream output is the open
 *   model's active results and a time-series plot of O1 opens from it, and the outputs are File
 *   results in History; "Slow" is canceled from History within 3 s and its child process is gone.
 * - `coupling-templates`: waits for the model; trusts the project's workspace; New Coupling Run
 *   (its invokable) makes "Inflow" from external_inflow.py, which runs as a job and hands volume
 *   to J1; "Control" from control_loop.py runs isolated and moves W1's setting within [0, 1];
 *   "Peers" from split_peers.py runs on AUTOMATION_TEST_SCRIPTS/../data/split_peers.inp and
 *   settles, with History saying how.
 * - `close-guard`: waits for the model; makes an editor's file dirty; a close request on the main
 *   window shows the unsaved-scripts box, and Cancel keeps SWMMVis open with the text still dirty
 *   and the file unchanged; a second close request answered with Save All writes the file and
 *   lets the window close. The report is written before the application ends.
 * - `participant` (2k mode B): waits for the model; a trusted folder holds participants/attach.py
 *   and detach.py, run interactively. Through IModelRuns: a reader's baseline run, then a run in
 *   which a participant adds 0.1 m3/s at J1 before every step (ledger to 1e-6, export within 2 %);
 *   a raising participant fails the run with its Python error; a call to the application from the
 *   run thread is refused; a detach mid-run returns within 2 s with no call after it; and the step
 *   loop's time with and without an idle participant, alternating runs of a 21,601-step variant.
 * - `participant-dock` (2k mode B): a trusted folder's "Inflow" participant configuration is
 *   listed under Python tools › Participants; the Workspace dock's button reads Attach, attaches
 *   it, and a run gets one Succeeded History record with the participant's log line and a ledger
 *   within 1e-6; Detach stops the records; "Raising" fails its run, and its record is Failed
 *   with the ValueError; New Coupling Run makes "Template inflow" from
 *   participant_inflow.py, which (its node set to J1) logs 720.000 m3 in its run's record;
 *   attached again, closing the model ends it; Attach with no model shows the refusal in the dock.
 * - `workspace-files` (UI-2.1, W2): a trusted folder with a file of each kind, `__pycache__` and
 *   dot-entries. The dock hides the cache and the dot-entries; Open is enabled for every file and
 *   the three Run buttons only for the Python file. Open sends a text and a Python file to the
 *   editor, the model to SWMMVis (IModelFiles: its session becomes Ready) and a picture to the
 *   system (a test URL handler records it). New File, New Folder and Rename change the disk and
 *   the tree; a name that would leave the folder is refused with the reason in Output; Delete,
 *   after its question, moves the file to the Trash, from which the test removes it; Copy Path
 *   copies the native path.
 * - `pyside` (2d.1): an interactive script imports the base runtime's PySide6, which runs on
 *   SWMMVis's own Qt, at the app's version (one QtCore, all Qt frameworks the app's);
 *   QApplication.instance() is SWMMVis's; `import PyQt6` is refused; a Python dock and label are
 *   found from C++, and a C++ triggered action runs the Python slot.
 * - `extensions` (2d.2, three launches): launch 1 makes an environment holding the demo
 *   extensions (tests/data/extensions) the default; `extensions-reopen` finds "demo" loaded at
 *   start (ribbon tab, action running Python, a dock following the selection, its page in
 *   Preferences) and "broken" reported, both listed in the Plugins dialog, and unchecks both on
 *   the plugin's Python extensions page; `extensions-reopen2` finds neither loaded, none of their
 *   contributions, and Python not started.
 * `modes`, `console` and `environments` put scripts in `<run>/scripts`, the opened project's
 * workspace, so they trust it first.
 * Every scenario restores the plugin's settings group when it ends. The application keeps a test
 * run's settings in the run folder and clears them at every start, so a passing `workspaces`
 * first saves the group it ends with to `<run>/settings-for-reopen.ini`;
 * `workspaces-reopen`, loaded before the plugin, puts it back before the plugin reads it, as a
 * restart with the user's own settings would.
 * - `imports` (W1): the fixture workspace tests/data/workspaces/imports as the project's
 *   workspace; main.py imports beside it and at the root in job, interactive and isolated runs;
 *   pkg/report.py uses relative imports (job, isolated); a cell imports beside its file; an
 *   edited module is read again; a later run elsewhere sees none of the workspace's folders; a
 *   relative import outside a package gets a hint; the tool "Import check" imports beside it,
 *   relatively and from the root; the editor completes `helper.` and `common.`.
 * - `ui-layout` (UI-1): the Automation tab's groups (Python; Scripts and tools; Panels) and
 *   buttons, the run commands still registered, the Panels buttons showing their docks, the
 *   Workspace and Console hidden until asked for (no saved layout), the Console at the bottom
 *   beside Output and the Workspace on the right with only the hidden Debug dock behind it,
 *   the console's
 *   channel tabs (REPL first, "Problems (1)" after a save finds one problem), the editor's
 *   status line.
 * - `ui-capture`: images of the Automation UI for design review (`<run>/ui-main.png`,
 *   `<run>/ui-preferences.png`, `<run>/ui-tool.png`, the Peak summary tool's dock, then after a
 *   run of it `<run>/ui-tool-run.png` and `<run>/ui-history.png`, the toolbox's History) with the
 *   plugin's docks shown, a script open and the Automation tab chosen; the report lists the
 *   docks, tab bars and Preferences pages it found.
 * - `debug-isolated` (debugger D2): a debug run of tests/scripts/debug_probe.py pauses at a
 *   breakpoint with the editor there, steps over with the editor following, continues to a
 *   complete record with `debug.port`; a second run paused is stopped within 2.5 s.
 * - `debug-dock` (debugger D3): the Debug dock is behind the Workspace, hidden until a pause,
 *   then shows the stack (compute, main, <module>), Locals with the paused function's values,
 *   a dict's children fetched once on expansion, evaluations (a sum, a lookup, a NameError),
 *   another frame's line in the editor and its scopes; it hides again when the run ends.
 * - `debug-job` (debugger D4): a debug run of tests/scripts/debug_job_probe.py as a job pauses
 *   on its worker (thread "Job") while a GUI-thread timer keeps ticking, Locals are read and
 *   Continue finishes it with `debug` in its record; a plain job runs through the
 *   breakpoint; a second debug job attaches again and Stop while paused ends it within 1 s; a
 *   callback sent to the GUI thread with a breakpoint inside runs unpaused and is reported.
 * - `hold`: restores `<run>/settings-for-reopen.ini` before the plugin loads and does nothing
 *   else, so a person can try the application with the settings a scenario left (demos).
 * Only the installed SDK and Qt are used.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include <sdk/ExtensionHost.hpp>
#include <sdk/IActivityEvents.hpp>
#include <sdk/IApplicationServices.hpp>
#include <sdk/IGuiExtension.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IModelRuns.hpp>
#include <sdk/IProject.hpp>
#include <sdk/ISessionEvents.hpp>
#include <sdk/IUiHost.hpp>

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QToolBar>
#include <QToolButton>
#include <QDockWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QSpinBox>
#include <QDialog>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QInputDialog>
#include <QSortFilterProxyModel>
#include <QUrl>
#include <QLabel>
#include <QTableView>
#include <QTreeView>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QMainWindow>
#include <QStatusBar>
#include <QMdiArea>
#include <QMessageBox>
#include <QNetworkProxy>
#include <QProcess>
#include <QPushButton>
#include <QScopeGuard>
#include <QMdiSubWindow>
#include <QCryptographicHash>
#include <QPlainTextEdit>
#include <QSettings>
#include <QTextBlock>
#include <QTextDocument>
#include <QThread>
#include <QTimer>
#include <QToolTip>
#include <QUndoStack>
#include <QWidget>

#if defined(__APPLE__)
#include <mach-o/dyld.h>

#include <algorithm>
#include <cmath>
#include <memory>
#endif

using namespace OpenSWMM::Sdk;

namespace
{
const QString pluginId = QStringLiteral("org.hydrocouple.swmmvis.python");

/** @brief Loaded image paths by kind; null when this platform is not listed. */
QJsonObject images()
{
    QJsonArray engine, openMp, python;
#if defined(__APPLE__)
    for (uint32_t i = 0, n = _dyld_image_count(); i < n; ++i) {
        const auto path = QString::fromUtf8(_dyld_get_image_name(i));
        const auto name = QFileInfo(path).fileName();
        if (name.startsWith("libopenswmm.engine."))
            engine.append(path);
        else if (name == "libomp.dylib")
            openMp.append(path);
        else if (name.startsWith("libpython3"))
            python.append(path);
    }
    return {{"engine", engine}, {"openMp", openMp}, {"python", python}};
#else
    return {};
#endif
}
}

/** @brief Drives the plugin's first use and records what happened. */
class AutomationDriver final : public QObject, public IGuiExtension
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OPENSWMM_GUI_EXTENSION_IID FILE "plugin.json")
    Q_INTERFACES(OpenSWMM::Sdk::IGuiExtension)
public:
    ExtensionInfo info() const override
    {
        return {"org.hydrocouple.swmmvis.python.test-driver",
                "Automation test driver",
                "Drives SWMMVis Automation in the application tests",
                "0.1.0",
                "HydroCouple",
                {},
                "GPL-3.0-or-later",
                {}};
    }
    bool initialize(ExtensionHost *host, QString *) override
    {
        mHost = host;
        mReport["imagesAtDriverLoad"] = images();
        const auto scenario = qEnvironmentVariable("AUTOMATION_TEST_SCENARIO", "first-use");
        mReport["scenario"] = scenario;
        // Put the plugin's group back when the test ends.
        QSettings settings;
        settings.beginGroup("extensions/" + pluginId);
        for (const auto &key : settings.allKeys())
            mSettingsBefore.insert(key, settings.value(key));
        if (scenario.endsWith("-reopen") || scenario.endsWith("-reopen2") || scenario == "hold") {
            // The plugin's settings as launch 1 ended, before the plugin loads and reads them.
            QSettings saved(settingsFile(), QSettings::IniFormat);
            mSettingsCarried = saved.value("saved").toBool() && !findAction();
            saved.beginGroup("settings");
            for (const auto &key : saved.allKeys())
                settings.setValue(key, saved.value(key));
        }
        if (scenario == "section4" || scenario == "modes" || scenario == "console" ||
            scenario == "environments" || scenario == "workspaces" ||
            scenario == "workspaces-reopen" || scenario == "editor" ||
            scenario == "editor-reopen" || scenario == "language" || scenario == "tools" ||
            scenario == "tools-run" || scenario == "tools-compose" ||
            scenario == "tools-compose-reopen" || scenario == "coupling" ||
            scenario == "coupling-templates" || scenario == "close-guard" ||
            scenario == "participant" || scenario == "participant-dock" || scenario == "pyside" ||
            scenario == "workspace-files" || scenario == "extensions" ||
            scenario == "extensions-reopen" || scenario == "extensions-reopen2" ||
            scenario == "ui-capture" || scenario == "imports" || scenario == "ui-layout" ||
            scenario == "debug-spike" || scenario == "debug-isolated" || scenario == "debug-dock" ||
            scenario == "debug-job") {
            mSessions = qobject_cast<ISessionEvents *>(host->lifetime());
            mActivity = qobject_cast<IActivityEvents *>(host->lifetime());
            mWait.start();
            waitForModel();
            return true;
        }
        // `hold`: only the settings above, for a person to try the application with them.
        if (scenario == "hold")
            return true;
        // The plugin may load after this driver; wait for the event loop.
        QTimer::singleShot(1000, this, &AutomationDriver::drive);
        return true;
    }
    void shutdown() override { mHost = nullptr; }
    /** @brief A file URL the application asked the system to open (workspace-files). */
    Q_INVOKABLE void recordOpenedUrl(const QUrl &url) { mOpenedUrls << url.toLocalFile(); }

private:
    QAction *findAction() const
    {
        if (!mHost || !mHost->ui()->mainWindow())
            return nullptr;
        for (auto *action : mHost->ui()->mainWindow()->actions())
            if (action->objectName() == "ext." + pluginId + ".check")
                return action;
        return nullptr;
    }
    QObject *findSession(QAction *action) const
    {
        return action && action->parent()
                   ? action->parent()->findChild<QObject *>("ext." + pluginId + ".session")
                   : nullptr;
    }
    static QJsonObject state(QObject *session)
    {
        QJsonObject state;
        if (!session)
            return state;
        for (const char *name : {"state", "reason", "hostAbiTag", "markerAbiTag", "pythonAbiTag",
                                 "engineImages", "openMpImages", "starts"})
            state[name] = QJsonValue::fromVariant(session->property(name));
        return state;
    }
    /** @brief Output lines that end with the text Python printed for this tag. */
    static int printedLines(const QString &text, const QString &tag)
    {
        int count = 0;
        for (const auto &line : text.split('\n'))
            count += line.endsWith(QStringLiteral("openswmm.engine.abi_tag(): ") + tag);
        return count;
    }
    static QString output()
    {
        for (auto *widget : QApplication::allWidgets())
            if (auto *text = qobject_cast<QPlainTextEdit *>(widget))
                if (text->objectName() == "ext." + pluginId + ".output")
                    return text->toPlainText();
        return {};
    }
    void drive()
    {
        QJsonObject checks;
        auto *action = findAction();
        auto *session = findSession(action);
        const auto hostTag = mHost->manifest().engineAbiTag;
        checks["actionFound"] = action != nullptr;
        checks["sessionFound"] = session != nullptr;
        const auto before = images();
        mReport["imagesBeforeFirstUse"] = before;
        mReport["stateBeforeFirstUse"] = state(session);
        checks["pythonNotLoadedBeforeFirstUse"] =
            !before.isEmpty() && before["python"].toArray().isEmpty();
        checks["notStartedBeforeFirstUse"] =
            session && session->property("state").toString() == "not-started";
        if (action)
            action->trigger();
        const auto after = images();
        mReport["imagesAfterFirstUse"] = after;
        mReport["stateAfterFirstUse"] = state(session);
        checks["startedOnFirstUse"] = session &&
                                      session->property("state").toString() == "running" &&
                                      session->property("starts").toInt() == 1;
        checks["preflightPassed"] = checks["startedOnFirstUse"].toBool() &&
                                    session->property("reason").toString().isEmpty();
        // Never in the base: the first use makes the environment `default` and starts in it. The
        // harness keeps new environments in the run folder (SWMMVIS_PYTHON_ENVIRONMENTS).
        {
            const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
            auto *environments = pluginObject("environments");
            QString made;
            if (environments)
                QMetaObject::invokeMethod(environments, "path", Qt::DirectConnection,
                                          Q_RETURN_ARG(QString, made), Q_ARG(QString, "default"));
            const auto expected = run.filePath("envs/default");
            QJsonObject environment{
                {"name", session ? session->property("environment").toString() : QString()},
                {"folder", made},
                {"expected", expected}};
            mReport["environmentAtFirstUse"] = environment;
            checks["startedInDefaultNotBase"] = environment["name"].toString() == "default";
            checks["defaultMadeInRunFolder"] =
                QFileInfo::exists(expected + "/pyvenv.cfg") && !made.isEmpty() &&
                QFileInfo(made).canonicalFilePath() == QFileInfo(expected).canonicalFilePath();
        }
        checks["pythonTagEqualsHostTag"] =
            !hostTag.isEmpty() && session &&
            session->property("pythonAbiTag").toString() == hostTag &&
            session->property("hostAbiTag").toString() == hostTag;
        checks["markerTagEqualsHostTag"] = !hostTag.isEmpty() && session &&
                                           session->property("markerAbiTag").toString() == hostTag;
        checks["oneEngineImage"] =
            after["engine"].toArray().size() == 1 && after["engine"] == before["engine"];
        // images() counts engine images as R1's conformance test does (engineImageCount in
        // tests/extensions/modelconformance.cpp); the preflight must count the same.
        checks["preflightCountsAsR1"] = session && session->property("engineImages").toInt() ==
                                                       after["engine"].toArray().size();
        checks["openMpUnchanged"] =
            after["openMp"].toArray().size() <= 1 && after["openMp"] == before["openMp"];
        checks["onePythonImage"] = after["python"].toArray().size() == 1;
        const auto first = output();
        mReport["outputAfterFirstUse"] = first;
        checks["outputHasAbiTag"] = printedLines(first, hostTag) == 1;
        if (action)
            action->trigger();
        const auto second = output();
        mReport["stateAfterSecondUse"] = state(session);
        mReport["outputAfterSecondUse"] = second;
        checks["notReinitialized"] = session && session->property("starts").toInt() == 1 &&
                                     session->property("state").toString() == "running";
        checks["secondUsePrintsAgain"] = printedLines(second, hostTag) == 2;
        checks["oneEngineImageAfterSecondUse"] = images()["engine"].toArray().size() == 1;
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["hostAbiTag"] = hostTag;
        mReport["checks"] = checks;
        finish(ok);
    }
    void finish(bool ok)
    {
        QSettings settings;
        settings.beginGroup("extensions/" + pluginId);
        QJsonObject left;
        for (const auto &key : settings.allKeys())
            if (!mSettingsBefore.contains(key))
                left[key] = QJsonValue::fromVariant(settings.value(key));
        mReport["settingsLeftByTest"] = left;
        if (ok && (mReport["scenario"] == "workspaces" || mReport["scenario"] == "editor" ||
                   mReport["scenario"] == "tools-compose" || mReport["scenario"] == "extensions" ||
                   mReport["scenario"] == "extensions-reopen")) {
            // What the next start of the application would find; workspaces-reopen reads it.
            QSettings saved(settingsFile(), QSettings::IniFormat);
            saved.clear();
            saved.setValue("saved", true);
            saved.beginGroup("settings");
            for (const auto &key : settings.allKeys())
                saved.setValue(key, settings.value(key));
            saved.endGroup();
            saved.sync();
            mReport["settingsForReopen"] = settingsFile();
        }
        settings.remove("");
        for (auto it = mSettingsBefore.cbegin(); it != mSettingsBefore.cend(); ++it)
            settings.setValue(it.key(), it.value());
        mReport["ok"] = ok;
        QFile file(qEnvironmentVariable("AUTOMATION_TEST_REPORT"));
        if (file.open(QIODevice::WriteOnly))
            file.write(QJsonDocument(mReport).toJson());
        // Startup can still be inside a pre-exec() event pump, where exit() is ignored; repeat it
        // until the main event loop takes it.
        auto *quit = new QTimer(this);
        connect(quit, &QTimer::timeout, this, [ok]() { QCoreApplication::exit(ok ? 0 : 1); });
        quit->start(200);
    }

    /** @brief The active model's session, if it is Ready. */
    ModelSessionState readySession() const
    {
        auto *instance = mHost->activeInstance();
        if (instance && mSessions)
            for (const auto &session : mSessions->stateSnapshot().sessions)
                if (session.status == SessionStatus::Ready &&
                    mSessions->resolveSession(session.sessionId) == instance)
                    return session;
        return {};
    }
    void waitForModel()
    {
        if (!readySession().sessionId.isNull()) {
            // Let the window finish its own start-up work first.
            if (mReport["scenario"] == "modes")
                QTimer::singleShot(500, this, &AutomationDriver::driveModes);
            else if (mReport["scenario"] == "debug-spike")
                QTimer::singleShot(500, this, &AutomationDriver::driveDebugSpike);
            else if (mReport["scenario"] == "debug-isolated")
                QTimer::singleShot(500, this, &AutomationDriver::driveDebugIsolated);
            else if (mReport["scenario"] == "debug-dock")
                QTimer::singleShot(500, this, &AutomationDriver::driveDebugDock);
            else if (mReport["scenario"] == "debug-job")
                QTimer::singleShot(500, this, &AutomationDriver::driveDebugJob);
            else if (mReport["scenario"] == "console")
                QTimer::singleShot(500, this, &AutomationDriver::driveConsole);
            else if (mReport["scenario"] == "environments")
                QTimer::singleShot(500, this, &AutomationDriver::driveEnvironments);
            else if (mReport["scenario"] == "workspaces")
                QTimer::singleShot(500, this, &AutomationDriver::driveWorkspaces);
            else if (mReport["scenario"] == "workspaces-reopen")
                QTimer::singleShot(500, this, &AutomationDriver::driveWorkspacesReopen);
            else if (mReport["scenario"] == "editor")
                QTimer::singleShot(500, this, &AutomationDriver::driveEditor);
            else if (mReport["scenario"] == "editor-reopen")
                QTimer::singleShot(500, this, &AutomationDriver::driveEditorReopen);
            else if (mReport["scenario"] == "language")
                QTimer::singleShot(500, this, &AutomationDriver::driveLanguage);
            else if (mReport["scenario"] == "tools")
                QTimer::singleShot(500, this, &AutomationDriver::driveTools);
            else if (mReport["scenario"] == "tools-run")
                QTimer::singleShot(500, this, &AutomationDriver::driveToolsRun);
            else if (mReport["scenario"] == "tools-compose")
                QTimer::singleShot(500, this, &AutomationDriver::driveToolsCompose);
            else if (mReport["scenario"] == "tools-compose-reopen")
                QTimer::singleShot(500, this, &AutomationDriver::driveToolsComposeReopen);
            else if (mReport["scenario"] == "coupling")
                QTimer::singleShot(500, this, &AutomationDriver::driveCoupling);
            else if (mReport["scenario"] == "coupling-templates")
                QTimer::singleShot(500, this, &AutomationDriver::driveCouplingTemplates);
            else if (mReport["scenario"] == "close-guard")
                QTimer::singleShot(500, this, &AutomationDriver::driveCloseGuard);
            else if (mReport["scenario"] == "participant")
                QTimer::singleShot(500, this, &AutomationDriver::driveParticipant);
            else if (mReport["scenario"] == "participant-dock")
                QTimer::singleShot(500, this, &AutomationDriver::driveParticipantDock);
            else if (mReport["scenario"] == "workspace-files")
                QTimer::singleShot(500, this, &AutomationDriver::driveWorkspaceFiles);
            else if (mReport["scenario"] == "pyside")
                QTimer::singleShot(500, this, &AutomationDriver::drivePyside);
            else if (mReport["scenario"] == "extensions")
                QTimer::singleShot(500, this, &AutomationDriver::driveExtensions);
            else if (mReport["scenario"] == "ui-layout")
                QTimer::singleShot(500, this, &AutomationDriver::driveUiLayout);
            else if (mReport["scenario"] == "imports")
                QTimer::singleShot(500, this, &AutomationDriver::driveImports);
            else if (mReport["scenario"] == "ui-capture")
                QTimer::singleShot(500, this, &AutomationDriver::driveUiCapture);
            else if (mReport["scenario"] == "extensions-reopen")
                QTimer::singleShot(500, this, &AutomationDriver::driveExtensionsReopen);
            else if (mReport["scenario"] == "extensions-reopen2")
                QTimer::singleShot(500, this, &AutomationDriver::driveExtensionsReopen2);
            else
                QTimer::singleShot(500, this, &AutomationDriver::driveSection4);
            return;
        }
        if (mWait.elapsed() > 60000) {
            mReport["error"] = "The model opened at startup did not become Ready in 60 s";
            finish(false);
            return;
        }
        QTimer::singleShot(200, this, &AutomationDriver::waitForModel);
    }
    static QJsonObject toJson(const QVariantMap &map) { return QJsonObject::fromVariantMap(map); }
    /** @brief The model window's undo stack: the one Undo acts on for this model. */
    static QUndoStack *undoStack(IModelInstance *instance)
    {
        const auto stacks = instance->lifetime()->findChildren<QUndoStack *>();
        return stacks.size() == 1 ? stacks.first() : nullptr;
    }
    static QJsonArray undoTexts(QUndoStack *stack)
    {
        QJsonArray texts;
        for (int i = 0; stack && i < stack->count(); ++i)
            texts.append(stack->text(i));
        return texts;
    }
    /** @brief Keys whose value went from @p from in the first map to @p to in the second. */
    static QJsonArray changedKeys(const QVariantMap &first, const QVariantMap &second, double from,
                                  double to)
    {
        QJsonArray keys;
        for (auto it = first.cbegin(); it != first.cend(); ++it) {
            bool a = false, b = false;
            const double before = it.value().toDouble(&a);
            const double after = second.value(it.key()).toDouble(&b);
            if (a && b && qAbs(before - from) < 1e-9 && qAbs(after - to) < 1e-9)
                keys.append(it.key());
        }
        return keys;
    }
    void driveSection4()
    {
        QJsonObject checks;
        auto *instance = mHost->activeInstance();
        const auto session = readySession();
        auto *action = findAction();
        auto *python = findSession(action);
        auto *undo = mHost->ui()->mainWindow()->findChild<QAction *>("actionUndo");
        auto *stack = undoStack(instance);
        checks["sessionFound"] = python != nullptr;
        checks["undoActionFound"] = undo != nullptr;
        checks["undoStackFound"] = stack != nullptr;
        const int indexBefore = stack ? stack->index() : -1;
        mReport["undoBefore"] = QJsonObject{{"index", indexBefore}, {"texts", undoTexts(stack)}};
        const auto before = instance->attributes("link", "W1");
        mReport["attributesBefore"] = toJson(before);
        mReport["sessionBefore"] = QJsonObject{{"modelRevision", qint64(session.modelRevision)},
                                               {"stateRevision", qint64(session.stateRevision)}};
        instance->select({{{"type", 2}, {"name", "W1"}}});

        int modelChanges = 0;
        auto *observer = new QObject(this);
        mSessions->observeState(observer, {{StateEventKind::StateChanged}, session.sessionId},
                                [&modelChanges](const StateEvent &event) {
                                    modelChanges += event.changes.testFlag(StateChange::Model);
                                });
        const auto reportFile = qEnvironmentVariable("AUTOMATION_TEST_REPORT");
        const auto script = QFileInfo(reportFile).dir().filePath("section4_example.py");
        QFile::copy(qEnvironmentVariable("AUTOMATION_TEST_SCRIPT"), script);
        auto *runs = action && action->parent()
                         ? action->parent()->findChild<QObject *>("ext." + pluginId + ".runs")
                         : nullptr;
        const auto runFolder = startRun(runs, script, "interactive");
        const auto run = readJson(runFolder + "/run.json");
        mReport["run"] = run;
        checks["runStarted"] = !runFolder.isEmpty();
        checks["scriptSucceeded"] = run["status"].toString() == "succeeded";
        delete observer;
        mReport["output"] = output();
        mReport["stateAfterScript"] = state(python);

        QFile recordFile(QFileInfo(script).dir().filePath("section4.json"));
        const auto record = recordFile.open(QIODevice::ReadOnly)
                                ? QJsonDocument::fromJson(recordFile.readAll()).object()
                                : QJsonObject{};
        mReport["record"] = record;
        checks["readLeaseReadsCrest"] = record["crest_before"].toDouble(-1) == 0.5;
        checks["selectionSeenByPython"] = record["selected_links"] == QJsonArray{"W1"};
        checks["nativeEditWritesCrest"] = record["crest_after"].toDouble(-1) == 1.2;
        checks["snapshotHasTheEdit"] = record["snapshot_crest"].toDouble(-1) == 1.2 &&
                                       QFileInfo::exists(record["snapshot"].toString());
        checks["snapshotSolverStepped"] = record["snapshot_steps"].toInt() > 0;
        checks["runSucceeded"] = record["run_phase"].toString() == "succeeded";
        checks["resultsRead"] = record["result_periods"].toInt() > 0 &&
                                QFileInfo::exists(record["run_output"].toString());
        checks["timeSeriesShown"] = record["plotted"].toBool();

        const auto after = instance->attributes("link", "W1");
        mReport["attributesAfter"] = toJson(after);
        const auto edited = readySession();
        mReport["sessionAfter"] = QJsonObject{{"modelRevision", qint64(edited.modelRevision)},
                                              {"stateRevision", qint64(edited.stateRevision)}};
        mReport["modelChangeEvents"] = modelChanges;
        // Properties, identify and attribute tables read these attributes; views follow Model
        // state changes.
        const auto crestKeys = changedKeys(before, after, 0.5, 1.2);
        mReport["crestAttributeKeys"] = crestKeys;
        checks["attributesShowTheEdit"] = !crestKeys.isEmpty();
        checks["modelRevisionAdvanced"] = edited.modelRevision > session.modelRevision;
        checks["viewsToldOfModelChange"] = modelChanges > 0;
        // The native edit is one undo step, named after it. The run then attaches its results
        // as a layer, which is an undo step of its own, as for Run in the ribbon.
        const int indexAfter = stack ? stack->index() : -1;
        const auto texts = undoTexts(stack);
        mReport["undoAfter"] = QJsonObject{{"index", indexAfter}, {"texts", texts}};
        const auto added = texts.toVariantList().mid(indexBefore, indexAfter - indexBefore);
        checks["nativeEditIsOneUndoStep"] = !added.isEmpty() &&
                                            added.first() == "Raise weir crests" &&
                                            added.count("Raise weir crests") == 1;
        bool onlyLayers = true;
        for (const auto &text : added.mid(1))
            onlyLayers = onlyLayers && text.toString().startsWith("Add Layer");
        checks["onlyTheRunsLayerFollows"] = onlyLayers;
        bool runListed = false;
        for (const auto &process : mActivity->activitySnapshot().processes)
            runListed = runListed || (process.kind == ProcessKind::Run &&
                                      process.sessionId == session.sessionId &&
                                      process.phase == ProcessPhase::Succeeded);
        checks["runInSimulationStatus"] = runListed;

        if (auto *window = qobject_cast<QMdiSubWindow *>(instance->lifetime()))
            if (auto *mdi = window->mdiArea())
                mdi->setActiveSubWindow(window);
        // Undo back to the edit (the layer keeps the edit), then the edit itself.
        for (int i = indexAfter; undo && stack && i > indexBefore + 1; --i)
            undo->trigger();
        checks["layerUndoKeepsTheEdit"] =
            !crestKeys.isEmpty() &&
            changedKeys(after, instance->attributes("link", "W1"), 1.2, 1.2) == crestKeys;
        if (undo)
            undo->trigger();
        const auto undone = instance->attributes("link", "W1");
        mReport["attributesAfterUndo"] = toJson(undone);
        const auto restored = changedKeys(after, undone, 1.2, 0.5);
        checks["oneUndoRestores"] = !crestKeys.isEmpty() && restored == crestKeys;
        checks["undoReturnsToTheStepBefore"] = stack && stack->index() == indexBefore;
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief Pump events until done() or the timeout. @return done(). */
    static bool waitFor(const std::function<bool()> &done, int milliseconds)
    {
        QElapsedTimer timer;
        timer.start();
        while (!done()) {
            if (timer.elapsed() > milliseconds)
                return false;
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QThread::msleep(2);
        }
        return true;
    }
    static QJsonObject readJson(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                              : QJsonObject{};
    }
    /** @brief A text file with its line ends as \n: on Windows git checks the test scripts out
     *  and Python writes text files with \r\n. */
    static QString readText(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly)
                   ? QString::fromUtf8(file.readAll())
                         .replace(QStringLiteral("\r\n"), QStringLiteral("\n"))
                   : QString{};
    }
    /** @brief Start a run through the plugin's run controller. @return Its run folder. */
    QString startRun(QObject *runs, const QString &script, const QString &mode)
    {
        QString folder;
        if (runs)
            QMetaObject::invokeMethod(runs, "start", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, folder), Q_ARG(QString, script),
                                      Q_ARG(QString, mode));
        return folder;
    }
    /** @brief Start a run under the debugger. @return Its run folder. */
    QString startDebugRun(QObject *runs, const QString &script, const QString &mode = "isolated",
                          const QStringList &arguments = {})
    {
        QString folder;
        if (runs)
            QMetaObject::invokeMethod(runs, "start", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, folder), Q_ARG(QString, script),
                                      Q_ARG(QString, mode), Q_ARG(QStringList, arguments),
                                      Q_ARG(bool, true));
        return folder;
    }
    static bool idle(QObject *runs) { return runs && runs->property("state") == "idle"; }
    /** @brief Common record checks for one finished run; adds them under name. */
    static QJsonObject record(const QString &folder, const QString &mode, const QString &status,
                              const QString &script)
    {
        const auto run = readJson(folder + "/run.json");
        QFile scriptFile(script);
        const auto hash =
            scriptFile.open(QIODevice::ReadOnly)
                ? QString::fromLatin1(
                      QCryptographicHash::hash(scriptFile.readAll(), QCryptographicHash::Sha256)
                          .toHex())
                : QString();
        return {{"run", run},
                {"inRunsFolder", QFileInfo(folder).dir().path().endsWith("/.swmmvis/runs")},
                {"mode", run["mode"].toString() == mode},
                {"status", run["status"].toString() == status},
                {"scriptHash", run["script"].toObject()["sha256"].toString() == hash},
                {"times",
                 !run["started"].toString().isEmpty() && !run["finished"].toString().isEmpty()},
                {"versions", run["python"].toString().startsWith("3.13") &&
                                 run["packages"].toObject().contains("openswmm") &&
                                 run["packages"].toObject().contains("swmmvis") &&
                                 run["packages"].toObject().contains("numpy")},
                {"engineAbiTag", !run["engineAbiTag"].toString().isEmpty()},
                {"application", !run["application"].toObject()["guiVersion"].toString().isEmpty()},
                {"stdoutLog", QFileInfo::exists(folder + "/stdout.log")},
                {"outputsFolder", QFileInfo(folder + "/outputs").isDir()},
                {"noRunningMarker", !QFileInfo::exists(folder + "/RUNNING")}};
    }
    static bool allTrue(const QJsonObject &checks)
    {
        for (auto it = checks.begin(); it != checks.end(); ++it)
            if (it.value().isBool() && !it.value().toBool())
                return false;
        return true;
    }
    static bool autosaved(const QJsonObject &run)
    {
        const auto paths = run["autosave"].toArray();
        bool ok = !paths.isEmpty();
        for (const auto &path : paths)
            ok = ok && QFileInfo::exists(path.toString());
        return ok;
    }
    void driveModes()
    {
        trustProjectScripts();
        QJsonObject checks;
        auto *instance = mHost->activeInstance();
        auto *action = findAction();
        auto *runs = action && action->parent()
                         ? action->parent()->findChild<QObject *>("ext." + pluginId + ".runs")
                         : nullptr;
        checks["runControllerFound"] = runs != nullptr;
        if (!runs) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const QString activeRunKey = "extensions/" + pluginId + "/activeRun";
        // Scripts run from a copy in this run's folder, so their run records land there.
        const auto scripts = QDir(
            QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir().filePath("scripts"));
        QDir().mkpath(scripts.path());
        for (const auto &name : {"interactive_record.py", "job_live_handle.py", "busy.py",
                                 "isolated_snapshot.py", "crash.py", "argv_probe.py"})
            QFile::copy(QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS")).filePath(name),
                        scripts.filePath(name));
        QJsonObject runsReport;

        // Interactive: synchronous on the GUI thread.
        {
            const auto script = scripts.filePath("interactive_record.py");
            const auto folder = startRun(runs, script, "interactive");
            auto c = record(folder, "interactive", "succeeded", script);
            c["printed"] = readText(folder + "/stdout.log").contains("interactive: hello from");
            c["outputWritten"] = readText(folder + "/outputs/interactive.txt") == "interactive";
            c["autosaved"] = autosaved(c["run"].toObject());
            c["activeRunCleared"] = !QSettings().contains(activeRunKey);
            runsReport["interactive"] = c;
            checks["interactiveRunRecorded"] = idle(runs) && allTrue(c);
        }
        // Job: the live engine is refused; inst.apply edits it on the GUI thread.
        {
            auto *stack = undoStack(instance);
            const int indexBefore = stack ? stack->index() : -1;
            const auto script = scripts.filePath("job_live_handle.py");
            const auto folder = startRun(runs, script, "job");
            const bool finished = waitFor([runs] { return idle(runs); }, 60000);
            auto c = record(folder, "job", "succeeded", script);
            const auto job = readJson(folder + "/outputs/job.json");
            c["job"] = job;
            c["finished"] = finished;
            for (const char *name : {"solver", "native_edit"}) {
                const auto text = job[name].toString();
                c[QString(name) + "Refused"] =
                    text.contains("GUI thread") && text.contains("inst.apply(label, fn)");
            }
            c["ranOnAWorker"] = job["thread"].toDouble() != job["main_thread"].toDouble() &&
                                job["thread"].toDouble() != 0;
            c["applyEdited"] = job["applied"].toDouble(-1) == 0.9;
            bool attributeShows = false;
            for (const auto &value : job["crest_after"].toObject())
                attributeShows = attributeShows || value.toDouble(-1) == 0.9;
            c["attributesShowApply"] = attributeShows;
            c["applyIsOneUndoStep"] = stack && stack->index() == indexBefore + 1 &&
                                      stack->undoText() == "Raise the crest from a job";
            c["printed"] = readText(folder + "/stdout.log").contains("job finished");
            c["progressRecorded"] =
                c["run"].toObject()["progress"].toObject()["fraction"].toDouble() == 0.5;
            c["autosaved"] = autosaved(c["run"].toObject());
            c["activeRunCleared"] = !QSettings().contains(activeRunKey);
            runsReport["job"] = c;
            checks["jobRefusedLiveEngineAndApplied"] = allTrue(c);
        }
        // Stop: a busy job and a busy isolated run end within 1 s of Stop.
        for (const QString mode : {"job", "isolated"}) {
            const auto script = scripts.filePath("busy.py");
            const auto folder = startRun(runs, script, mode);
            const bool started =
                waitFor([folder] { return QFileInfo::exists(folder + "/outputs/started"); }, 30000);
            QElapsedTimer stopTimer;
            stopTimer.start();
            if (runs)
                QMetaObject::invokeMethod(runs, "stop", Qt::DirectConnection);
            const bool ended = waitFor([runs] { return idle(runs); }, 10000);
            const auto elapsed = stopTimer.elapsed();
            auto c = record(folder, mode, "stopped", script);
            c["started"] = started;
            c["ended"] = ended;
            c["stopToEndMilliseconds"] = double(elapsed);
            c["withinOneSecond"] = started && ended && elapsed <= 1000;
            runsReport["stop-" + mode] = c;
            checks["stop" + QString(mode == "job" ? "Job" : "Isolated") + "WithinOneSecond"] =
                allTrue(c);
        }
        // Isolated: reads the snapshot it was handed with a private Solver.
        {
            const auto script = scripts.filePath("isolated_snapshot.py");
            const auto folder = startRun(runs, script, "isolated");
            const bool finished = waitFor([runs] { return idle(runs); }, 60000);
            auto c = record(folder, "isolated", "succeeded", script);
            const auto result = readJson(folder + "/outputs/isolated.json");
            c["result"] = result;
            c["finished"] = finished;
            c["snapshotHandedOver"] =
                !QDir(folder + "/snapshot").entryList({"*.inp"}, QDir::Files).isEmpty();
            c["readTheLiveState"] = result["crest"].toDouble(-1) == 0.9;
            c["stepped"] = result["steps"].toInt() > 0 && result["mode"] == "isolated";
            c["printed"] = readText(folder + "/stdout.log").contains("isolated: crest");
            c["progressRecorded"] =
                c["run"].toObject()["progress"].toObject()["fraction"].toDouble() == 1.0;
            runsReport["isolated"] = c;
            checks["isolatedRunsOnTheSnapshot"] = allTrue(c);
        }
        // Isolated crash: the application keeps running; the run folder is complete.
        {
            const auto script = scripts.filePath("crash.py");
            const auto folder = startRun(runs, script, "isolated");
            const bool finished = waitFor([runs] { return idle(runs); }, 60000);
            auto c = record(folder, "isolated", "crashed", script);
            c["finished"] = finished;
            c["printedBeforeCrash"] =
                readText(folder + "/stdout.log").contains("crash: about to abort");
            c["snapshotKept"] =
                !QDir(folder + "/snapshot").entryList({"*.inp"}, QDir::Files).isEmpty();
            c["exitRecorded"] = !c["run"].toObject()["exit"].toObject().isEmpty();
            c["applicationAlive"] = mHost->activeInstance() == instance && instance->isOpen();
            runsReport["crash"] = c;
            checks["isolatedCrashLeavesACompleteRunFolder"] = allTrue(c);
        }
        // A run left behind by an application crash is found and marked at the next start.
        {
            const QString folder = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT"))
                                       .dir()
                                       .filePath("left-behind/.swmmvis/runs/20261205T000000Z-left");
            QDir().mkpath(folder);
            QFile run(folder + "/run.json");
            if (run.open(QIODevice::WriteOnly))
                run.write(QJsonDocument(QJsonObject{{"status", "running"},
                                                    {"mode", "job"},
                                                    {"script", QJsonObject{{"path", "left.py"}}}})
                              .toJson());
            run.close();
            QFile marker(folder + "/RUNNING");
            if (marker.open(QIODevice::WriteOnly))
                marker.write("job\n");
            marker.close();
            QSettings().setValue(activeRunKey, folder);
            if (runs)
                QMetaObject::invokeMethod(runs, "recoverCrashedRun", Qt::DirectConnection);
            const auto recovered = readJson(folder + "/run.json");
            QJsonObject c{{"run", recovered},
                          {"markedCrashed", recovered["status"] == "crashed"},
                          {"markerRemoved", !QFileInfo::exists(folder + "/RUNNING")},
                          {"settingCleared", !QSettings().contains(activeRunKey)},
                          {"reported", output().contains(QDir::toNativeSeparators(folder))}};
            runsReport["leftBehind"] = c;
            checks["leftBehindRunMarkedAndReported"] = allTrue(c);
        }
        // Arguments: every mode hands the script its arguments as sys.argv[1:], unchanged.
        {
            const QStringList arguments{"--days", "3", "two words", "na\u00efve \"quoted\" 'x'",
                                        ""};
            const auto script = scripts.filePath("argv_probe.py");
            QJsonObject c;
            for (const QString mode : {"interactive", "job", "isolated"}) {
                QString folder;
                if (runs)
                    QMetaObject::invokeMethod(runs, "start", Qt::DirectConnection,
                                              Q_RETURN_ARG(QString, folder), Q_ARG(QString, script),
                                              Q_ARG(QString, mode), Q_ARG(QStringList, arguments));
                const bool finished =
                    !folder.isEmpty() && waitFor([runs] { return idle(runs); }, 60000);
                const auto argv = readJson(folder + "/outputs/argv.json")["argv"].toArray();
                c[mode + ".argv"] = argv;
                c[mode + ".finished"] = finished;
                c[mode + ".scriptFirst"] =
                    !argv.isEmpty() && QFileInfo(argv[0].toString()) == QFileInfo(script);
                QStringList received;
                for (qsizetype i = 1; i < argv.size(); ++i)
                    received << argv[i].toString();
                c[mode + ".arguments"] =
                    argv.size() == arguments.size() + 1 && received == arguments;
                c[mode + ".recorded"] = readJson(folder + "/run.json")["arguments"].toArray() ==
                                        QJsonArray::fromStringList(arguments);
            }
            runsReport["arguments"] = c;
            checks["argumentsReachSysArgvInEveryMode"] = allTrue(c);
        }
        mReport["runs"] = runsReport;
        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief Output blocks the host located at path:line (its link tooltip names both). */
    static QStringList locatedOutput(const QString &path, int line)
    {
        const auto where = path + ":" + QString::number(line);
        QStringList located;
        for (auto *widget : QApplication::allWidgets()) {
            auto *text = qobject_cast<QPlainTextEdit *>(widget);
            if (!text || text->objectName() != "ext." + pluginId + ".output")
                continue;
            for (auto block = text->document()->begin(); block.isValid(); block = block.next())
                for (auto it = block.begin(); !it.atEnd(); ++it)
                    if (it.fragment().charFormat().toolTip().endsWith(where)) {
                        located.append(block.text());
                        break;
                    }
        }
        return located;
    }
    /**
     * @brief Debugger spike (D0): a job that connects to a debug adapter an outside client
     * holds, so the client can pause it at a breakpoint; a GUI-thread timer ticks meanwhile.
     * @details The script is AUTOMATION_TEST_SCRIPT; AUTOMATION_DEBUG_PORT and
     * AUTOMATION_DEBUGPY_PATH reach it through the environment. The report records the ticks
     * and the run's record; the outside client records the DAP side.
     */
    void driveDebugSpike()
    {
        trustProjectScripts();
        QJsonObject checks;
        auto *runs = pluginObject("runs");
        checks["runControllerFound"] = runs != nullptr;
        if (!runs) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto scripts = QDir(
            QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir().filePath("scripts"));
        QDir().mkpath(scripts.path());
        const auto script = scripts.filePath("debug_job_probe.py");
        QFile::copy(qEnvironmentVariable("AUTOMATION_TEST_SCRIPT"), script);
        // Ticks of a GUI-thread timer while the job is paused show the window stays free.
        int ticks = 0;
        QTimer ticker;
        connect(&ticker, &QTimer::timeout, this, [&ticks] { ++ticks; });
        ticker.start(50);
        QElapsedTimer clock;
        clock.start();
        QJsonArray samples;
        const auto folder = startRun(runs, script, "job");
        const bool finished = waitFor(
            [&] {
                if (samples.isEmpty() ||
                    clock.elapsed() - samples.last().toObject()["ms"].toInt() >= 1000)
                    samples.append(QJsonObject{{"ms", int(clock.elapsed())}, {"ticks", ticks}});
                return idle(runs);
            },
            180000);
        ticker.stop();
        auto c = record(folder, "job", "succeeded", script);
        c["finished"] = finished;
        c["ticks"] = ticks;
        c["elapsedMs"] = int(clock.elapsed());
        c["samples"] = samples;
        c["printed"] = readText(folder + "/stdout.log").contains("job result 7");
        // The outside client holds the pause for about 3 s; 50 ms ticks keep coming meanwhile.
        c["tickedWhilePaused"] = ticks > 20;
        mReport["run"] = c;
        checks["jobDebuggedAndGuiFree"] = allTrue(c);
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief Debugger D4: a job under the debugger pauses at a breakpoint on its worker (the
     * session names the thread Job) while a GUI-thread timer keeps ticking; Locals are read;
     * Continue finishes the run with `debug` in its record. A plain job afterwards runs
     * through the breakpoint. A second debug job attaches again and Stop while paused ends it
     * within a second. A callback the script sends to the GUI thread with a breakpoint inside
     * runs without pausing, and the run says so. */
    void driveDebugJob()
    {
        trustProjectScripts();
        QJsonObject checks;
        auto *runs = pluginObject("runs");
        auto *debug = pluginObject("debug");
        auto *breakpoints = pluginObject("breakpoints");
        auto *variables = pluginWidget<QTreeView>("debugger.variables");
        auto *console = pluginObject("console.model");
        checks["debuggerFound"] = runs && debug && breakpoints && variables && console;
        if (!checks["debuggerFound"].toBool()) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto scripts = QDir(
            QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir().filePath("scripts"));
        QDir().mkpath(scripts.path());
        const auto script = scripts.filePath("debug_job_probe.py");
        QFile::copy(qEnvironmentVariable("AUTOMATION_TEST_SCRIPT"), script);
        const int line = 13;     // `items = {...}` in compute(): a, b and total exist
        const int editLine = 19; // inside edit(), the callback apply() runs on the GUI thread
        const auto toggle = [breakpoints, script](int at) {
            bool set = false;
            QMetaObject::invokeMethod(breakpoints, "toggle", Qt::DirectConnection,
                                      Q_RETURN_ARG(bool, set), Q_ARG(QString, script),
                                      Q_ARG(int, at));
            return set;
        };
        checks["breakpointSet"] = toggle(line);
        const auto pausedAt = [debug, script](int at) {
            return debug->property("state") == "paused" &&
                   debug->property("pausedPath").toString() == script &&
                   debug->property("pausedLine").toInt() == at;
        };
        const auto debuggerIdle = [debug] { return debug->property("state") == "idle"; };
        auto *model = variables->model();
        const auto valueOf = [model](const QModelIndex &parent, const QString &name) {
            for (int row = 0; row < model->rowCount(parent); ++row)
                if (model->index(row, 0, parent).data().toString() == name)
                    return model->index(row, 1, parent).data().toString();
            return QString();
        };
        const auto merge = [](QJsonObject &into, const QJsonObject &from) {
            for (auto it = from.begin(); it != from.end(); ++it)
                into[it.key()] = it.value();
        };
        const auto debuggerLog = [console]() {
            QStringList result;
            QMetaObject::invokeMethod(console, "lines", Qt::DirectConnection,
                                      Q_RETURN_ARG(QStringList, result),
                                      Q_ARG(QString, QString("debugger")));
            return QJsonArray::fromStringList(result);
        };
        // A GUI-thread timer: its ticks while the job is paused show the window stays free.
        int ticks = 0;
        QTimer ticker;
        connect(&ticker, &QTimer::timeout, this, [&ticks] { ++ticks; });
        ticker.start(50);
        // 1. Pause on the worker, read Locals, continue to the end.
        {
            const auto folder = startDebugRun(runs, script, "job");
            QJsonObject c{{"started", !folder.isEmpty()}};
            c["pausedAtBreakpoint"] = waitFor([&] { return pausedAt(line); }, 90000);
            c["framesAtPause"] = QJsonArray::fromVariantList(debug->property("frames").toList());
            c["threadNamedJob"] = waitFor(
                [debug] { return debug->property("threadName").toString() == "Job"; }, 10000);
            c["threadName"] = debug->property("threadName").toString();
            const int before = ticks;
            waitFor([] { return false; }, 1000);
            c["stateAfterHold"] = debug->property("state").toString();
            c["logAfterHold"] = debuggerLog();
            c["ticksWhilePaused"] = ticks - before;
            c["guiFreeWhilePaused"] = ticks - before >= 10;
            c["twoScopes"] = waitFor([model] { return model->rowCount() >= 2; }, 10000);
            c["frameId"] = debug->property("frameId").toInt();
            c["frames"] = QJsonArray::fromVariantList(debug->property("frames").toList());
            c["rootRows"] = model->rowCount();
            const auto locals = model->index(0, 0);
            c["localsFirst"] = locals.data().toString() == "Locals";
            c["localsFetched"] =
                waitFor([model, locals] { return model->rowCount(locals) >= 3; }, 10000);
            c["locals"] = QJsonObject{{"a", valueOf(locals, "a")},
                                      {"b", valueOf(locals, "b")},
                                      {"total", valueOf(locals, "total")}};
            c["localValues"] = valueOf(locals, "a") == "3" && valueOf(locals, "b") == "4" &&
                               valueOf(locals, "total") == "7";
            QMetaObject::invokeMethod(debug, "continueRun", Qt::DirectConnection);
            c["finished"] = waitFor([runs] { return idle(runs); }, 60000);
            merge(c, record(folder, "job", "succeeded", script));
            const auto recorded = c["run"].toObject()["debug"].toObject();
            c["debugRecorded"] =
                recorded["transport"].toString() == "adapter" && recorded["port"].toInt() > 0;
            c["printed"] =
                readText(folder + "/stdout.log").contains("result 14 items ['a', 'b', 'names']");
            c["debuggerIdle"] = waitFor(debuggerIdle, 10000);
            c["debuggerLog"] = debuggerLog();
            mReport["debugJob"] = c;
            checks["pausesOnTheWorkerAndFinishes"] = allTrue(c);
        }
        // 2. A plain job afterwards runs through the breakpoint: the session's end cleared it.
        {
            bool paused = false;
            const auto folder = startRun(runs, script, "job");
            QJsonObject c{{"started", !folder.isEmpty()}};
            c["finished"] = waitFor(
                [&] {
                    paused = paused || debug->property("state") == "paused";
                    return idle(runs);
                },
                60000);
            c["neverPaused"] = !paused;
            merge(c, record(folder, "job", "succeeded", script));
            mReport["plainJobAfterwards"] = c;
            checks["plainJobRunsThrough"] = allTrue(c);
        }
        // 3. A second debug job attaches again; Stop while paused ends it within a second (the
        // script would otherwise sleep 5 s).
        {
            const auto folder = startDebugRun(runs, script, "job", {"sleep", "5"});
            QJsonObject c{{"started", !folder.isEmpty()}};
            c["pausedAtBreakpoint"] = waitFor([&] { return pausedAt(line); }, 90000);
            QElapsedTimer timer;
            timer.start();
            QMetaObject::invokeMethod(runs, "stop", Qt::DirectConnection);
            c["ended"] = waitFor([runs] { return idle(runs); }, 10000);
            const auto elapsed = timer.elapsed();
            c["stopToEndMilliseconds"] = double(elapsed);
            c["withinASecond"] = elapsed <= 1000;
            merge(c, record(folder, "job", "stopped", script));
            c["debuggerIdle"] = waitFor(debuggerIdle, 10000);
            mReport["stopWhilePaused"] = c;
            checks["reattachesAndStopEndsThePausedJob"] = allTrue(c);
        }
        // 4. A callback sent to the GUI thread with a breakpoint inside runs unpaused (a pause
        // there would hold the window with nothing left to resume it), and the run says so.
        {
            checks["editBreakpointSet"] = toggle(editLine);
            bool pausedInEdit = false;
            const auto folder = startDebugRun(runs, script, "job", {"apply"});
            QJsonObject c{{"started", !folder.isEmpty()}};
            c["pausedAtBreakpoint"] = waitFor([&] { return pausedAt(line); }, 90000);
            QMetaObject::invokeMethod(debug, "continueRun", Qt::DirectConnection);
            c["finished"] = waitFor(
                [&] {
                    pausedInEdit = pausedInEdit || pausedAt(editLine);
                    return idle(runs);
                },
                60000);
            c["neverPausedOnTheGuiThread"] = !pausedInEdit;
            merge(c, record(folder, "job", "succeeded", script));
            const auto printed = readText(folder + "/stdout.log");
            c["applied"] = printed.contains("applied True");
            c["said"] = printed.contains("do not pause") &&
                        printed.contains(QStringLiteral("line %1").arg(editLine));
            mReport["guiCallback"] = c;
            checks["guiCallbackRunsUnpausedAndIsReported"] = allTrue(c);
        }
        ticker.stop();
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief Debugger D2: an isolated run under the debugger pauses at a breakpoint, the editor
     * opens the file at that line, Step Over moves one line, Continue finishes the run with a
     * complete record; a second run is stopped while paused. */
    void driveDebugIsolated()
    {
        trustProjectScripts();
        QJsonObject checks;
        auto *runs = pluginObject("runs");
        auto *debug = pluginObject("debug");
        auto *breakpoints = pluginObject("breakpoints");
        checks["debuggerFound"] = runs && debug && breakpoints;
        if (!checks["debuggerFound"].toBool()) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto scripts = QDir(
            QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir().filePath("scripts"));
        QDir().mkpath(scripts.path());
        const auto script = scripts.filePath("debug_probe.py");
        QFile::copy(qEnvironmentVariable("AUTOMATION_TEST_SCRIPT"), script);
        const int line = 9; // `items = {...}` in compute()
        bool set = false;
        QMetaObject::invokeMethod(breakpoints, "toggle", Qt::DirectConnection,
                                  Q_RETURN_ARG(bool, set), Q_ARG(QString, script),
                                  Q_ARG(int, line));
        checks["breakpointSet"] = set;
        const auto pausedAt = [debug, script](int at) {
            return debug->property("state") == "paused" &&
                   debug->property("pausedPath").toString() == script &&
                   debug->property("pausedLine").toInt() == at;
        };
        const auto debuggerIdle = [debug] { return debug->property("state") == "idle"; };
        const auto editorOf = [script]() -> QWidget * {
            for (auto *widget : QApplication::allWidgets())
                if (widget->objectName() == "ext." + pluginId + ".editor.text" &&
                    widget->property("path").toString() == script)
                    return widget;
            return nullptr;
        };
        const auto merge = [](QJsonObject &into, const QJsonObject &from) {
            for (auto it = from.begin(); it != from.end(); ++it)
                into[it.key()] = it.value();
        };
        // 1. Pause at the breakpoint, step over, continue to the end.
        {
            const auto folder = startDebugRun(runs, script);
            QJsonObject c{{"started", !folder.isEmpty()}};
            c["pausedAtBreakpoint"] = waitFor([&] { return pausedAt(line); }, 90000);
            c["pausedState"] = QJsonObject{{"state", debug->property("state").toString()},
                                           {"path", debug->property("pausedPath").toString()},
                                           {"line", debug->property("pausedLine").toInt()}};
            auto *text = editorOf();
            c["editorOpenedAtPausedLine"] = text && text->property("pausedLine").toInt() == line;
            QMetaObject::invokeMethod(debug, "stepOver", Qt::DirectConnection);
            c["steppedOver"] = waitFor([&] { return pausedAt(line + 1); }, 30000);
            c["editorFollowsTheStep"] =
                text &&
                waitFor([&] { return text->property("pausedLine").toInt() == line + 1; }, 5000);
            QMetaObject::invokeMethod(debug, "continueRun", Qt::DirectConnection);
            c["finished"] = waitFor([runs] { return idle(runs); }, 60000);
            merge(c, record(folder, "isolated", "succeeded", script));
            c["debugRecorded"] = c["run"].toObject()["debug"].toObject()["port"].toInt() > 0;
            c["printed"] =
                readText(folder + "/stdout.log").contains("result 17 items ['a', 'b', 'names']");
            c["debuggerIdle"] = waitFor(debuggerIdle, 10000);
            c["pausedMarkCleared"] = !text || text->property("pausedLine").toInt() == 0;
            mReport["debugRun"] = c;
            checks["pausesStepsAndFinishes"] = allTrue(c);
        }
        // 2. Stop while paused ends the child within 2 s (the SIGTERM path, then kill).
        {
            const auto folder = startDebugRun(runs, script);
            QJsonObject c{{"started", !folder.isEmpty()}};
            c["pausedAtBreakpoint"] = waitFor([&] { return pausedAt(line); }, 90000);
            QElapsedTimer timer;
            timer.start();
            QMetaObject::invokeMethod(runs, "stop", Qt::DirectConnection);
            c["ended"] = waitFor([runs] { return idle(runs); }, 10000);
            const auto elapsed = timer.elapsed();
            c["stopToEndMilliseconds"] = double(elapsed);
            c["withinTwoSeconds"] = elapsed <= 2500;
            merge(c, record(folder, "isolated", "stopped", script));
            c["debuggerIdle"] = waitFor(debuggerIdle, 10000);
            mReport["stopWhilePaused"] = c;
            checks["stopWhilePausedEndsTheChild"] = allTrue(c);
        }
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    void driveDebugDock()
    {
        trustProjectScripts();
        QJsonObject checks;
        auto *runs = pluginObject("runs");
        auto *debug = pluginObject("debug");
        auto *breakpoints = pluginObject("breakpoints");
        auto *main = mHost->ui()->mainWindow();
        auto *window = qobject_cast<QMainWindow *>(main);
        const auto prefix = "ext." + pluginId + ".";
        auto *dock = main ? main->findChild<QDockWidget *>(prefix + "debugger") : nullptr;
        auto *frames = pluginWidget<QTreeView>("debugger.frames");
        auto *variables = pluginWidget<QTreeView>("debugger.variables");
        auto *output = pluginWidget<QPlainTextEdit>("debugger.evaluate.output");
        auto *state = pluginWidget<QLabel>("debugger.state");
        checks["dockFound"] = runs && debug && breakpoints && window && dock && frames &&
                              variables && output && state;
        if (!checks["dockFound"].toBool()) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        // Placement: on the right, titled Debug, hidden until a pause (a dock's tab bar lists
        // only shown docks, so "behind the Workspace" is checked once it is shown). Docks
        // are laid out in a shown window. The Automation docks start hidden when no saved
        // layout places them, so the Workspace is opened as a user would, by its Panels button.
        main->show();
        for (auto *action : main->actions())
            if (action->objectName() == prefix + "show-workspace")
                action->trigger();
        QJsonObject placement;
        placement["area"] = int(window->dockWidgetArea(dock));
        placement["right"] = window->dockWidgetArea(dock) == Qt::RightDockWidgetArea;
        placement["title"] = dock->windowTitle();
        placement["titledDebug"] = dock->windowTitle() == "Debug";
        placement["hiddenAtStart"] = dock->isHidden();
        placement["stateAtStart"] = state->text();
        placement["saysNoSession"] = state->text() == "No debug session.";
        mReport["placement"] = placement;
        checks["dockPlacedAndHidden"] = allTrue(placement);

        const auto scripts = QDir(
            QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir().filePath("scripts"));
        QDir().mkpath(scripts.path());
        const auto script = scripts.filePath("debug_probe.py");
        QFile::copy(qEnvironmentVariable("AUTOMATION_TEST_SCRIPT"), script);
        const int line = 9; // `items = {...}` in compute(): a, b and total exist, items not yet
        bool set = false;
        QMetaObject::invokeMethod(breakpoints, "toggle", Qt::DirectConnection,
                                  Q_RETURN_ARG(bool, set), Q_ARG(QString, script),
                                  Q_ARG(int, line));
        checks["breakpointSet"] = set;
        const auto pausedAt = [debug, script](int at) {
            return debug->property("state") == "paused" &&
                   debug->property("pausedPath").toString() == script &&
                   debug->property("pausedLine").toInt() == at;
        };
        auto *model = variables->model();
        const auto rowNamed = [model](const QModelIndex &parent, const QString &name) {
            for (int row = 0; row < model->rowCount(parent); ++row)
                if (model->index(row, 0, parent).data().toString() == name)
                    return model->index(row, 0, parent);
            return QModelIndex();
        };
        const auto valueOf = [model, rowNamed](const QModelIndex &parent, const QString &name) {
            const auto index = rowNamed(parent, name);
            return index.isValid() ? model->index(index.row(), 1, parent).data().toString()
                                   : QString();
        };
        const auto names = [model](const QModelIndex &parent) {
            QStringList list;
            for (int row = 0; row < model->rowCount(parent); ++row)
                list << model->index(row, 0, parent).data().toString();
            return list;
        };
        // Evaluate, and answer with the output's last line once the answer has been shown.
        const auto evaluate = [debug, output](const QString &expression) {
            const int before = output->document()->blockCount();
            QMetaObject::invokeMethod(debug, "evaluate", Qt::DirectConnection,
                                      Q_ARG(QString, expression));
            waitFor([output, before] { return output->document()->blockCount() >= before + 2; },
                    15000);
            const auto lines = output->toPlainText().split('\n');
            return lines.isEmpty() ? QString() : lines.last();
        };
        const auto editorOf = [script]() -> QWidget * {
            for (auto *widget : QApplication::allWidgets())
                if (widget->objectName() == "ext." + pluginId + ".editor.text" &&
                    widget->property("path").toString() == script)
                    return widget;
            return nullptr;
        };
        const auto merge = [](QJsonObject &into, const QJsonObject &from) {
            for (auto it = from.begin(); it != from.end(); ++it)
                into[it.key()] = it.value();
        };

        const auto folder = startDebugRun(runs, script);
        QJsonObject c{{"started", !folder.isEmpty()}};
        c["pausedAtBreakpoint"] = waitFor([&] { return pausedAt(line); }, 90000);
        c["dockShownOnPause"] = waitFor([dock] { return !dock->isHidden(); }, 5000);
        const auto tabbedWith = [window, dock] {
            QStringList names;
            for (auto *other : window->tabifiedDockWidgets(dock))
                names << other->objectName();
            return names;
        };
        c["behindTheWorkspace"] =
            waitFor([&] { return tabbedWith().contains(prefix + "workspace"); }, 5000);
        c["tabbedWith"] = QJsonArray::fromStringList(tabbedWith());
        c["stateText"] = state->text();
        c["stateSaysWhere"] = state->text().contains("compute") && state->text().contains("line 9");
        // The stack, top first, in the model and in the view.
        const auto stack = debug->property("frames").toList();
        QJsonArray listed;
        for (const auto &frame : stack)
            listed.append(QJsonObject{{"name", frame.toMap()["name"].toString()},
                                      {"line", frame.toMap()["line"].toInt()}});
        c["frames"] = listed;
        c["stackIsComputeMainModule"] =
            stack.size() == 3 && stack[0].toMap()["name"] == "compute" &&
            stack[0].toMap()["line"] == 9 && stack[1].toMap()["name"] == "main" &&
            stack[1].toMap()["line"] == 15 && stack[2].toMap()["name"] == "<module>" &&
            stack[2].toMap()["line"] == 22;
        c["frameViewListsThem"] = waitFor(
            [frames, &stack] {
                return frames->model() && frames->model()->rowCount() == stack.size();
            },
            5000);
        // Locals, expanded by the dock itself, with the arguments and total.
        c["twoScopes"] = waitFor([model] { return model->rowCount() >= 2; }, 10000);
        c["scopes"] = QJsonArray::fromStringList(names({}));
        const auto locals = model->index(0, 0);
        c["localsFirst"] = locals.data().toString() == "Locals";
        c["localsExpanded"] =
            waitFor([variables, locals] { return variables->isExpanded(locals); }, 5000);
        c["localsFetched"] =
            waitFor([model, locals] { return model->rowCount(locals) >= 3; }, 10000);
        c["locals"] = QJsonObject{{"a", valueOf(locals, "a")},
                                  {"b", valueOf(locals, "b")},
                                  {"total", valueOf(locals, "total")}};
        c["localValues"] = valueOf(locals, "a") == "3" && valueOf(locals, "b") == "4" &&
                           valueOf(locals, "total") == "7";
        // Step over: items exists now; its children are fetched once, when it is expanded.
        QMetaObject::invokeMethod(debug, "stepOver", Qt::DirectConnection);
        c["steppedOver"] = waitFor([&] { return pausedAt(line + 1); }, 30000);
        c["itemsListed"] =
            waitFor([&] { return rowNamed(model->index(0, 0), "items").isValid(); }, 10000);
        const auto items = rowNamed(model->index(0, 0), "items");
        c["itemsValue"] = items.isValid()
                              ? model->index(items.row(), 1, items.parent()).data().toString()
                              : QString();
        c["itemsExpandable"] =
            items.isValid() && model->hasChildren(items) && model->canFetchMore(items);
        if (items.isValid())
            model->fetchMore(items);
        c["itemsChildrenFetched"] =
            items.isValid() &&
            waitFor([model, items] { return model->rowCount(items) >= 3; }, 10000);
        const auto children = items.isValid() ? names(items) : QStringList();
        c["itemsChildren"] = QJsonArray::fromStringList(children);
        c["namesKeyListed"] = children.contains("'names'");
        const int count = items.isValid() ? model->rowCount(items) : -1;
        if (items.isValid())
            model->fetchMore(items);
        waitFor([] { return false; }, 500);
        c["fetchedOnce"] =
            items.isValid() && !model->canFetchMore(items) && model->rowCount(items) == count;
        // Evaluate in the paused frame.
        c["sum"] = evaluate("total + 1");
        c["evaluatesTheSum"] = c["sum"] == "8";
        c["lookup"] = evaluate("items['names']");
        c["evaluatesTheLookup"] = c["lookup"] == "['x', 'y']";
        c["error"] = evaluate("nosuch");
        c["reportsTheNameError"] = c["error"].toString().contains("NameError");
        // Another frame: the editor goes to its line while the paused mark stays, and its scopes
        // replace the variables (main has no locals yet; its globals name compute).
        const int mainFrame = stack.size() > 1 ? stack[1].toMap()["id"].toInt() : 0;
        QMetaObject::invokeMethod(debug, "selectFrame", Qt::DirectConnection,
                                  Q_ARG(int, mainFrame));
        c["frameSelected"] = waitFor(
            [debug, mainFrame] { return debug->property("frameId").toInt() == mainFrame; }, 5000);
        auto *text = editorOf();
        auto *label =
            text ? text->parentWidget()->findChild<QLabel *>(prefix + "editor.status") : nullptr;
        c["editorAtTheFrameLine"] =
            label && waitFor([label] { return label->text().startsWith("Ln 15,"); }, 5000);
        c["pausedMarkStays"] = text && text->property("pausedLine").toInt() == line + 1;
        c["globalsNameCompute"] = waitFor(
            [model, rowNamed] {
                const auto globals = model->index(1, 0);
                if (model->rowCount() < 2 || !globals.isValid())
                    return false;
                if (model->canFetchMore(globals))
                    model->fetchMore(globals);
                if (rowNamed(globals, "compute").isValid())
                    return true;
                // debugpy groups functions under "function variables" by default.
                const auto group = rowNamed(globals, "function variables");
                if (!group.isValid())
                    return false;
                if (model->canFetchMore(group))
                    model->fetchMore(group);
                return rowNamed(group, "compute").isValid();
            },
            10000);
        c["mainHasNoTotal"] = !rowNamed(model->index(0, 0), "total").isValid();
        // Continue to the end: the dock hides, the stack and the variables are gone.
        QMetaObject::invokeMethod(debug, "continueRun", Qt::DirectConnection);
        c["finished"] = waitFor([runs] { return idle(runs); }, 60000);
        c["debuggerIdle"] = waitFor([debug] { return debug->property("state") == "idle"; }, 10000);
        c["dockHiddenAfter"] = waitFor([dock] { return dock->isHidden(); }, 5000);
        c["stackCleared"] = debug->property("frames").toList().isEmpty() && frames->model() &&
                            frames->model()->rowCount() == 0;
        c["variablesCleared"] = model->rowCount() == 0;
        c["stateSaysNoSession"] = state->text() == "No debug session.";
        merge(c, record(folder, "isolated", "succeeded", script));
        mReport["dock"] = c;
        checks["dockShowsStackVariablesAndEvaluates"] = allTrue(c);
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    void driveConsole()
    {
        trustProjectScripts();
        QJsonObject checks;
        auto *action = findAction();
        auto *root = action ? action->parent() : nullptr;
        auto *runs = root ? root->findChild<QObject *>("ext." + pluginId + ".runs") : nullptr;
        auto *console =
            root ? root->findChild<QObject *>("ext." + pluginId + ".console.model") : nullptr;
        QLineEdit *input = nullptr;
        for (auto *widget : QApplication::allWidgets())
            if (widget->objectName() == "ext." + pluginId + ".console.input")
                input = qobject_cast<QLineEdit *>(widget);
        checks["consoleFound"] = runs && console && input;
        if (!checks["consoleFound"].toBool()) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto lines = [console](const QString &channel) {
            QStringList result;
            QMetaObject::invokeMethod(console, "lines", Qt::DirectConnection,
                                      Q_RETURN_ARG(QStringList, result), Q_ARG(QString, channel));
            return result;
        };
        // Type a line and press Return, as a user does.
        const auto enter = [input](const QString &text) {
            input->setFocus();
            input->setText(text);
            QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(input, &press);
            QApplication::sendEvent(input, &release);
        };
        const auto prompt = [console]() { return console->property("prompt").toString(); };

        // REPL: one line, a multi-line definition, an error.
        QJsonObject repl;
        enter(
            "import graphlib, os; print('graphlib bytecode:', os.path.exists(graphlib.__cached__))");
        repl["noBytecodeWritten"] =
            waitFor([&] { return lines("repl").contains("graphlib bytecode: False"); }, 30000);
        enter("print(6 * 7)");
        repl["singleLine"] = waitFor([&] { return lines("repl").contains("42"); }, 10000);
        repl["echoed"] = lines("repl").contains(">>> print(6 * 7)");
        enter("def twice(x):");
        repl["promptAfterDef"] = prompt();
        enter("    return 2 * x");
        repl["promptInBody"] = prompt();
        enter("");
        repl["promptAfterBlank"] = prompt();
        enter("twice(50)");
        repl["multiLine"] = waitFor([&] { return lines("repl").contains("100"); }, 10000) &&
                            repl["promptAfterDef"] == "... " && repl["promptInBody"] == "... " &&
                            repl["promptAfterBlank"] == ">>> ";
        enter("1 / 0");
        repl["errorShown"] =
            waitFor([&] { return lines("repl").join('\n').contains("ZeroDivisionError"); }, 10000);
        enter("print('still here')");
        repl["survivesError"] =
            waitFor([&] { return lines("repl").contains("still here"); }, 10000);
        repl["lines"] = QJsonArray::fromStringList(lines("repl"));
        mReport["repl"] = repl;
        checks["replSingleLine"] = repl["singleLine"].toBool() && repl["echoed"].toBool();
        checks["replWritesNoBytecode"] = repl["noBytecodeWritten"].toBool();
        checks["replMultiLine"] = repl["multiLine"].toBool();
        checks["replError"] = repl["errorShown"].toBool() && repl["survivesError"].toBool();

        // Runs: each mode's print goes to its own channel and stdout.log; the traceback is
        // located in Output at the failing line.
        const auto scripts = QDir(
            QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir().filePath("scripts"));
        QDir().mkpath(scripts.path());
        const auto script = scripts.filePath("console_run.py");
        QFile::copy(
            QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS")).filePath("console_run.py"),
            script);
        const auto source = readText(script).split('\n');
        int failingLine = 0;
        for (int i = 0; i < source.size() && !failingLine; ++i)
            if (source[i].trimmed().startsWith("raise ValueError"))
                failingLine = i + 1;
        mReport["failingLine"] = failingLine;
        QJsonObject runsReport;
        for (const QString mode : {"interactive", "job", "isolated"}) {
            const auto locatedBefore = locatedOutput(script, failingLine).size();
            const auto folder = startRun(runs, script, mode);
            const bool finished = waitFor([runs] { return idle(runs); }, 60000);
            auto c = record(folder, mode, "failed", script);
            const auto channel = QFileInfo(folder).fileName();
            const auto printed = "console: " + mode;
            // A job's lines reach the console as queued calls from its thread, and can arrive
            // just after the run settles: wait for them (bounded) before checking them.
            waitFor(
                [&] {
                    return lines(channel).contains(printed) &&
                           locatedOutput(script, failingLine).size() > locatedBefore;
                },
                5000);
            const auto channelLines = lines(channel);
            c["finished"] = finished;
            c["channel"] = channel;
            c["channelLines"] = QJsonArray::fromStringList(channelLines);
            c["printInChannel"] = channelLines.contains(printed);
            c["printInLog"] = readText(folder + "/stdout.log").contains(printed);
            c["tracebackInChannel"] =
                channelLines.join('\n').contains("ValueError: console: failing on purpose");
            c["notInRepl"] = !lines("repl").contains(printed);
            c["noBytecodeWritten"] = channelLines.contains("graphlib bytecode: False");
            const auto located = locatedOutput(script, failingLine);
            c["located"] = QJsonArray::fromStringList(located);
            c["tracebackLocatedInOutput"] =
                located.size() > locatedBefore &&
                located.mid(locatedBefore).join('\n').contains("ValueError");
            runsReport[mode] = c;
            checks[mode + "RunChannelAndLocation"] = allTrue(c);
        }
        mReport["runs"] = runsReport;
        QStringList channels;
        QMetaObject::invokeMethod(console, "channels", Qt::DirectConnection,
                                  Q_RETURN_ARG(QStringList, channels));
        mReport["channels"] = QJsonArray::fromStringList(channels);
        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief Run a program; return its exit code (-1 if it did not run) and log it in report. */
    int
    runProgram(const QString &program, const QStringList &arguments, QJsonArray *log,
               const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment())
    {
        QProcess process;
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(program, arguments);
        const bool done = process.waitForFinished(120000);
        const int code =
            done && process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
        log->append(
            QJsonObject{{"command", QJsonArray::fromStringList(QStringList{program} + arguments)},
                        {"exit", code},
                        {"output", QString::fromUtf8(process.readAll())}});
        return code;
    }
    void driveEnvironments()
    {
        trustProjectScripts();
        QJsonObject checks;
        QJsonArray commands;
        auto *action = findAction();
        auto *root = action ? action->parent() : nullptr;
        auto *runs = root ? root->findChild<QObject *>("ext." + pluginId + ".runs") : nullptr;
        auto *console =
            root ? root->findChild<QObject *>("ext." + pluginId + ".console.model") : nullptr;
        auto *model =
            root ? root->findChild<QObject *>("ext." + pluginId + ".environments") : nullptr;
        auto *controller =
            root ? root->findChild<QObject *>("ext." + pluginId + ".environments.controller")
                 : nullptr;
        checks["environmentsFound"] = runs && console && model && controller;
        if (!checks["environmentsFound"].toBool()) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        // The status bar item (UI-4c): Python's version and the environment it starts or runs in,
        // first among the status bar's permanent widgets, before Engine. Widgets are laid out only
        // in a shown window.
        auto *main = qobject_cast<QMainWindow *>(mHost->ui()->mainWindow());
        if (main)
            main->show();
        auto *bar = main ? main->statusBar() : nullptr;
        const auto pythonItem = [bar] {
            return bar ? bar->findChild<QLabel *>("ext." + pluginId + ".python") : nullptr;
        };
        const auto readItem = [&pythonItem] {
            auto *label = pythonItem();
            return QJsonObject{{"text", label ? label->text() : QString()},
                               {"toolTip", label ? label->toolTip() : QString()}};
        };
        QJsonObject status;
        status["beforeStart"] = readItem();
        {
            QLabel *engine = nullptr;
            if (bar)
                for (auto *label : bar->findChildren<QLabel *>(Qt::FindDirectChildrenOnly))
                    if (label->text() == "Engine")
                        engine = label;
            status["engineFound"] = engine != nullptr;
            status["beforeEngine"] = waitFor(
                [&] {
                    auto *label = pythonItem();
                    return label && engine && label->isVisible() &&
                           label->mapTo(bar, QPoint()).x() < engine->x();
                },
                3000);
        }
        const auto itemSays = [](const QJsonValue &item, const QString &environment,
                                 const QString &tip) {
            return item["text"].toString() == "Python 3.13 · environment " + environment &&
                   item["toolTip"].toString().contains(tip);
        };
        checks["statusItemBeforeEngineBeforeStart"] =
            status["beforeEngine"].toBool() &&
            itemSays(status["beforeStart"], "default", "Python has not started");
        const auto call = [](QObject *object, const char *method, const QString &a = {},
                             const QString &b = {}) {
            bool ok = false;
            if (b.isNull())
                QMetaObject::invokeMethod(object, method, Qt::DirectConnection,
                                          Q_RETURN_ARG(bool, ok), Q_ARG(QString, a));
            else
                QMetaObject::invokeMethod(object, method, Qt::DirectConnection,
                                          Q_RETURN_ARG(bool, ok), Q_ARG(QString, a),
                                          Q_ARG(QString, b));
            return ok;
        };
        const auto text = [model](const char *method, const QString &name) {
            QString value;
            QMetaObject::invokeMethod(model, method, Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, value), Q_ARG(QString, name));
            return value;
        };
        const auto reasons = [model](const QString &name) {
            QStringList value;
            QMetaObject::invokeMethod(model, "reasons", Qt::DirectConnection,
                                      Q_RETURN_ARG(QStringList, value), Q_ARG(QString, name));
            return value;
        };
        const auto lines = [console](const QString &channel) {
            QStringList result;
            QMetaObject::invokeMethod(console, "lines", Qt::DirectConnection,
                                      Q_RETURN_ARG(QStringList, result), Q_ARG(QString, channel));
            return result;
        };
        const auto idleController = [controller] { return !controller->property("busy").toBool(); };
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto scripts = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto wheelMaker = QDir(scripts.filePath("../python")).filePath("dummy_wheels.py");
        const auto python = [&run](const QString &name) {
            return run.filePath("envs/" + name + "/bin/python3");
        };

        // Create: through the controller, in the run folder; Ready with a log and console lines.
        QJsonObject create;
        create["started"] = call(controller, "create", "alpha", run.filePath("envs/alpha"));
        create["finished"] =
            waitFor([&] { return idleController() && text("status", "alpha") == "Ready"; }, 120000);
        create["status"] = text("status", "alpha");
        create["channel"] = QJsonArray::fromStringList(lines("env:alpha"));
        const auto logs =
            QDir(run.filePath("envs/alpha/.swmmvis/logs")).entryList({"*-create.log"}, QDir::Files);
        create["logs"] = QJsonArray::fromStringList(logs);
        create["logged"] =
            !logs.isEmpty() &&
            readText(run.filePath("envs/alpha/.swmmvis/logs/" + logs.first())).contains("Created");
        create["consoleShowsIt"] = lines("env:alpha").join('\n').contains("Created");
        mReport["create"] = create;
        checks["createdReadyLoggedAndShown"] = create["finished"].toBool() &&
                                               create["logged"].toBool() &&
                                               create["consoleShowsIt"].toBool();

        // A package only alpha has, installed through the controller.
        const auto wheels = run.filePath("wheels");
        runProgram(python("alpha"), {"-I", "-B", wheelMaker, wheels, "demo_pkg", "1.0"}, &commands);
        call(controller, "install", "alpha",
             QDir(wheels).filePath("demo_pkg-1.0-py3-none-any.whl"));
        const bool installed = waitFor(idleController, 120000);
        checks["installedIntoAlpha"] =
            installed && QFileInfo::exists(run.filePath(
                             "envs/alpha/lib/python3.13/site-packages/demo_pkg/__init__.py"));

        // Default before first use: no restart needed; then the first run starts in alpha.
        call(model, "setDefaultEnvironment", "alpha");
        checks["noRestartBeforeFirstUse"] = !model->property("restartRequired").toBool();
        status["defaultBeforeStart"] = readItem();
        checks["statusItemFollowsTheDefault"] =
            itemSays(status["defaultBeforeStart"], "alpha", "Python has not started") &&
            status["defaultBeforeStart"].toObject()["toolTip"].toString().contains("alpha");
        const auto scriptDir = QDir(run.filePath("scripts"));
        QDir().mkpath(scriptDir.path());
        const auto probe = scriptDir.filePath("env_probe.py");
        QFile::copy(scripts.filePath("env_probe.py"), probe);
        const auto folder = startRun(runs, probe, "job");
        const bool probed = waitFor([runs] { return idle(runs); }, 120000);
        const auto runRecord = readJson(folder + "/run.json");
        const auto result = readJson(folder + "/outputs/env.json");
        QJsonObject activation{{"finished", probed}, {"run", runRecord}, {"probe", result}};
        activation["prefixIsAlpha"] = QFileInfo(result["prefix"].toString()).canonicalFilePath() ==
                                      QFileInfo(run.filePath("envs/alpha")).canonicalFilePath();
        activation["packageImported"] = result["demo_pkg"].toString() == "1.0";
        activation["poolWorked"] = result["pool"] == QJsonArray{1, 2};
        activation["recordNamesIt"] =
            runRecord["environment"].toObject()["name"].toString() == "alpha";
        activation["modelActive"] = model->property("activeEnvironment").toString() == "alpha";
        mReport["activation"] = activation;
        checks["firstUseStartsInTheDefault"] = allTrue(activation) && probed;
        status["running"] = readItem();
        checks["statusItemShowsWherePythonRuns"] =
            itemSays(status["running"], "alpha", "Python runs in the environment alpha") &&
            !status["running"].toObject()["toolTip"].toString().contains("has not started");

        // Beta: Ready, then a protected package forced in -> Incompatible with the reason.
        call(controller, "create", "beta", run.filePath("envs/beta"));
        const bool betaReady =
            waitFor([&] { return idleController() && text("status", "beta") == "Ready"; }, 120000);
        runProgram(python("beta"), {"-I", "-B", wheelMaker, wheels, "numpy", "1.0"}, &commands);
        auto bypass = QProcessEnvironment::systemEnvironment();
        bypass.insert("PIP_CONFIG_FILE", "/dev/null");
        runProgram(python("beta"),
                   {"-I", "-B", "-m", "pip", "install", "--no-index", "--disable-pip-version-check",
                    QDir(wheels).filePath("numpy-1.0-py3-none-any.whl")},
                   &commands, bypass);
        call(controller, "refresh", "beta");
        const bool incompatible = waitFor(
            [&] { return idleController() && text("status", "beta") == "Incompatible"; }, 60000);
        mReport["betaReasons"] = QJsonArray::fromStringList(reasons("beta"));
        checks["shadowedProtectedIsIncompatible"] =
            betaReady && incompatible && reasons("beta").join('\n').contains("numpy 1.0");

        // A new default after first use asks for a restart; going back clears it.
        call(model, "setDefaultEnvironment", "beta");
        QMessageBox *prompt = nullptr;
        waitFor(
            [&] {
                for (auto *widget : QApplication::topLevelWidgets())
                    if (auto *box = qobject_cast<QMessageBox *>(widget);
                        box && box->isVisible() &&
                        box->objectName() == "ext." + pluginId + ".restart")
                        prompt = box;
                return prompt != nullptr;
            },
            5000);
        QJsonObject restart{{"required", model->property("restartRequired").toBool()},
                            {"reason", model->property("restartReason").toString()},
                            {"prompted", prompt != nullptr},
                            {"promptText", prompt ? prompt->text() : QString()},
                            {"outputSaysSo", output().contains("restart")}};
        if (prompt)
            prompt->close();
        status["restartNeeded"] = readItem();
        call(model, "setDefaultEnvironment", "alpha");
        restart["clearedWhenBack"] = !model->property("restartRequired").toBool();
        mReport["restart"] = restart;
        checks["changeAfterFirstUseAsksForRestart"] = allTrue(restart);
        // Python still runs in alpha; the tooltip names the new choice until it is taken back.
        status["back"] = readItem();
        mReport["status"] = status;
        checks["statusItemNamesTheChoiceAfterRestart"] =
            itemSays(status["restartNeeded"], "alpha", "the environment beta") &&
            itemSays(status["back"], "alpha", "Python runs in the environment alpha") &&
            !status["back"].toObject()["toolTip"].toString().contains("beta");

        // pip follows SWMMVis's network: the proxy SWMMVis uses (a dead one here), and offline
        // means local files only. The offline switch is the user's: put it back afterwards.
        QJsonObject network;
        QSettings userSettings;
        const QString offlineKey("extensions/network/offline");
        const auto offlineBefore = userSettings.value(offlineKey);
        const auto proxyBefore = QNetworkProxy::applicationProxy();
        {
            const auto restoreNetwork = qScopeGuard([&] {
                QNetworkProxy::setApplicationProxy(proxyBefore);
                if (offlineBefore.isValid())
                    userSettings.setValue(offlineKey, offlineBefore);
                else
                    userSettings.remove(offlineKey);
            });
            QNetworkProxy::setApplicationProxy(
                QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 9));
            userSettings.setValue(offlineKey, false);
            // pip's connection errors name the proxy it connected through.
            const QString viaProxy("host='127.0.0.1', port=9");
            const auto linesSince = [&](qsizetype from) {
                return lines("env:alpha").mid(from).join('\n');
            };
            auto mark = lines("env:alpha").size();
            call(controller, "install", "alpha", "swmmvis-demo-index-only");
            network["onlineFinished"] = waitFor(idleController, 180000);
            const auto online = linesSince(mark);
            network["onlineLines"] = online;
            network["proxyPassed"] = online.contains("proxy http://127.0.0.1:9");
            network["pipUsedTheProxy"] = online.contains(viaProxy);
            // A package job can be canceled. The same install again (about 11 s of retries
            // through the dead proxy), stopped after a second: it ends early, pip never reaches
            // its last line, and the environment is checked again.
            QJsonObject cancel;
            mark = lines("env:alpha").size();
            QElapsedTimer clock;
            clock.start();
            call(controller, "install", "alpha", "swmmvis-demo-index-only");
            cancel["activity"] = controller->property("activity").toString();
            cancel["cancelable"] = controller->property("cancelable").toBool();
            waitFor([&clock] { return clock.elapsed() > 1000; }, 5000);
            bool accepted = false;
            QMetaObject::invokeMethod(controller, "cancel", Qt::DirectConnection,
                                      Q_RETURN_ARG(bool, accepted));
            cancel["accepted"] = accepted;
            cancel["finished"] = waitFor(idleController, 60000);
            cancel["milliseconds"] = clock.elapsed();
            // The check that follows a cancel is a job of its own.
            waitFor([&] { return linesSince(mark).contains("Status:"); }, 60000);
            waitFor(idleController, 60000);
            const auto canceled = linesSince(mark);
            cancel["lines"] = canceled;
            cancel["endedEarly"] =
                clock.elapsed() < 6000 && !canceled.contains("No matching distribution");
            cancel["saidSo"] = canceled.contains("Canceled");
            cancel["checkedAfterwards"] = canceled.contains("Status: Ready");
            cancel["activityCleared"] = controller->property("activity").toString().isEmpty();
            network["cancel"] = cancel;
            network["cancelStopsAPackageJob"] =
                cancel["activity"].toString() == "Installing into alpha…" &&
                cancel["cancelable"].toBool() && accepted && cancel["finished"].toBool() &&
                cancel["endedEarly"].toBool() && cancel["saidSo"].toBool() &&
                cancel["checkedAfterwards"].toBool() && cancel["activityCleared"].toBool();
            userSettings.setValue(offlineKey, true);
            mark = lines("env:alpha").size();
            call(controller, "install", "alpha", "swmmvis-demo-index-only");
            network["offlineFinished"] = waitFor(idleController, 120000);
            const auto offline = linesSince(mark);
            network["offlineLines"] = offline;
            network["offlineUsedNoIndex"] =
                offline.contains("--offline") && offline.contains("No matching distribution");
            network["offlineNeverTriedTheProxy"] = !offline.contains(viaProxy);
            runProgram(python("alpha"), {"-I", "-B", wheelMaker, wheels, "demo_local", "2.0"},
                       &commands);
            call(controller, "install", "alpha",
                 QDir(wheels).filePath("demo_local-2.0-py3-none-any.whl"));
            network["localFinished"] = waitFor(idleController, 120000);
            network["localWheelInstalledOffline"] = QFileInfo::exists(
                run.filePath("envs/alpha/lib/python3.13/site-packages/demo_local/__init__.py"));
        }
        network["offlineSwitchRestored"] = userSettings.value(offlineKey) == offlineBefore;
        mReport["network"] = network;
        checks["pipFollowsSwmmvisNetwork"] = allTrue(network);

        // The Preferences page shows the same model: read it inside the dialog, then cancel.
        QJsonObject page;
        QTimer::singleShot(1000, this, [&]() {
            auto *dialog = QApplication::activeModalWidget();
            page["dialog"] = dialog ? dialog->objectName() : QString();
            auto *table = dialog ? dialog->findChild<QAbstractItemView *>(
                                       "ext." + pluginId + ".preferences.environments")
                                 : nullptr;
            QJsonArray rows;
            QJsonObject tags; // name -> EnvironmentModel::TagsRole (Qt::UserRole + 1)
            for (int row = 0; table && row < table->model()->rowCount(); ++row) {
                QJsonArray cells;
                for (int column = 0; column < table->model()->columnCount(); ++column)
                    cells.append(table->model()->index(row, column).data().toString());
                rows.append(cells);
                tags[cells.first().toString()] = QJsonArray::fromStringList(
                    table->model()->index(row, 0).data(Qt::UserRole + 1).toStringList());
            }
            page["rows"] = rows;
            page["tags"] = tags;
            // The layout of the mockup's Preferences ▸ Python (UI-3, A7). The page is shown first,
            // as a hidden page of the dialog has no layout yet.
            for (auto *list :
                 dialog ? dialog->findChildren<QListWidget *>() : QList<QListWidget *>{})
                for (int row = 0; row < list->count(); ++row)
                    if (list->item(row)->text().endsWith("Python"))
                        list->setCurrentRow(row);
            for (auto *tree :
                 dialog ? dialog->findChildren<QTreeWidget *>() : QList<QTreeWidget *>{})
                for (QTreeWidgetItemIterator it(tree); *it; ++it)
                    if ((*it)->text(0).endsWith("Python"))
                        tree->setCurrentItem(*it);
            if (dialog)
                dialog->resize(880, 700); // the mockup's size
            QCoreApplication::processEvents();
            auto *pythonPage = table ? table->parentWidget() : nullptr;
            page["pageShown"] = pythonPage && pythonPage->isVisible();
            QJsonArray headers;
            for (int column = 0; table && column < table->model()->columnCount(); ++column)
                headers.append(table->model()->headerData(column, Qt::Horizontal).toString());
            page["headers"] = headers;
            const auto part = [dialog](const QString &suffix) {
                return dialog ? dialog->findChild<QWidget *>("ext." + pluginId + ".preferences." +
                                                             suffix)
                              : nullptr;
            };
            auto *heading = qobject_cast<QLabel *>(part("heading"));
            page["heading"] = heading ? heading->text() : QString();
            QList<QAbstractButton *> buttons;
            for (const auto *suffix : {"create", "clone", "check", "repair", "remove", "packages"})
                if (auto *button = qobject_cast<QAbstractButton *>(part(suffix)))
                    buttons.append(button);
            std::sort(buttons.begin(), buttons.end(),
                      [](auto *a, auto *b) { return a->x() < b->x(); });
            QJsonArray buttonTexts;
            for (auto *button : buttons)
                buttonTexts.append(button->text());
            page["buttons"] = buttonTexts;
            if (buttons.size() == 6 && table) {
                // Create, Clone | Check, Repair, Packages | Remove: the gap inside the middle group.
                const int gap = buttons[3]->x() - buttons[2]->geometry().right();
                page["splitByPurpose"] = buttons[2]->x() - buttons[1]->geometry().right() > gap;
                page["removeApart"] = buttons[5]->x() - buttons[4]->geometry().right() > gap;
                page["buttonsAboveTable"] = buttons[0]->mapTo(pythonPage, QPoint()).y() <
                                            table->mapTo(pythonPage, QPoint()).y();
                page["createIsPrimary"] = buttons[0]->property("chromePrimary").toBool();
                page["tableTakesSpareHeight"] = table->height() > pythonPage->height() / 3;
            }
            auto *choice = qobject_cast<QComboBox *>(part("default"));
            page["startChoices"] = QJsonArray{choice && choice->count() ? choice->itemText(0) : ""};
            QString startLabel;
            for (auto *label : dialog ? dialog->findChildren<QLabel *>() : QList<QLabel *>{})
                if (choice && label->buddy() == choice)
                    startLabel = label->text();
            page["startLabel"] = startLabel;
            auto *applied = qobject_cast<QLabel *>(part("default.note"));
            page["appliedNote"] = applied ? applied->text() : QString();
            auto *restart = part("restart");
            page["restartNoteShown"] = restart && pythonPage && restart->isVisibleTo(pythonPage);
            auto *format = qobject_cast<QCheckBox *>(part("format-on-save"));
            auto *lint = qobject_cast<QCheckBox *>(part("lint-on-save"));
            auto *editor = format ? format->parentWidget() : nullptr; // the Python editor page
            page["editorChecks"] =
                QJsonArray{format ? format->text() : "", lint ? lint->text() : ""};
            page["editorChecksOnTheirOwnPage"] =
                editor && format && lint && pythonPage && editor->isAncestorOf(format) &&
                editor->isAncestorOf(lint) && !pythonPage->isAncestorOf(editor) &&
                editor != pythonPage;
            bool editorListed = false;
            for (auto *list :
                 dialog ? dialog->findChildren<QListWidget *>() : QList<QListWidget *>{})
                for (int row = 0; row < list->count(); ++row)
                    editorListed |= list->item(row)->text().endsWith("Python editor");
            for (auto *tree :
                 dialog ? dialog->findChildren<QTreeWidget *>() : QList<QTreeWidget *>{})
                for (QTreeWidgetItemIterator it(tree); *it; ++it)
                    editorListed |= (*it)->text(0).endsWith("Python editor");
            page["editorPageListed"] = editorListed;
            auto *packagesNote = qobject_cast<QLabel *>(part("packages.note"));
            page["packagesNote"] = packagesNote ? packagesNote->text() : QString();
            auto *details = qobject_cast<QAbstractButton *>(part("packages.details"));
            page["packagesDetails"] = details ? details->text() : QString();
            // The progress line: hidden while nothing runs, the job's words while one does.
            auto *progress = part("progress");
            auto *progressText = qobject_cast<QLabel *>(part("progress.text"));
            auto *progressLog = qobject_cast<QAbstractButton *>(part("progress.log"));
            auto *progressCancel = qobject_cast<QAbstractButton *>(part("progress.cancel"));
            waitFor(idleController, 60000);
            QCoreApplication::processEvents();
            page["progressHiddenWhenIdle"] =
                progress && pythonPage && !progress->isVisibleTo(pythonPage);
            call(controller, "refresh", "alpha");
            QCoreApplication::processEvents();
            page["progressShownWhileRunning"] =
                progress && pythonPage && progress->isVisibleTo(pythonPage);
            page["progressText"] = progressText ? progressText->text() : QString();
            page["progressButtons"] = QJsonArray{progressLog ? progressLog->text() : "",
                                                 progressCancel ? progressCancel->text() : ""};
            page["progressCancelEnabled"] = progressCancel && progressCancel->isEnabled();
            waitFor(idleController, 60000);
            QCoreApplication::processEvents();
            page["progressHiddenAfterwards"] =
                progress && pythonPage && !progress->isVisibleTo(pythonPage);
            // Create…: the dialog's confirming button names the action. The folder's length
            // is said on Windows only, where a path stops at 260 characters.
            QJsonObject creating;
            auto *create = dialog ? dialog->findChild<QAbstractButton *>("ext." + pluginId +
                                                                         ".preferences.create")
                                  : nullptr;
            QTimer::singleShot(500, this, [&]() {
                auto *asking = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                creating["opened"] = asking && asking != dialog;
                if (!creating["opened"].toBool())
                    return;
                creating["title"] = asking->windowTitle();
                QStringList labels;
                for (auto *label : asking->findChildren<QLabel *>())
                    if (!label->isHidden() && !label->text().isEmpty())
                        labels << label->text();
                QStringList buttons;
                if (auto *box = asking->findChild<QDialogButtonBox *>())
                    for (auto *button : box->buttons())
                        buttons << button->text();
                creating["labels"] = QJsonArray::fromStringList(labels);
                creating["buttons"] = QJsonArray::fromStringList(buttons);
                asking->reject();
            });
            if (create)
                create->click();
            page["createDialog"] = creating;
            if (auto *box = qobject_cast<QDialog *>(dialog))
                box->reject();
        });
        if (auto *settingsAction =
                mHost->ui()->mainWindow()->findChild<QAction *>("actionSettings"))
            settingsAction->trigger();
        const auto rows = page["rows"].toArray();
        const auto rowText = [&rows](const QString &name) {
            for (const auto &row : rows)
                if (row.toArray().first().toString().startsWith(name))
                    return row.toArray();
            return QJsonArray{};
        };
        page["showsAlphaReady"] = rowText("alpha").contains("Ready");
        page["showsBetaIncompatible"] = rowText("beta").contains("Incompatible");
        page["showsBase"] = rows.size() == 3;
        mReport["preferencesPage"] = page;
        checks["preferencesPageShowsTheModel"] = page["showsAlphaReady"].toBool() &&
                                                 page["showsBetaIncompatible"].toBool() &&
                                                 page["showsBase"].toBool();
        // The mockup's layout (option A): columns, the base row, chips, buttons, notes.
        const auto active = model->property("activeEnvironment").toString();
        QJsonObject layout;
        layout["headers"] =
            page["headers"].toArray() == QJsonArray{"Name", "Status", "Reason", "Folder"};
        const auto baseRow = rows.isEmpty() ? QJsonArray{} : rows.first().toArray();
        layout["baseRow"] = baseRow.size() == 4 && baseRow[0].toString().startsWith("base") &&
                            baseRow[1].toString() == "Ready" &&
                            baseRow[2].toString() == "Shipped with SWMMVis";
        // Names are bare; what a row is, is in its chips.
        const auto tags = page["tags"].toObject();
        const auto tagged = [&tags](const QString &tag) {
            QStringList names;
            for (auto it = tags.begin(); it != tags.end(); ++it)
                if (it.value().toArray().contains(tag))
                    names << it.key();
            return names;
        };
        const auto chosen = model->property("defaultEnvironment").toString();
        layout["baseIsReadOnly"] = tagged("read-only") == QStringList{"base"};
        layout["activeMarked"] = !active.isEmpty() && tagged("running") == QStringList{active};
        layout["defaultMarked"] =
            tagged("default") == (tags.contains(chosen) ? QStringList{chosen} : QStringList{});
        layout["pageShown"] = page["pageShown"].toBool();
        layout["heading"] = page["heading"].toString() == "Python environments";
        layout["buttons"] =
            page["buttons"].toArray() ==
            QJsonArray{"Create…", "Clone…", "Check", "Repair", "Packages", "Remove…"};
        for (const auto *key : {"splitByPurpose", "removeApart", "buttonsAboveTable",
                                "createIsPrimary", "tableTakesSpareHeight"})
            layout[key] = page[key].toBool();
        layout["startLabel"] = page["startLabel"].toString() == "Start Python in";
        layout["defaultChoice"] = page["startChoices"].toArray().first().toString() == "default";
        layout["appliedNote"] =
            page["appliedNote"].toString() ==
            "Used unless a project's workspace picks its own. Applied by OK or Apply.";
        layout["restartNoteWhenStarted"] = page["restartNoteShown"].toBool() == !active.isEmpty();
        layout["editorPage"] =
            page["editorChecks"].toArray() == QJsonArray{"Format on save", "Lint on save"} &&
            page["editorChecksOnTheirOwnPage"].toBool() && page["editorPageListed"].toBool();
        layout["progressLine"] =
            page["progressHiddenWhenIdle"].toBool() && page["progressShownWhileRunning"].toBool() &&
            page["progressText"].toString() == "Checking alpha…" &&
            page["progressButtons"].toArray() == QJsonArray{"Show log", "Cancel"} &&
            page["progressCancelEnabled"].toBool() && page["progressHiddenAfterwards"].toBool();
        layout["packagesNote"] = page["packagesNote"].toString() ==
                                     "Packages come from the Python Package Index through pip." &&
                                 page["packagesDetails"].toString() == "Offline and proxy use…";
        // No length line here: the in-app tests run on macOS.
        const auto creating = page["createDialog"].toObject();
        layout["createDialog"] = creating["title"].toString() == "Create environment" &&
                                 creating["buttons"].toArray().contains("Create") &&
                                 !creating["buttons"].toArray().contains("OK") &&
                                 creating["labels"].toArray() == QJsonArray{"Name", "Folder"};
        page["layout"] = layout;
        mReport["preferencesPage"] = page;
        checks["preferencesPageMatchesTheMockup"] = allTrue(layout);

        // Remove beta: folder and registry entry go.
        call(controller, "remove", "beta");
        const bool removed = waitFor(idleController, 60000);
        QStringList names;
        QMetaObject::invokeMethod(model, "names", Qt::DirectConnection,
                                  Q_RETURN_ARG(QStringList, names));
        checks["removeDeletesFolderAndEntry"] =
            removed && !QFileInfo::exists(run.filePath("envs/beta")) && !names.contains("beta");

        mReport["commands"] = commands;
        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief Where a passing `workspaces` saves the plugin's settings for the reopen. */
    static QString settingsFile()
    {
        return QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT"))
            .dir()
            .filePath("settings-for-reopen.ini");
    }
    /** @brief Trust the project's workspace `<run>/scripts`, where the scenario puts scripts: its
     * scripts run only once trusted. */
    void trustProjectScripts()
    {
        const auto folder =
            QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir().filePath("scripts");
        auto *workspaces = pluginObject("workspaces");
        if (workspaces)
            QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, folder);
        mReport["projectScriptsTrusted"] = invoke<bool>(workspaces, "isTrusted", folder);
    }
    /** @brief The plugin's object named ext.<id>.<suffix>. */
    QObject *pluginObject(const QString &suffix) const
    {
        auto *action = findAction();
        auto *root = action ? action->parent() : nullptr;
        return root ? root->findChild<QObject *>("ext." + pluginId + "." + suffix) : nullptr;
    }
    /** @brief The plugin's widget named ext.<id>.<suffix>, of type T. */
    template <typename T> static T *pluginWidget(const QString &suffix)
    {
        for (auto *widget : QApplication::allWidgets())
            if (widget->objectName() == "ext." + pluginId + "." + suffix)
                if (auto *typed = qobject_cast<T *>(widget))
                    return typed;
        return nullptr;
    }
    /** @brief The Workspace dock's button for the run configuration whose name slug is given
     * (Run, or Attach / Detach); looked up each time, as a changed list rebuilds the rows. */
    static QAbstractButton *runRowButton(const QString &slug)
    {
        for (auto *widget : QApplication::allWidgets())
            if (widget->objectName() == "ext." + pluginId + ".workspace.runs." + slug + ".run" &&
                !widget->isHidden() && widget->parentWidget() &&
                !widget->parentWidget()->isHidden())
                return qobject_cast<QAbstractButton *>(widget);
        return nullptr;
    }
    /** @brief The Workspace dock's files: the view's filter model and the file system model. */
    static std::pair<QSortFilterProxyModel *, QFileSystemModel *> workspaceFiles(QTreeView *tree)
    {
        auto *visible = tree ? qobject_cast<QSortFilterProxyModel *>(tree->model()) : nullptr;
        return {visible,
                visible ? qobject_cast<QFileSystemModel *>(visible->sourceModel()) : nullptr};
    }
    /** @brief Call a plugin method by name; R{} when there is no such method. */
    template <typename R, typename... Arguments>
    static R invoke(QObject *object, const char *method, const Arguments &...arguments)
    {
        R value{};
        if (object)
            QMetaObject::invokeMethod(object, method, Qt::DirectConnection, qReturnArg(value),
                                      arguments...);
        return value;
    }
    static QString canonical(const QString &path) { return QFileInfo(path).canonicalFilePath(); }
    static void writeText(const QString &path, const QByteArray &text)
    {
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            file.write(text);
    }
    /** @brief The plugin's data in a saved project: sessions[*].extensions[<plugin id>]. */
    static QJsonObject projectData(const QString &path)
    {
        for (const auto &session : readJson(path)["sessions"].toArray()) {
            const auto data = session.toObject()["extensions"].toObject()[pluginId];
            if (data.isObject())
                return data.toObject();
        }
        return {};
    }

    void driveWorkspaces()
    {
        QJsonObject checks;
        QJsonArray commands;
        auto *runs = pluginObject("runs");
        auto *session = findSession(findAction());
        auto *environments = pluginObject("environments");
        auto *controller = pluginObject("environments.controller");
        auto *workspaces = pluginObject("workspaces");
        checks["workspacesFound"] = runs && session && environments && controller && workspaces;
        if (!checks["workspacesFound"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto scripts = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto folder = run.filePath("scripts");
        const auto probe = folder + "/probe.py";
        const auto sitePackages = run.filePath("envs/ws/lib/python3.13/site-packages");
        const auto idleController = [controller] { return !controller->property("busy").toBool(); };
        const auto status = [environments](const QString &name) {
            return invoke<QString>(environments, "status", name);
        };

        // The project's workspace is listed before its folder exists, and it is not trusted.
        QJsonObject listed;
        const auto folders = invoke<QStringList>(workspaces, "folders");
        listed["folders"] = QJsonArray::fromStringList(folders);
        listed["projectListed"] = folders.contains(folder);
        listed["kindProject"] = invoke<QString>(workspaces, "kind", folder) == "project";
        listed["notTrusted"] = !invoke<bool>(workspaces, "isTrusted", folder);
        bool userTrusted = false;
        for (const auto &listedFolder : folders)
            if (invoke<QString>(workspaces, "kind", listedFolder) == "user")
                userTrusted = invoke<bool>(workspaces, "isTrusted", listedFolder);
        listed["userWorkspaceTrusted"] = userTrusted;
        mReport["listed"] = listed;
        checks["projectWorkspaceListedUntrusted"] = allTrue(listed);

        // The workspace's files: a probe and a run configuration with arguments.
        QDir().mkpath(folder);
        QFile::copy(scripts.filePath("workspace_probe.py"), probe);
        writeText(folder + "/swmmvis-workspace.json",
                  QJsonDocument(
                      QJsonObject{{"name", "Weir scripts"},
                                  {"runs", QJsonArray{QJsonObject{
                                               {"name", "Probe with arguments"},
                                               {"script", "probe.py"},
                                               {"mode", "job"},
                                               {"arguments", QJsonArray{"--flag", "two words"}}}}}})
                      .toJson());
        QMetaObject::invokeMethod(workspaces, "refresh", Qt::DirectConnection);

        // Untrusted: the script is refused before Python starts, and nothing is written.
        QJsonObject refused;
        refused["returnedNoFolder"] = startRun(runs, probe, "job").isEmpty();
        refused["outputSaysWhy"] =
            output().contains("probe.py did not run") && output().contains("not trusted");
        refused["pythonNotStarted"] = session->property("state").toString() == "not-started";
        refused["noRunFolder"] = !QFileInfo::exists(folder + "/.swmmvis");
        mReport["untrustedRun"] = refused;
        checks["untrustedScriptRefusedBeforePythonStarts"] = allTrue(refused);

        // The environment the project will name: ws, in the run folder; a local wheel for Sync.
        QJsonObject binding;
        binding["created"] =
            invoke<bool>(controller, "create", QString("ws"), run.filePath("envs/ws"));
        binding["ready"] =
            waitFor([&] { return idleController() && status("ws") == "Ready"; }, 120000);
        const auto wheels = run.filePath("wheels");
        runProgram(
            run.filePath("envs/ws/bin/python3"),
            {"-I", "-B", scripts.filePath("../python/dummy_wheels.py"), wheels, "demo_pkg", "1.0"},
            &commands);
        writeText(folder + "/requirements.txt",
                  ("--no-index\n--find-links " + wheels + "\ndemo_pkg==1.0\n").toUtf8());
        binding["set"] = invoke<bool>(workspaces, "setEnvironment", folder, QString("ws"));
        binding["stored"] = invoke<QString>(workspaces, "environment", folder) == "ws";
        binding["effective"] = invoke<QString>(workspaces, "effectiveEnvironment", folder) == "ws";
        binding["defaultIsNotWs"] = environments->property("defaultEnvironment").toString() != "ws";
        mReport["binding"] = binding;
        checks["projectBoundToWs"] = allTrue(binding);

        // Sync is refused while the workspace is untrusted: pip would run its requirements.
        QJsonObject sync;
        sync["refused"] = !invoke<bool>(controller, "syncWorkspace", folder);
        sync["outputSaysWhy"] = output().contains("requirements were not installed");
        sync["noJob"] = idleController();
        sync["notInstalled"] = !QFileInfo::exists(sitePackages + "/demo_pkg");
        mReport["untrustedSync"] = sync;
        checks["syncRefusedWhileUntrusted"] = allTrue(sync);

        // The dock, on the project's workspace: tree, run configuration, environment, banner.
        auto *choice = pluginWidget<QComboBox>("workspace.choice");
        auto *banner = pluginWidget<QWidget>("workspace.trust");
        auto *trust = pluginWidget<QAbstractButton>("workspace.trust.button");
        auto *tree = pluginWidget<QTreeView>("workspace.files");
        auto *configurations = pluginWidget<QWidget>("workspace.runs");
        auto *environmentStatus = pluginWidget<QLabel>("workspace.environment.status");
        if (choice)
            choice->setCurrentIndex(choice->findData(folder));
        auto *runButton = runRowButton("probe-with-arguments");
        QJsonObject dock;
        dock["found"] =
            choice && banner && trust && tree && configurations && runButton && environmentStatus;
        const auto shown = workspaceFiles(tree);
        auto *visible = shown.first;
        auto *files = shown.second;
        const auto root = visible ? visible->mapToSource(tree->rootIndex()) : QModelIndex();
        dock["treeRoot"] = files ? files->filePath(root) : QString();
        dock["treeRootedAtWorkspace"] = files && files->filePath(root) == folder;
        dock["treeListsProbe"] =
            files && waitFor(
                         [&] {
                             return visible->mapFromSource(files->index(probe)).parent() ==
                                    tree->rootIndex();
                         },
                         5000);
        int rows = 0;
        if (configurations)
            for (auto *button : configurations->findChildren<QAbstractButton *>())
                rows += button->isHidden() ? 0 : 1;
        dock["listsRunConfiguration"] = rows == 1 && runButton;
        dock["environmentText"] = environmentStatus ? environmentStatus->text() : QString();
        dock["environmentShown"] = environmentStatus && environmentStatus->text().contains("ws") &&
                                   environmentStatus->text().contains("Ready");
        dock["bannerWhileUntrusted"] = banner && !banner->isHidden();
        if (trust)
            trust->click();
        dock["trustedByTheBanner"] = invoke<bool>(workspaces, "isTrusted", folder);
        dock["noBannerOnceTrusted"] = banner && banner->isHidden();
        mReport["dock"] = dock;
        checks["dockShowsTheWorkspace"] = allTrue(dock);

        // Sync is the accent button only while a check has found packages missing.
        QJsonObject accent;
        auto *checkButton = pluginWidget<QAbstractButton>("workspace.check");
        auto *syncButton = pluginWidget<QAbstractButton>("workspace.sync");
        const auto accented = [syncButton] {
            return syncButton->property("chromePrimary").toBool();
        };
        accent["found"] = checkButton && syncButton;
        if (accent["found"].toBool()) {
            accent["plainBeforeACheck"] = !accented();
            checkButton->click();
            accent["checkFindsPackagesMissing"] =
                waitFor([&] { return idleController() && status("ws") == "Needs sync"; }, 120000);
            accent["accentWhilePackagesAreMissing"] = waitFor(accented, 2000);
            accent["syncEnabled"] = syncButton->isEnabled();
        }

        // Trusted: Sync installs the requirements into ws.
        QJsonObject synced;
        synced["started"] = invoke<bool>(controller, "syncWorkspace", folder);
        synced["finished"] = waitFor(idleController, 120000);
        synced["installed"] = QFileInfo::exists(sitePackages + "/demo_pkg/__init__.py");
        synced["ready"] = status("ws") == "Ready";
        mReport["trustedSync"] = synced;
        checks["syncInstallsWhenTrusted"] = allTrue(synced);
        if (accent["found"].toBool())
            accent["plainOnceSynced"] = waitFor([&] { return !accented(); }, 2000);
        mReport["syncAccent"] = accent;
        checks["syncIsTheAccentOnlyWhenPackagesAreMissing"] = allTrue(accent);

        // The run configuration, from the dock: Python starts in ws; the arguments arrive.
        QJsonObject configured;
        if (auto *button = runRowButton("probe-with-arguments"))
            button->click();
        configured["finished"] = waitFor([runs] { return idle(runs); }, 120000);
        const auto runFolder = runs->property("folder").toString();
        const auto result = readJson(runFolder + "/outputs/probe.json");
        const auto record = readJson(runFolder + "/run.json");
        const auto argv = result["argv"].toArray();
        configured["probe"] = result;
        configured["inWorkspace"] = runFolder.startsWith(folder + "/.swmmvis/runs/");
        configured["status"] = record["status"].toString() == "succeeded";
        configured["prefixIsWs"] =
            canonical(result["prefix"].toString()) == canonical(run.filePath("envs/ws"));
        configured["argumentsArrived"] =
            argv.size() == 3 && argv[1] == "--flag" && argv[2] == "two words";
        configured["argumentsRecorded"] =
            record["arguments"].toArray() == QJsonArray{"--flag", "two words"};
        configured["syncedPackageImports"] = result["demo_pkg"].toString() == "1.0";
        configured["sessionInWs"] = session->property("environment").toString() == "ws";
        mReport["runConfiguration"] = configured;
        checks["runConfigurationRunsInTheBoundEnvironment"] = allTrue(configured);

        // A script in a sub-folder records its run in the workspace's runs folder (A8).
        QJsonObject nested;
        QDir().mkpath(folder + "/sub");
        QFile::copy(scripts.filePath("workspace_probe.py"), folder + "/sub/probe.py");
        const auto nestedFolder = startRun(runs, folder + "/sub/probe.py", "job");
        nested["folder"] = nestedFolder;
        nested["finished"] =
            !nestedFolder.isEmpty() && waitFor([runs] { return idle(runs); }, 120000);
        nested["inWorkspaceRuns"] = nestedFolder.startsWith(folder + "/.swmmvis/runs/");
        nested["notBesideTheScript"] = !QFileInfo::exists(folder + "/sub/.swmmvis");
        mReport["nestedScript"] = nested;
        checks["nestedScriptRecordsInItsWorkspace"] = allTrue(nested);

        // The base cannot be bound. An added folder bound to `default` runs isolated there (made
        // on that first use); the session stays in ws.
        const auto added = run.filePath("added");
        QDir().mkpath(added);
        QFile::copy(scripts.filePath("workspace_probe.py"), added + "/probe.py");
        QJsonObject isolated;
        isolated["added"] = invoke<bool>(workspaces, "addFolder", added);
        isolated["kindAdded"] = invoke<QString>(workspaces, "kind", added) == "added";
        isolated["baseRefused"] =
            !invoke<bool>(workspaces, "setEnvironment", added, QString("base"));
        isolated["bound"] = invoke<bool>(workspaces, "setEnvironment", added, QString("default"));
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, added);
        const auto isolatedFolder = startRun(runs, added + "/probe.py", "isolated");
        isolated["finished"] =
            !isolatedFolder.isEmpty() && waitFor([runs] { return idle(runs); }, 120000);
        const auto isolatedResult = readJson(isolatedFolder + "/outputs/probe.json");
        isolated["probe"] = isolatedResult;
        isolated["prefixIsDefault"] =
            !isolatedResult.isEmpty() && canonical(isolatedResult["prefix"].toString()) ==
                                             canonical(run.filePath("envs/default"));
        isolated["recordNamesDefault"] =
            readJson(isolatedFolder + "/run.json")["environment"].toObject()["name"] == "default";
        isolated["sessionStillWs"] = session->property("environment").toString() == "ws";
        mReport["isolatedInAddedFolder"] = isolated;
        checks["isolatedRunUsesTheWorkspaceEnvironment"] = allTrue(isolated);

        // Save: the project file carries the binding, and not the trust.
        QJsonObject saved;
        auto *save = mHost->ui()->mainWindow()->findChild<QAction *>("actionSave");
        saved["actionFound"] = save != nullptr;
        const auto projectFile = run.filePath("weir_model.oswp");
        if (save)
            save->trigger();
        saved["written"] = waitFor([&] { return QFileInfo::exists(projectFile); }, 10000);
        const auto data = projectData(projectFile);
        saved["data"] = data;
        saved["binding"] = data == QJsonObject{{"folder", "scripts"}, {"environment", "ws"}};
        mReport["saved"] = saved;
        checks["projectSavedWithBindingNotTrust"] = allTrue(saved);

        mReport["commands"] = commands;
        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    void driveWorkspacesReopen()
    {
        QJsonObject checks;
        auto *runs = pluginObject("runs");
        auto *session = findSession(findAction());
        auto *environments = pluginObject("environments");
        auto *workspaces = pluginObject("workspaces");
        checks["settingsCarriedOver"] = mSettingsCarried;
        checks["workspacesFound"] = runs && session && environments && workspaces;
        if (!checks["workspacesFound"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto folder = run.filePath("scripts");
        const auto added = run.filePath("added");

        QJsonObject returned;
        returned["folders"] =
            QJsonArray::fromStringList(invoke<QStringList>(workspaces, "folders"));
        returned["projectWorkspace"] = invoke<QString>(workspaces, "kind", folder) == "project";
        returned["binding"] = invoke<QString>(workspaces, "environment", folder) == "ws";
        returned["trust"] = invoke<bool>(workspaces, "isTrusted", folder);
        returned["addedFolder"] = invoke<QString>(workspaces, "kind", added) == "added" &&
                                  invoke<QString>(workspaces, "environment", added) == "default";
        returned["pythonNotStartedAtOpen"] = session->property("state").toString() == "not-started";
        auto *banner = pluginWidget<QWidget>("workspace.trust");
        auto *choice = pluginWidget<QComboBox>("workspace.choice");
        if (choice)
            choice->setCurrentIndex(choice->findData(folder));
        returned["noBanner"] = banner && banner->isHidden();
        mReport["returned"] = returned;
        checks["workspaceBindingAndTrustReturn"] = allTrue(returned);

        // Python starts in ws because the project names it; the default is not ws.
        QJsonObject started;
        const auto runFolder = startRun(runs, folder + "/probe.py", "job");
        started["finished"] =
            !runFolder.isEmpty() && waitFor([runs] { return idle(runs); }, 120000);
        const auto result = readJson(runFolder + "/outputs/probe.json");
        started["probe"] = result;
        started["status"] = readJson(runFolder + "/run.json")["status"].toString() == "succeeded";
        started["prefixIsWs"] =
            canonical(result["prefix"].toString()) == canonical(run.filePath("envs/ws"));
        started["sessionInWs"] = session->property("environment").toString() == "ws";
        started["defaultIsNotWs"] = environments->property("defaultEnvironment").toString() != "ws";
        mReport["started"] = started;
        checks["pythonStartsInTheProjectEnvironment"] = allTrue(started);

        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief The editor's text widget showing path, if one is open. */
    static QPlainTextEdit *editorText(const QString &path)
    {
        for (auto *widget : QApplication::allWidgets())
            if (widget->objectName() == "ext." + pluginId + ".editor.text" &&
                widget->property("path").toString() == path)
                return qobject_cast<QPlainTextEdit *>(widget);
        return nullptr;
    }
    /** @brief Trigger the editor action ext.<id>.editor.<name> of the view holding text. */
    static bool triggerEditor(QPlainTextEdit *text, const QString &name)
    {
        QWidget *view = text;
        while (view && view->objectName() != "ext." + pluginId + ".editor.view")
            view = view->parentWidget();
        auto *action =
            view ? view->findChild<QAction *>("ext." + pluginId + ".editor." + name) : nullptr;
        if (action)
            action->trigger();
        return action != nullptr;
    }
    /** @brief Put the cursor of text at the start of the first line equal to line. @return Its
     * one-based number, or 0. */
    static int moveTo(QPlainTextEdit *text, const QString &line)
    {
        for (auto block = text->document()->begin(); block.isValid(); block = block.next())
            if (block.text() == line) {
                QTextCursor cursor(block);
                text->setTextCursor(cursor);
                return block.blockNumber() + 1;
            }
        return 0;
    }

    void driveEditor()
    {
        QJsonObject checks;
        auto *runs = pluginObject("runs");
        auto *console = pluginObject("console.model");
        auto *workspaces = pluginObject("workspaces");
        auto *editor = pluginObject("editor");
        auto *documents = pluginObject("documents");
        auto *environments = pluginObject("environments");
        auto *controller = pluginObject("environments.controller");
        checks["editorFound"] =
            runs && console && workspaces && editor && documents && environments && controller;
        if (!checks["editorFound"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto folder = run.filePath("scripts");
        const auto path = folder + "/cells.py";
        const auto lines = [console](const QString &channel) {
            return invoke<QStringList>(console, "lines", channel);
        };
        const auto lastRun = [runs]() { return runs->property("folder").toString(); };
        const auto settle = [runs]() { return waitFor([runs] { return idle(runs); }, 120000); };
        QDir().mkpath(folder);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, folder);
        writeText(path, "x=( 1,2 )\nimport os\n\n# %%\nshared = 41\nprint(\"selection ran\")\n\n"
                        "# %%\nfrom swmmvis import current_run\n"
                        "(current_run().outputs / \"cell.txt\").write_text(str(shared + 1))\n\n"
                        "# %%\nraise ValueError(\"cell three failed\")\n");

        // Open, type, save: ruff formats the file and its lint reaches the document.
        QJsonObject saved;
        saved["opened"] = invoke<bool>(editor, "open", path, 0);
        auto *text = editorText(path);
        saved["view"] = text != nullptr;
        if (!text) {
            mReport["save"] = saved;
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        text->moveCursor(QTextCursor::End);
        text->insertPlainText("print( \"typed\" )\n");
        saved["dirtyAfterTyping"] = invoke<bool>(documents, "isDirty", path);
        saved["saveAction"] = triggerEditor(text, "save");
        const auto onDisk = readText(path);
        saved["onDisk"] = onDisk;
        saved["formatted"] =
            onDisk.startsWith("x = (1, 2)\n") && onDisk.contains("print(\"typed\")\n");
        saved["bufferMatchesDisk"] = text->toPlainText() == onDisk;
        saved["cleanAfterSave"] = !invoke<bool>(documents, "isDirty", path);
        const auto diagnostics = invoke<QVariantList>(documents, "diagnostics", path);
        saved["diagnostics"] = QJsonArray::fromVariantList(diagnostics);
        bool unusedImport = false;
        for (const auto &value : diagnostics) {
            const auto diagnostic = value.toMap();
            unusedImport =
                unusedImport || (diagnostic["code"] == "F401" && diagnostic["line"].toInt() == 2);
        }
        saved["unusedImportAtLine2"] = unusedImport;
        saved["problemsChannel"] = lines("problems").join('\n').contains("F401");
        mReport["save"] = saved;
        checks["saveFormatsAndLints"] = allTrue(saved);

        // Run Cell: the cell around the cursor, in the console's namespace (cells share it).
        QJsonObject cells;
        const int first = moveTo(text, "shared = 41");
        triggerEditor(text, "run-cell");
        cells["firstFinished"] = settle();
        const auto firstFolder = lastRun();
        cells["firstCellRecord"] = readJson(firstFolder + "/run.json")["cell"].toObject();
        cells["firstCellLine"] =
            readJson(firstFolder + "/run.json")["cell"].toObject()["firstLine"].toInt() == first;
        moveTo(text, "from swmmvis import current_run");
        triggerEditor(text, "run-cell");
        cells["secondFinished"] = settle();
        const auto secondFolder = lastRun();
        cells["secondCell"] = readText(secondFolder + "/outputs/cell.txt");
        cells["sharedNamespace"] = readText(secondFolder + "/outputs/cell.txt") == "42";
        cells["codeKept"] = QFileInfo::exists(secondFolder + "/cell.py");
        cells["inWorkspaceRuns"] = secondFolder.startsWith(folder + "/.swmmvis/runs/");
        // A failing cell is located at the file's line.
        const int raiseLine = moveTo(text, "raise ValueError(\"cell three failed\")");
        triggerEditor(text, "run-cell");
        cells["thirdFinished"] = settle();
        cells["thirdFailed"] = readJson(lastRun() + "/run.json")["status"] == "failed";
        cells["located"] = QJsonArray::fromStringList(locatedOutput(path, raiseLine));
        cells["tracebackAtFileLine"] = !locatedOutput(path, raiseLine).isEmpty();
        // Run Selection: only the selected line.
        const int selected = moveTo(text, "print(\"selection ran\")");
        auto cursor = text->textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        text->setTextCursor(cursor);
        triggerEditor(text, "run-selection");
        cells["selectionFinished"] = settle();
        const auto selectionFolder = lastRun();
        cells["selectionLog"] = readText(selectionFolder + "/stdout.log");
        cells["selectionOnly"] = readText(selectionFolder + "/stdout.log") == "selection ran\n";
        cells["selectionLine"] =
            readJson(selectionFolder + "/run.json")["cell"].toObject()["firstLine"].toInt() ==
            selected;
        mReport["cells"] = cells;
        checks["cellsAndSelectionRunTheirLines"] = allTrue(cells);

        // Comment toggle and go to line.
        QJsonObject editing;
        moveTo(text, "x = (1, 2)");
        triggerEditor(text, "comment");
        editing["commented"] = text->textCursor().block().text() == "# x = (1, 2)";
        triggerEditor(text, "comment");
        editing["uncommented"] = text->textCursor().block().text() == "x = (1, 2)";
        invoke<bool>(editor, "open", path, 5);
        editing["wentToLine5"] = text->textCursor().blockNumber() == 4;
        mReport["editing"] = editing;
        checks["commentToggleAndGoToLine"] = allTrue(editing);

        // A file of an untrusted folder does not run.
        QJsonObject untrusted;
        const auto stranger = run.filePath("untrusted");
        QDir().mkpath(stranger);
        writeText(stranger + "/u.py", "# %%\nprint(\"should not run\")\n");
        invoke<bool>(workspaces, "addFolder", stranger);
        invoke<bool>(editor, "open", stranger + "/u.py", 2);
        auto *strangerText = editorText(stranger + "/u.py");
        untrusted["opened"] = strangerText != nullptr;
        const auto before = lastRun();
        if (strangerText)
            triggerEditor(strangerText, "run-cell");
        settle();
        untrusted["noRun"] = lastRun() == before && !QFileInfo::exists(stranger + "/.swmmvis");
        untrusted["outputSaysWhy"] = output().contains("u.py did not run");
        mReport["untrusted"] = untrusted;
        checks["untrustedFileDoesNotRun"] = allTrue(untrusted);

        // A workspace naming another environment than Python's: the mismatch box, then Cancel.
        QJsonObject mismatch;
        const auto other = run.filePath("other");
        QDir().mkpath(other);
        writeText(other + "/o.py", "print(\"other\")\n");
        invoke<bool>(controller, "create", QString("other"), run.filePath("envs/other"));
        mismatch["created"] = waitFor(
            [&] {
                return !controller->property("busy").toBool() &&
                       invoke<QString>(environments, "status", QString("other")) == "Ready";
            },
            120000);
        invoke<bool>(workspaces, "addFolder", other);
        invoke<bool>(workspaces, "setEnvironment", other, QString("other"));
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, other);
        invoke<bool>(editor, "open", other + "/o.py", 1);
        auto *otherText = editorText(other + "/o.py");
        QJsonObject box;
        QTimer::singleShot(500, this, [&box]() {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            box["objectName"] = dialog ? dialog->objectName() : QString();
            box["text"] = dialog ? dialog->text() : QString();
            QJsonArray buttons;
            for (auto *button : dialog ? dialog->buttons() : QList<QAbstractButton *>())
                buttons.append(button->text());
            box["buttons"] = buttons;
            if (dialog)
                dialog->reject();
        });
        const auto beforeMismatch = lastRun();
        if (otherText)
            triggerEditor(otherText, "run");
        settle();
        mismatch["box"] = box;
        mismatch["shown"] = box["objectName"] == "ext." + pluginId + ".editor.mismatch";
        mismatch["namesBoth"] = box["text"].toString().contains("other") &&
                                box["text"].toString().contains(
                                    findSession(findAction())->property("environment").toString());
        mismatch["offersIsolated"] = box["buttons"].toArray().contains("Run Isolated");
        mismatch["cancelRunsNothing"] = lastRun() == beforeMismatch;
        mReport["mismatch"] = mismatch;
        checks["mismatchOffered"] = allTrue(mismatch);

        // Theme: the opposite palette on the main window changes the keyword color and the text's.
        QJsonObject theme;
        auto *window = mHost->ui()->mainWindow();
        const auto keyword = [text]() { return text->property("keywordColor").value<QColor>(); };
        const auto initial = keyword();
        const auto oldPalette = window->palette();
        const bool wasDark = oldPalette.color(QPalette::Base).lightness() <
                             oldPalette.color(QPalette::Text).lightness();
        const QColor back = wasDark ? QColor(250, 250, 250) : QColor(30, 30, 30);
        const QColor fore = wasDark ? QColor(20, 20, 20) : QColor(220, 220, 220);
        QPalette opposite(back);
        for (const auto role : {QPalette::Base, QPalette::Window})
            opposite.setColor(role, back);
        for (const auto role : {QPalette::Text, QPalette::WindowText})
            opposite.setColor(role, fore);
        window->setPalette(opposite);
        waitFor([&] { return keyword() != initial; }, 3000);
        theme["startedIn"] = wasDark ? "dark" : "light";
        theme["before"] = initial.name();
        theme["after"] = keyword().name();
        theme["keywordColorChanged"] = keyword().isValid() && keyword() != initial;
        const int importLine = moveTo(text, "import os");
        bool applied = false;
        const auto block = text->document()->findBlockByNumber(importLine - 1);
        for (const auto &range : block.layout()->formats())
            applied =
                applied || (range.start == 0 && range.format.foreground().color() == keyword());
        theme["textUsesIt"] = applied;
        window->setPalette(oldPalette);
        mReport["theme"] = theme;
        checks["themeSwitchFollowed"] = allTrue(theme);

        // Cursor at line 5, column 3; Save writes the editor into the project.
        QJsonObject project;
        auto place = text->textCursor();
        place.setPosition(text->document()->findBlockByNumber(4).position() + 2);
        text->setTextCursor(place);
        auto *save = window->findChild<QAction *>("actionSave");
        if (save)
            save->trigger();
        const auto projectFile = run.filePath("weir_model.oswp");
        waitFor([&] { return QFileInfo::exists(projectFile); }, 10000);
        QJsonObject state;
        for (const auto &sessionValue : readJson(projectFile)["sessions"].toArray())
            for (const auto &view : sessionValue.toObject()["views"].toArray())
                if (view.toObject()["state"].toObject()["path"] == path)
                    state = view.toObject()["state"].toObject();
        project["state"] = state;
        project["savedWithTheProject"] = state["line"].toInt() == 5 && state["column"].toInt() == 3;
        mReport["project"] = project;
        checks["editorSavedInTheProject"] = allTrue(project);

        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    void driveEditorReopen()
    {
        QJsonObject checks;
        auto *documents = pluginObject("documents");
        checks["settingsCarriedOver"] = mSettingsCarried;
        const auto path = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT"))
                              .dir()
                              .filePath("scripts/cells.py");
        auto *text = editorText(path);
        QJsonObject returned;
        returned["view"] = text != nullptr;
        returned["line"] = text ? text->textCursor().blockNumber() + 1 : 0;
        returned["column"] = text ? text->textCursor().positionInBlock() + 1 : 0;
        returned["cursorReturned"] = returned["line"] == 5 && returned["column"] == 3;
        returned["textIsTheFile"] = text && text->toPlainText() == readText(path);
        returned["clean"] = documents && !invoke<bool>(documents, "isDirty", path);
        mReport["returned"] = returned;
        checks["editorReturnsWithItsCursor"] = allTrue(returned);
        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief Press and release a key on widget, as typing it would. */
    static void typeKey(QWidget *widget, int key, const QString &text,
                        Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        QKeyEvent press(QEvent::KeyPress, key, modifiers, text);
        QCoreApplication::sendEvent(widget, &press);
        QKeyEvent release(QEvent::KeyRelease, key, modifiers, text);
        QCoreApplication::sendEvent(widget, &release);
    }
    /** @brief Move the cursor of text to the end, on a new line holding line (without its last
     * character, which is typed). */
    static void typeLine(QPlainTextEdit *text, const QString &line)
    {
        text->moveCursor(QTextCursor::End);
        if (!text->textCursor().block().text().isEmpty())
            text->insertPlainText("\n");
        text->insertPlainText(line.chopped(1));
        typeKey(text,
                line.back() == '.'   ? Qt::Key_Period
                : line.back() == '(' ? Qt::Key_ParenLeft
                                     : Qt::Key_A,
                QString(line.back()));
    }
    /** @brief The completions the next reply shows; empty after the timeout. */
    static QStringList nextCompletions(QPlainTextEdit *text, const std::function<void()> &ask,
                                       int milliseconds, bool *replied)
    {
        const int before = text->property("completionReplies").toInt();
        ask();
        *replied = waitFor([&] { return text->property("completionReplies").toInt() > before; },
                           milliseconds);
        return text->property("completions").toStringList();
    }

    void driveLanguage()
    {
        QJsonObject checks;
        QJsonArray commands;
        auto *workspaces = pluginObject("workspaces");
        auto *editor = pluginObject("editor");
        auto *language = pluginObject("language");
        auto *environments = pluginObject("environments");
        auto *controller = pluginObject("environments.controller");
        checks["languageFound"] = workspaces && editor && language && environments && controller;
        if (!checks["languageFound"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto scripts = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto idleController = [controller]() {
            return !controller->property("busy").toBool();
        };
        const auto status = [environments](const QString &name) {
            return invoke<QString>(environments, "status", name);
        };

        // Environments: alpha with demo_pkg, beta without; a trusted folder bound to each.
        QJsonObject setup;
        for (const auto &name : {QString("alpha"), QString("beta")}) {
            invoke<bool>(controller, "create", name, run.filePath("envs/" + name));
            setup[name] =
                waitFor([&] { return idleController() && status(name) == "Ready"; }, 120000);
        }
        const auto wheels = run.filePath("wheels");
        runProgram(
            run.filePath("envs/alpha/bin/python3"),
            {"-I", "-B", scripts.filePath("../python/dummy_wheels.py"), wheels, "demo_pkg", "1.0"},
            &commands);
        invoke<bool>(controller, "install", QString("alpha"),
                     QDir(wheels).filePath("demo_pkg-1.0-py3-none-any.whl"));
        waitFor(idleController, 120000);
        setup["demoInAlphaOnly"] =
            QFileInfo::exists(run.filePath("envs/alpha/lib/python3.13/site-packages/demo_pkg")) &&
            !QFileInfo::exists(run.filePath("envs/beta/lib/python3.13/site-packages/demo_pkg"));
        const auto wa = run.filePath("wa"), wb = run.filePath("wb"), wu = run.filePath("wu");
        for (const auto &folder : {wa, wb, wu}) {
            QDir().mkpath(folder);
            invoke<bool>(workspaces, "addFolder", folder);
        }
        setup["boundAlpha"] = invoke<bool>(workspaces, "setEnvironment", wa, QString("alpha"));
        setup["boundBeta"] = invoke<bool>(workspaces, "setEnvironment", wb, QString("beta"));
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, wa);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, wb);
        mReport["setup"] = setup;
        checks["environmentsAndFolders"] = allTrue(setup);

        // Completion after "openswmm.engine." offers Solver in both workspaces.
        QJsonObject solver;
        const QByteArray source = "import openswmm.engine\n\nsolver = openswmm.engine.Solver\n";
        writeText(wa + "/a.py", source);
        writeText(wb + "/b.py", source);
        QHash<QString, QPlainTextEdit *> texts;
        for (const auto &path : {wa + "/a.py", wb + "/b.py"}) {
            invoke<bool>(editor, "open", path, 0);
            auto *text = editorText(path);
            texts[path] = text;
            if (!text)
                continue;
            bool replied = false;
            const auto items = nextCompletions(
                text, [text] { typeLine(text, "openswmm.engine."); }, 90000, &replied);
            const auto key = QFileInfo(path).fileName();
            solver[key + ".replied"] = replied;
            solver[key + ".offersSolver"] = items.contains("Solver");
            solver[key + ".count"] = int(items.size());
            // Leave the line complete for later requests.
            text->insertPlainText("Solver\n");
        }
        solver["views"] = texts.size() == 2 && !texts.values().contains(nullptr);
        mReport["solver"] = solver;
        checks["solverCompletesEverywhere"] = allTrue(solver);

        // A package installed only in alpha completes only there.
        QJsonObject only;
        for (const auto &path : {wa + "/a.py", wb + "/b.py"}) {
            auto *text = texts.value(path);
            if (!text)
                continue;
            text->moveCursor(QTextCursor::End);
            text->insertPlainText("import demo_");
            bool replied = false;
            const auto items =
                nextCompletions(text, [text] { triggerEditor(text, "complete"); }, 60000, &replied);
            const auto key = QFileInfo(path).fileName();
            only[key + ".replied"] = replied;
            only[key + ".items"] = QJsonArray::fromStringList(items);
            only[key + (path.startsWith(wa) ? ".offersDemo" : ".noDemo")] =
                path.startsWith(wa) ? items.contains("demo_pkg") : !items.contains("demo_pkg");
            text->insertPlainText("x\n");
        }
        mReport["installedOnly"] = only;
        checks["packageCompletesOnlyWhereInstalled"] = allTrue(only);

        // Hover and Go to Definition on Solver (line 3 of a.py).
        QJsonObject definition;
        auto *a = texts.value(wa + "/a.py");
        if (a) {
            QTextCursor cursor(a->document()->findBlockByNumber(2));
            cursor.setPosition(cursor.position() + int(cursor.block().text().indexOf("Solver")) +
                               2);
            a->setTextCursor(cursor);
            a->ensureCursorVisible();
            const auto at = a->cursorRect(cursor).center();
            QHelpEvent hover(QEvent::ToolTip, at, a->viewport()->mapToGlobal(at));
            QCoreApplication::sendEvent(a->viewport(), &hover);
            definition["hoverShown"] = waitFor(
                [] { return QToolTip::isVisible() && QToolTip::text().contains("Solver"); }, 60000);
            QTextDocument shown;
            shown.setHtml(QToolTip::text());
            definition["hover"] = shown.toPlainText().left(600);
            QToolTip::hideText();
            triggerEditor(a, "go-to-definition");
            QPlainTextEdit *target = nullptr;
            definition["opened"] = waitFor(
                [&] {
                    for (auto *widget : QApplication::allWidgets())
                        if (widget->objectName() == "ext." + pluginId + ".editor.text" &&
                            widget->property("path").toString().endsWith(
                                "openswmm/engine/_solver.pyi"))
                            target = qobject_cast<QPlainTextEdit *>(widget);
                    return target != nullptr;
                },
                60000);
            if (target) {
                definition["line"] = target->textCursor().blockNumber() + 1;
                definition["atClassSolver"] =
                    target->textCursor().block().text().startsWith("class Solver");
                definition["readOnly"] = target->isReadOnly();
            }
        }
        mReport["definition"] = definition;
        checks["hoverAndDefinition"] = allTrue(definition) && definition["opened"].toBool();

        // Signature help after "Solver(".
        QJsonObject signature;
        if (a) {
            invoke<bool>(editor, "open", wa + "/a.py", 0);
            QToolTip::hideText();
            typeLine(a, "openswmm.engine.Solver(");
            signature["shown"] = waitFor(
                [] { return QToolTip::isVisible() && QToolTip::text().contains("("); }, 60000);
            signature["text"] = QToolTip::text().left(400);
            QToolTip::hideText();
            a->insertPlainText(")\n");
        }
        mReport["signature"] = signature;
        checks["signatureHelp"] = allTrue(signature) && signature["shown"].toBool();

        // Rename a function and its use.
        QJsonObject renamed;
        const auto renamePath = wa + "/r.py";
        writeText(renamePath, "def area(x):\n    return x\n\n\nprint(area(2))\n");
        invoke<bool>(editor, "open", renamePath, 0);
        renamed["started"] = invoke<bool>(editor, "rename", renamePath, 1, 6, QString("surface"));
        renamed["applied"] = waitFor(
            [&] {
                return invoke<QString>(pluginObject("documents"), "text", renamePath)
                           .count("surface") == 2;
            },
            60000);
        renamed["text"] = invoke<QString>(pluginObject("documents"), "text", renamePath);
        renamed["noArea"] = !renamed["text"].toString().contains("area");
        mReport["rename"] = renamed;
        checks["renameRenamesUses"] = allTrue(renamed);

        // Organize Imports sorts the imports.
        QJsonObject organized;
        const auto importsPath = wa + "/o.py";
        writeText(importsPath, "import sys\nimport os\n\nprint(os, sys)\n");
        invoke<bool>(editor, "open", importsPath, 0);
        if (auto *text = editorText(importsPath)) {
            organized["action"] = triggerEditor(text, "organize-imports");
            organized["text"] = text->toPlainText();
            organized["sorted"] = text->toPlainText().startsWith("import os\nimport sys\n");
        }
        mReport["organize"] = organized;
        checks["organizeImportsSorts"] = allTrue(organized) && organized["sorted"].toBool();

        // An untrusted folder: no completion and no server.
        QJsonObject untrusted;
        writeText(wu + "/u.py", "import openswmm.engine\n");
        invoke<bool>(editor, "open", wu + "/u.py", 0);
        if (auto *text = editorText(wu + "/u.py")) {
            bool replied = false;
            const auto items = nextCompletions(
                text, [text] { typeLine(text, "openswmm.engine."); }, 5000, &replied);
            untrusted["noCompletion"] = items.isEmpty() || !replied;
        }
        QJsonArray servers;
        bool serverForUntrusted = false;
        for (const auto &value : invoke<QVariantList>(language, "servers")) {
            const auto server = value.toMap();
            servers.append(QJsonObject::fromVariantMap(server));
            serverForUntrusted = serverForUntrusted || server["root"].toString() == canonical(wu) ||
                                 server["root"].toString() == wu;
        }
        untrusted["servers"] = servers;
        untrusted["noServer"] = !serverForUntrusted;
        untrusted["twoServers"] = servers.size() == 2;
        mReport["untrusted"] = untrusted;
        checks["untrustedGetsNoServer"] = allTrue(untrusted);

        mReport["commands"] = commands;
        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief The Analysis Toolbox's tree of tools. */
    static QTreeView *toolboxTree()
    {
        for (auto *widget : QApplication::allWidgets())
            if (widget->objectName() == "treeViewAnalysisToolbox")
                return qobject_cast<QTreeView *>(widget);
        return nullptr;
    }
    /** @brief The captions from the toolbox's root to the row whose caption is title; empty
     * when no row has it. */
    static QStringList toolboxPath(const QString &title, QModelIndex *found = nullptr)
    {
        auto *tree = toolboxTree();
        if (!tree || !tree->model())
            return {};
        auto *model = tree->model();
        std::function<QStringList(const QModelIndex &)> visit = [&](const QModelIndex &parent) {
            for (int row = 0; row < model->rowCount(parent); ++row) {
                const auto index = model->index(row, 0, parent);
                const auto text = index.data().toString();
                if (text == title && model->rowCount(index) == 0) {
                    if (found)
                        *found = index;
                    return QStringList{text};
                }
                if (auto below = visit(index); !below.isEmpty())
                    return QStringList{text} + below;
            }
            return QStringList{};
        };
        return visit({});
    }
    /** @brief Toolbox rows (tools, not folders) whose caption starts with prefix. */
    static int toolboxCount(const QString &prefix)
    {
        auto *tree = toolboxTree();
        if (!tree || !tree->model())
            return 0;
        auto *model = tree->model();
        std::function<int(const QModelIndex &)> visit = [&](const QModelIndex &parent) {
            int count = 0;
            for (int row = 0; row < model->rowCount(parent); ++row) {
                const auto index = model->index(row, 0, parent);
                count += model->rowCount(index) ? visit(index)
                                                : index.data().toString().startsWith(prefix);
            }
            return count;
        };
        return visit({});
    }
    /** @brief What the toolbox shows below the tree for the tool titled title. */
    static QString toolboxDescription(const QString &title)
    {
        QModelIndex index;
        auto *tree = toolboxTree();
        if (!tree || toolboxPath(title, &index).isEmpty())
            return {};
        tree->setCurrentIndex(index);
        QCoreApplication::processEvents();
        QWidget *panel = tree;
        while (panel && panel->objectName() != "analysisToolboxPanel")
            panel = panel->parentWidget();
        QString text;
        for (auto *label : panel ? panel->findChildren<QLabel *>() : QList<QLabel *>{})
            if (label->wordWrap() && label->text().contains('\n'))
                text = label->text();
        return text;
    }
    /** @brief Widgets whose objectName starts with prefix. */
    static int widgetsNamed(const QString &prefix)
    {
        int count = 0;
        for (auto *widget : QApplication::allWidgets())
            count += widget->objectName().startsWith(prefix);
        return count;
    }
    static QByteArray toolSource(const QString &title, const QString &tags,
                                 const QString &marker = {})
    {
        QByteArray text = "from swmmvis import tool, params as p\n\n";
        if (!marker.isEmpty())
            text += "open(" + PythonLiteral(marker) + ", \"w\").write(\"imported\")\n\n";
        text += "\n@tool(id=\"peak-flow-summary\", title=" + PythonLiteral(title) +
                ",\n      toolset=[\"Results\"], tags=" + tags.toUtf8() +
                ")\ndef run(ctx, nodes: p.Objects(\"node\", multiple=True),\n"
                "        threshold: p.Float(0.5, unit=\"flow\")):\n"
                "    \"\"\"Summarize peak flows at nodes.\"\"\"\n"
                "    ctx.result_value(\"Peak\", \"1\")\n";
        return text;
    }
    static QByteArray PythonLiteral(const QString &text)
    {
        return QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact).mid(1).chopped(1);
    }

    void driveTools()
    {
        QJsonObject checks;
        auto *catalog = pluginObject("tools");
        auto *workspaces = pluginObject("workspaces");
        auto *python = findSession(findAction());
        checks["toolsFound"] = catalog && workspaces && python;
        if (!checks["toolsFound"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto scripts = run.filePath("scripts");
        const auto tools = scripts + "/tools";
        QDir().mkpath(tools);
        const auto marker = run.filePath("imported-peak.txt");
        const auto peak = tools + "/peak.py";
        const QString title = "Peak flow summary";
        const auto toolIds = [catalog]() {
            QStringList ids;
            for (const auto &tool : invoke<QVariantList>(catalog, "tools"))
                ids << tool.toMap()["id"].toString();
            return ids;
        };

        // An untrusted workspace's tool file registers nothing.
        QJsonObject untrusted;
        writeText(peak, toolSource(title, "[\"results\", \"statistics\"]", marker));
        untrusted["projectWorkspaceUntrusted"] = !invoke<bool>(workspaces, "isTrusted", scripts);
        untrusted["noToolAfter3s"] = !waitFor([&] { return !toolboxPath(title).isEmpty(); }, 3000);
        untrusted["catalogHasNoProjectTool"] = toolIds().filter("peak-flow-summary").isEmpty();
        mReport["untrusted"] = untrusted;
        checks["untrustedRegistersNothing"] = allTrue(untrusted);

        // Trusted: the tool is in the toolbox, with its folders and tags, and was not imported.
        QJsonObject registered;
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, scripts);
        registered["appeared"] = waitFor([&] { return !toolboxPath(title).isEmpty(); }, 30000);
        const auto path = toolboxPath(title);
        registered["path"] = QJsonArray::fromStringList(path);
        registered["underPythonTools"] =
            path == QStringList{"Python tools", "weir_model scripts", "Results", title};
        const auto description = toolboxDescription(title);
        registered["description"] = description;
        registered["tagsShown"] = description.contains("results, statistics");
        registered["docstringShown"] = description.startsWith("Summarize peak flows at nodes.");
        registered["ids"] = QJsonArray::fromStringList(toolIds());
        registered["id"] = toolIds().contains("py.weir-model-scripts.peak-flow-summary");
        registered["notImported"] = !QFileInfo::exists(marker);
        registered["pythonNotStarted"] = python->property("state").toString() == "not-started";
        mReport["registered"] = registered;
        checks["workspaceToolAppearsWithTagsAndNoImport"] = allTrue(registered);

        // Editing the file updates the tool without a restart.
        QJsonObject edited;
        const QString renamed = "Peak flow report";
        writeText(peak, toolSource(renamed, "[\"results\", \"statistics\", \"report\"]", marker));
        edited["titleUpdated"] = waitFor(
            [&] { return !toolboxPath(renamed).isEmpty() && toolboxPath(title).isEmpty(); }, 30000);
        edited["tagsUpdated"] = waitFor(
            [&] { return toolboxDescription(renamed).contains("results, statistics, report"); },
            30000);
        edited["stillNotImported"] = !QFileInfo::exists(marker);
        const auto second = tools + "/second.py";
        writeText(second, "import swmmvis\n\n\n@swmmvis.tool(tags=[\"extra\"])\n"
                          "def second_tool(ctx):\n    pass\n");
        edited["newFileAdds"] =
            waitFor([&] { return !toolboxPath("Second tool").isEmpty(); }, 30000);
        QFile::remove(second);
        edited["deletedFileRemoves"] =
            waitFor([&] { return toolboxPath("Second tool").isEmpty(); }, 30000);
        writeText(tools + "/broken.py", "from swmmvis import tool\n\nTITLE = 'x'\n\n\n"
                                        "@tool(title=TITLE)\ndef broken(ctx):\n    pass\n");
        edited["errorReported"] = waitFor(
            [&] {
                for (const auto &error : invoke<QVariantList>(catalog, "errors")) {
                    const auto map = error.toMap();
                    if (map["file"].toString().endsWith("broken.py") && map["line"].toInt() == 6)
                        return output().contains("broken.py");
                }
                return false;
            },
            30000);
        edited["pythonNotStarted"] = python->property("state").toString() == "not-started";
        mReport["edited"] = edited;
        checks["editingUpdatesWithoutRestart"] = allTrue(edited);

        // 200 tools in an added folder register with no panel created.
        QJsonObject many;
        const auto folder = run.filePath("many");
        QDir().mkpath(folder + "/tools");
        for (int i = 0; i < 200; ++i) {
            const auto number = QString("%1").arg(i, 3, 10, QChar('0'));
            writeText(folder + "/tools/tool_" + number + ".py",
                      "from swmmvis import tool, params as p\n\n\n@tool(id=\"t" + number.toUtf8() +
                          "\", title=\"Generated tool " + number.toUtf8() +
                          "\", tags=[\"generated\"])\ndef run(ctx, x: p.Float(1.0)):\n"
                          "    return x\n");
        }
        QElapsedTimer timer;
        timer.start();
        invoke<bool>(workspaces, "addFolder", folder);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, folder);
        many["cataloged"] =
            waitFor([&] { return toolIds().filter("py.many.t").size() == 200; }, 120000);
        many["catalogMilliseconds"] = qint64(timer.elapsed());
        many["registered"] =
            waitFor([&] { return toolboxCount("Generated tool ") == 200; }, 120000);
        many["milliseconds"] = qint64(timer.elapsed());
        many["count"] = toolboxCount("Generated tool ");
        many["catalogCount"] = int(toolIds().filter("py.many.t").size());
        many["catalogHasAll"] = many["catalogCount"].toInt() == 200;
        many["noToolDock"] = widgetsNamed("ext." + pluginId + ".toolpanel.") == 0;
        many["noPanel"] = widgetsNamed("ext." + pluginId + ".tool.panel") == 0;
        many["pythonNotStarted"] = python->property("state").toString() == "not-started";
        QMetaObject::invokeMethod(workspaces, "distrust", Qt::DirectConnection, folder);
        many["distrustRemoves"] =
            waitFor([&] { return toolboxCount("Generated tool ") == 0; }, 30000);
        mReport["many"] = many;
        checks["twoHundredToolsWithNoPanel"] = allTrue(many);

        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief The names in "A, B" text, sorted: the host's selection has no fixed order. */
    static QStringList sortedNames(const QString &text)
    {
        auto names = text.split(", ", Qt::SkipEmptyParts);
        names.sort();
        return names;
    }
    /** @brief The Analysis Toolbox's History: the runs panel that lists every plugin's runs. */
    static QWidget *history()
    {
        for (auto *widget : QApplication::allWidgets())
            if (widget->objectName() == "toolRunsPanel")
                if (auto *filter = widget->findChild<QComboBox *>("toolRunToolFilter");
                    filter && !filter->isHidden())
                    return widget;
        return nullptr;
    }
    /** @brief History's cards of toolId's runs, newest first as History lists them. */
    static QList<QWidget *> historyCards(const QString &toolId)
    {
        QList<QWidget *> cards;
        auto *panel = history();
        for (auto *card :
             panel ? panel->findChildren<QWidget *>("toolRunCard") : QList<QWidget *>{})
            if (card->property("toolId").toString() == toolId && card->parentWidget()->layout())
                cards << card;
        std::sort(cards.begin(), cards.end(), [](QWidget *a, QWidget *b) {
            auto *layout = a->parentWidget()->layout();
            return layout->indexOf(a) < layout->indexOf(b);
        });
        return cards;
    }
    /** @brief The status History shows for toolId's newest run: its card's state without the
     *  stage or duration ("Completed · 00:00:02" is Completed). */
    static QString historyStatus(const QString &toolId)
    {
        const auto cards = historyCards(toolId);
        auto *state =
            cards.isEmpty() ? nullptr : cards.first()->findChild<QLabel *>("toolRunState");
        return state ? state->text().section(" · ", 0, 0) : QString();
    }
    /** @brief toolId's newest History card as shown: status; summary (title, state, details and
     *  note lines); results (each value's or output's title to its value or path); messages. */
    static QJsonObject historyRecord(const QString &toolId)
    {
        QJsonObject record;
        const auto cards = historyCards(toolId);
        if (cards.isEmpty())
            return record;
        auto *card = cards.first();
        record["status"] = historyStatus(toolId);
        QStringList summary;
        for (const char *name : {"toolRunTitle", "toolRunState", "toolRunDetails", "toolRunNote"})
            if (auto *label = card->findChild<QLabel *>(name); label && !label->text().isEmpty())
                summary << label->text();
        record["summary"] = summary.join('\n');
        QJsonObject results;
        for (auto *label : card->findChildren<QLabel *>())
            if (label->objectName() == "toolRunValue" || label->objectName() == "toolRunOutput")
                results[label->property("resultTitle").toString()] =
                    label->property("resultValue").toString();
        record["results"] = results;
        if (auto *messages = card->findChild<QPlainTextEdit *>("toolRunMessages"))
            record["messages"] = messages->toPlainText();
        return record;
    }
    /** @brief The Cancel button on the card of toolId's newest run; null if none. */
    static QPushButton *historyCancel(const QString &toolId)
    {
        const auto cards = historyCards(toolId);
        return cards.isEmpty() ? nullptr : cards.first()->findChild<QPushButton *>("cancelToolRun");
    }
    /** @brief Activate the toolbox row of the tool titled title, as a double-click does. */
    static bool openToolRow(const QString &title)
    {
        QModelIndex index;
        auto *tree = toolboxTree();
        if (!tree || toolboxPath(title, &index).isEmpty())
            return false;
        return QMetaObject::invokeMethod(tree, "activated", Qt::DirectConnection,
                                         Q_ARG(QModelIndex, index));
    }
    static QWidget *toolPanel(const QString &id)
    {
        QWidget *panel = nullptr;
        waitFor(
            [&] {
                panel = pluginWidget<QWidget>("tool.panel." + id);
                return panel != nullptr;
            },
            10000);
        return panel;
    }
    /** @brief Float the dock that holds panel at width x height, so that the panel has a size
     * of its own whatever the docks around it leave; false when panel is in no dock. */
    static bool floatPanelDock(QWidget *panel, int width, int height)
    {
        QWidget *dock = panel;
        while (dock && !qobject_cast<QDockWidget *>(dock))
            dock = dock->parentWidget();
        if (auto *floating = qobject_cast<QDockWidget *>(dock)) {
            floating->setFloating(true);
            floating->resize(width, height);
            floating->show();
            return true;
        }
        return false;
    }
    template <typename T> static T *toolPart(QWidget *panel, const QString &name)
    {
        return panel ? panel->findChild<T *>("ext." + pluginId + ".tool." + name) : nullptr;
    }
    /** @brief The text of the label whose buddy is field. */
    static QString fieldLabel(QWidget *panel, QWidget *field)
    {
        for (auto *label : panel ? panel->findChildren<QLabel *>() : QList<QLabel *>{})
            if (label->buddy() == field)
                return label->text();
        return {};
    }
    static bool clickPart(QWidget *panel, const QString &name)
    {
        auto *button = toolPart<QAbstractButton>(panel, name);
        if (button)
            button->click();
        return button != nullptr;
    }

    void driveToolsRun()
    {
        QJsonObject checks;
        auto *catalog = pluginObject("tools");
        auto *workspaces = pluginObject("workspaces");
        auto *runs = pluginObject("runs");
        auto *instance = mHost->activeInstance();
        checks["found"] = catalog && workspaces && runs && instance;
        if (!checks["found"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto scripts = run.filePath("scripts");
        const auto file = scripts + "/tools/run_tools.py";
        QDir().mkpath(scripts + "/tools");
        QFile::copy(
            QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS")).filePath("tools/run_tools.py"),
            file);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, scripts);
        const QString base = "py.weir-model-scripts.";
        const auto hasTool = [catalog](const QString &id) {
            for (const auto &tool : invoke<QVariantList>(catalog, "tools"))
                if (tool.toMap()["id"].toString() == id)
                    return true;
            return false;
        };
        checks["registered"] = waitFor(
            [&] { return hasTool(base + "add-layer") && toolboxPath("Layer tool").size() > 1; },
            30000);
        instance->select({{{"type", 1}, {"name", "J1"}}, {{"type", 1}, {"name", "J2"}}});
        const auto idle = [runs] { return runs->property("state").toString() == "idle"; };
        const auto lastRecord = [runs] {
            return readJson(runs->property("folder").toString() + "/run.json");
        };

        // A panel with one field per type, its defaults and the selection.
        QJsonObject every;
        every["opened"] = openToolRow("Every parameter type");
        auto *panel = toolPanel(base + "every-type");
        every["panel"] = panel != nullptr;
        for (const auto &name : {"session", "nodes", "link", "layer", "results", "mesh_results",
                                 "source", "target", "folder", "out_folder", "threshold", "count",
                                 "flag", "label", "mode", "period.start", "period.end", "series"})
            every[QString("field.") + name] =
                toolPart<QWidget>(panel, QString("param.") + name) != nullptr;
        if (auto *threshold = toolPart<QDoubleSpinBox>(panel, "param.threshold")) {
            every["threshold"] = threshold->value() == 0.5 && threshold->suffix().contains("cms") &&
                                 threshold->maximum() == 10.0;
            every["thresholdLabel"] = fieldLabel(panel, threshold) == "Threshold";
        }
        // The mockup's layout (UI-3, A9): help line, labels above fields, help below them.
        QJsonObject layout;
        auto *description = toolPart<QLabel>(panel, "description");
        layout["helpLine"] = description && description->text() ==
                                                "One field of each type; it records the values "
                                                "it gets.";
        const auto top = [panel](QWidget *widget) { return widget->mapTo(panel, QPoint()).y(); };
        auto *threshold = toolPart<QWidget>(panel, "param.threshold");
        // Measured in a floating dock of its own size; laid out at the next turn of the loop.
        layout["floated"] = floatPanelDock(panel, 420, 1400);
        layout["laidOut"] = waitFor([&] { return threshold && top(threshold) > 0; }, 5000);
        every["thresholdTop"] = threshold ? top(threshold) : -1;
        every["panelSize"] = panel ? QString("%1 x %2, visible %3")
                                         .arg(panel->width())
                                         .arg(panel->height())
                                         .arg(panel->isVisible())
                                   : QString();
        auto *thresholdHelp = toolPart<QLabel>(panel, "param.threshold.help");
        QLabel *thresholdCaption = nullptr;
        for (auto *label : panel ? panel->findChildren<QLabel *>() : QList<QLabel *>{})
            if (threshold && label->buddy() == threshold)
                thresholdCaption = label;
        layout["fieldHelp"] = thresholdHelp && thresholdHelp->text() == "Flows above it count.";
        layout["labelAboveField"] =
            thresholdCaption && threshold &&
            top(thresholdCaption) + thresholdCaption->height() <= top(threshold);
        layout["helpBelowField"] = thresholdHelp && threshold &&
                                   top(thresholdHelp) >= top(threshold) + threshold->height();
        auto *nodesHelp = toolPart<QLabel>(panel, "param.nodes.help");
        layout["selectionHelp"] =
            nodesHelp && nodesHelp->text() == "Filled from the map selection.";
        auto *isolated = toolPart<QCheckBox>(panel, "isolated");
        layout["isolatedBox"] = isolated && isolated->text() == "Run isolated (separate process)" &&
                                !isolated->isChecked();
        every["layout"] = layout;
        checks["panelMatchesTheMockup"] = allTrue(layout);
        if (auto *count = toolPart<QSpinBox>(panel, "param.count"))
            every["count"] = count->value() == 3 && count->minimum() == 1;
        if (auto *flag = toolPart<QCheckBox>(panel, "param.flag"))
            every["flag"] = flag->isChecked();
        if (auto *label = toolPart<QLineEdit>(panel, "param.label"))
            every["label"] = label->text() == "peak";
        if (auto *mode = toolPart<QComboBox>(panel, "param.mode"))
            every["mode"] = mode->currentText() == "mean" && mode->count() == 2;
        auto *start = toolPart<QDateTimeEdit>(panel, "param.period.start");
        auto *end = toolPart<QDateTimeEdit>(panel, "param.period.end");
        every["period"] =
            start && end &&
            start->dateTime() == QDateTime(QDate(2026, 1, 1), QTime(0, 0), QTimeZone::UTC) &&
            end->dateTime() == QDateTime(QDate(2026, 1, 2), QTime(0, 0), QTimeZone::UTC);
        if (auto *series = toolPart<QLineEdit>(panel, "param.series"))
            every["series"] = series->text() == "TS1";
        if (auto *nodes = toolPart<QLineEdit>(panel, "param.nodes")) {
            every["nodesText"] = nodes->text();
            every["nodesFromSelection"] = sortedNames(nodes->text()) == QStringList{"J1", "J2"};
        }
        if (auto *link = toolPart<QLineEdit>(panel, "param.link"))
            every["linkEmpty"] = link->text().isEmpty();
        if (auto *session = toolPart<QComboBox>(panel, "param.session"))
            every["sessionIsActive"] = session->currentText() == instance->title();
        if (auto *target = toolPart<QLineEdit>(panel, "param.target"))
            every["target"] = target->text() == "every.csv";
        every["runClicked"] = clickPart(panel, "run");
        if (auto *status = toolPart<QLabel>(panel, "status")) {
            every["refusal"] = status->text();
            every["refusedForLink"] = status->text().contains("link");
        }
        every["noHistoryEntry"] =
            !waitFor([&] { return historyCount(base + "every-type") > 0; }, 1000);
        mReport["every"] = every;
        checks["panelHasEveryType"] = allTrue(every);

        // A run: History has a value, a file and the returned value; the record has the tool.
        QJsonObject summary;
        openToolRow("Peak summary");
        panel = toolPanel(base + "summary");
        if (auto *threshold = toolPart<QDoubleSpinBox>(panel, "param.threshold"))
            threshold->setValue(0.75);
        summary["runClicked"] = clickPart(panel, "run");
        summary["completed"] = waitFor(
            [&] { return historyStatus(base + "summary") == "Completed" && idle(); }, 60000);
        auto entry = historyRecord(base + "summary");
        summary["history"] = entry;
        const auto results = entry["results"].toObject();
        summary["value"] = sortedNames(results["Nodes"].toString()) == QStringList{"J1", "J2"};
        summary["file"] = QDir::fromNativeSeparators(results["Summary table"].toString())
                              .endsWith("/outputs/summary.csv") &&
                          QFileInfo::exists(results["Summary table"].toString());
        summary["returned"] = results["Result"].toString() == "2";
        summary["message"] = entry["messages"].toString().contains("float threshold 0.75");
        auto rows = readText(results["Summary table"].toString()).split('\n', Qt::SkipEmptyParts);
        rows.sort();
        summary["table"] = rows == QStringList{"J1,0.75,max", "J2,0.75,max", "node,threshold,mode"};
        const auto record = lastRecord();
        const auto tool = record["tool"].toObject();
        summary["recordTool"] = tool["id"].toString() == base + "summary" &&
                                tool["parameters"].toObject()["threshold"].toDouble() == 0.75 &&
                                tool["file"].toString() == file;
        summary["recordStatus"] =
            record["status"].toString() == "succeeded" && record["mode"].toString() == "job";
        mReport["summary"] = summary;
        checks["runGivesValueAndFile"] = allTrue(summary);

        // Cancel from History within 1 s; the file published before stays.
        QJsonObject slow;
        openToolRow("Slow tool");
        panel = toolPanel(base + "slow");
        slow["runClicked"] = clickPart(panel, "run");
        slow["published"] = waitFor(
            [&] { return historyRecord(base + "slow")["results"].toObject().contains("Partial"); },
            60000);
        auto *cancel = historyCancel(base + "slow");
        slow["cancelEnabled"] = cancel && cancel->isEnabled();
        QElapsedTimer timer;
        timer.start();
        if (cancel)
            cancel->click();
        slow["canceled"] =
            waitFor([&] { return historyStatus(base + "slow") == "Canceled"; }, 10000);
        slow["milliseconds"] = qint64(timer.elapsed());
        slow["within1s"] = timer.elapsed() <= 1000;
        entry = historyRecord(base + "slow");
        slow["history"] = entry;
        const auto partial = entry["results"].toObject()["Partial"].toString();
        slow["partialKept"] = QFileInfo::exists(partial);
        waitFor(idle, 10000);
        slow["recordStopped"] = lastRecord()["status"].toString() == "stopped";
        mReport["slow"] = slow;
        checks["cancelWorks"] = allTrue(slow);

        // Isolated, refused by validate, raising, and a layer result.
        QJsonObject others;
        openToolRow("Isolated double");
        panel = toolPanel(base + "isolated-double");
        auto *asksIsolated = toolPart<QCheckBox>(panel, "isolated");
        others["isolatedBoxFollowsTheTool"] = asksIsolated && asksIsolated->isChecked();
        clickPart(panel, "run");
        others["isolatedCompleted"] = waitFor(
            [&] { return historyStatus(base + "isolated-double") == "Completed" && idle(); },
            120000);
        entry = historyRecord(base + "isolated-double");
        others["isolatedHistory"] = entry;
        others["isolatedValue"] = entry["results"].toObject()["Doubled"].toString() == "5.0" &&
                                  entry["results"].toObject()["Mode"].toString() == "isolated";
        others["isolatedInChild"] = entry["results"].toObject()["Process"].toString() !=
                                    QString::number(QCoreApplication::applicationPid());
        others["isolatedRecord"] = lastRecord()["mode"].toString() == "isolated";

        openToolRow("Checked tool");
        panel = toolPanel(base + "checked");
        clickPart(panel, "run");
        others["checkedFailed"] =
            waitFor([&] { return historyStatus(base + "checked") == "Failed" && idle(); }, 60000);
        entry = historyRecord(base + "checked");
        others["checkedSummary"] = entry["summary"];
        others["checkedSaysInvalid"] =
            entry["summary"].toString().contains("Invalid input: n must be positive");

        openToolRow("Raising tool");
        panel = toolPanel(base + "raises");
        clickPart(panel, "run");
        others["raisesFailed"] =
            waitFor([&] { return historyStatus(base + "raises") == "Failed" && idle(); }, 60000);
        entry = historyRecord(base + "raises");
        others["raisesSummary"] = entry["summary"];
        others["raisesSaysWhy"] = entry["summary"].toString().contains("boom from the tool");
        others["raisesLocated"] = output().contains("ValueError: boom from the tool");

        openToolRow("Layer tool");
        panel = toolPanel(base + "add-layer");
        clickPart(panel, "run");
        others["layerCompleted"] = waitFor(
            [&] { return historyStatus(base + "add-layer") == "Completed" && idle(); }, 60000);
        entry = historyRecord(base + "add-layer");
        others["layerHistory"] = entry;
        others["layerResult"] =
            entry["results"].toObject()["Points"].toString().endsWith("points.geojson");
        bool added = false;
        for (const auto &layer : instance->project()->layers())
            added = added || layer["title"].toString() == "Points";
        others["layerInProject"] = added;
        mReport["others"] = others;
        checks["isolatedValidateFailureLayer"] = allTrue(others);

        // Run isolated, chosen in the panel: a job tool runs in a child process. In a floating
        // dock of 420 x 640, the buttons follow the form rather than the dock's foot, and the
        // tool's latest run (the host's Results and Messages) follows the panel (UI-4b).
        QJsonObject chosen;
        openToolRow("Peak summary");
        panel = toolPanel(base + "summary");
        floatPanelDock(panel, 420, 640);
        waitFor([] { return false; }, 500);
        QWidget *panelDock = panel;
        while (panelDock && !qobject_cast<QDockWidget *>(panelDock))
            panelDock = panelDock->parentWidget();
        const auto inDock = [panelDock](QWidget *widget) {
            return widget->mapTo(panelDock, QPoint()).y();
        };
        auto *runButton = toolPart<QPushButton>(panel, "run");
        auto *latest = panelDock ? panelDock->findChild<QTabWidget *>("toolRunTabs") : nullptr;
        chosen["runY"] = runButton && panelDock ? inDock(runButton) : -1;
        chosen["latestRunY"] = latest ? inDock(latest) : -1;
        chosen["dockHeight"] = panelDock ? panelDock->height() : 0;
        chosen["buttonsFollowTheForm"] = runButton && panelDock && panelDock->height() >= 400 &&
                                         inDock(runButton) < panelDock->height() / 2;
        // Between them only the panel's status line and the run's details line.
        chosen["latestRunFollowsTheButtons"] =
            latest && runButton && inDock(latest) - (inDock(runButton) + runButton->height()) < 120;
        auto *choose = toolPart<QCheckBox>(panel, "isolated");
        chosen["boxOffForAJob"] = choose && !choose->isChecked();
        if (choose)
            choose->setChecked(true);
        chosen["runClicked"] = clickPart(panel, "run");
        chosen["completed"] = waitFor(
            [&] {
                return historyStatus(base + "summary") == "Completed" && idle() &&
                       lastRecord()["mode"].toString() == "isolated";
            },
            120000);
        entry = historyRecord(base + "summary");
        chosen["history"] = entry;
        chosen["value"] =
            sortedNames(entry["results"].toObject()["Nodes"].toString()) == QStringList{"J1", "J2"};
        chosen["recordIsolated"] = lastRecord()["mode"].toString() == "isolated";
        if (choose)
            choose->setChecked(false);
        mReport["chosenIsolated"] = chosen;
        checks["runIsolatedChosenInThePanel"] = allTrue(chosen);

        // Edit Source opens the tool's file at its decorator.
        QJsonObject source;
        openToolRow("Peak summary");
        panel = toolPanel(base + "summary");
        source["clicked"] = clickPart(panel, "edit-source");
        QPlainTextEdit *text = nullptr;
        source["opened"] = waitFor(
            [&] {
                text = editorText(file);
                return text != nullptr;
            },
            10000);
        const auto lines = readText(file).split('\n');
        const int decorator = int(lines.indexOf("@tool(id=\"summary\", title=\"Peak summary\", "
                                                "toolset=[\"Checks\"], tags=[\"test\"])")) +
                              1;
        source["decoratorLine"] = decorator;
        source["atDecorator"] =
            text && decorator > 0 && text->textCursor().blockNumber() + 1 == decorator;
        mReport["source"] = source;
        checks["editSourceOpensTool"] = allTrue(source);

        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief Open the tool titled title from the toolbox and run it; return its History entry
     * once it is no longer Running. */
    QJsonObject runFromPanel(QObject *runs, const QString &title, const QString &id)
    {
        openToolRow(title);
        auto *panel = toolPanel(id);
        QJsonObject result{{"clicked", clickPart(panel, "run")}};
        result["finished"] = waitFor(
            [&] {
                const auto status = historyStatus(id);
                return !status.isEmpty() && status != "Running" && status != "Canceling" &&
                       runs->property("state").toString() == "idle";
            },
            120000);
        result["history"] = historyRecord(id);
        result["folder"] = runs->property("folder").toString();
        return result;
    }

    void driveToolsCompose()
    {
        QJsonObject checks;
        QJsonArray commands;
        auto *catalog = pluginObject("tools");
        auto *workspaces = pluginObject("workspaces");
        auto *runs = pluginObject("runs");
        auto *editor = pluginObject("editor");
        auto *environments = pluginObject("environments");
        auto *controller = pluginObject("environments.controller");
        auto *python = findSession(findAction());
        auto *instance = mHost->activeInstance();
        checks["found"] =
            catalog && workspaces && runs && editor && environments && controller && python;
        if (!checks["found"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto tests = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto scripts = run.filePath("scripts");
        const QString base = "py.weir-model-scripts.";
        const auto idle = [runs] { return runs->property("state").toString() == "idle"; };

        // A package's tool, from the environment Python will start in.
        QJsonObject package;
        invoke<bool>(controller, "create", QString("toolenv"), run.filePath("envs/toolenv"));
        package["created"] = waitFor(
            [&] {
                return !controller->property("busy").toBool() &&
                       invoke<QString>(environments, "status", QString("toolenv")) == "Ready";
            },
            120000);
        runProgram(run.filePath("envs/toolenv/bin/python3"),
                   {"-I", "-B", tests.filePath("../python/dummy_wheels.py"), "--tool-package",
                    run.filePath("wheels")},
                   &commands);
        invoke<bool>(controller, "install", QString("toolenv"),
                     run.filePath("wheels/demo_tools-1.0-py3-none-any.whl"));
        waitFor([&] { return !controller->property("busy").toBool(); }, 120000);
        package["installed"] = QFileInfo::exists(
            run.filePath("envs/toolenv/lib/python3.13/site-packages/demo_tools/tools.py"));
        package["default"] =
            invoke<bool>(environments, "setDefaultEnvironment", QString("toolenv"));
        package["appeared"] =
            waitFor([&] { return !toolboxPath("Greet from a package").isEmpty(); }, 30000);
        package["path"] = QJsonArray::fromStringList(toolboxPath("Greet from a package"));
        package["underPackage"] =
            toolboxPath("Greet from a package") ==
            QStringList{"Python tools", "demo-tools", "Demo", "Greet from a package"};
        package["pythonNotStarted"] = python->property("state").toString() == "not-started";
        mReport["package"] = package;
        checks["packageToolAppears"] = allTrue(package);

        // app.tools.run from a job script: values, defaults, and an isolated tool in process.
        QJsonObject composed;
        QDir().mkpath(scripts + "/tools");
        QFile::copy(tests.filePath("tools/run_tools.py"), scripts + "/tools/run_tools.py");
        QFile::copy(tests.filePath("compose_tools.py"), scripts + "/compose_tools.py");
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, scripts);
        composed["registered"] =
            waitFor([&] { return !toolboxPath("Peak summary").isEmpty(); }, 30000);
        instance->select({{{"type", 1}, {"name", "J1"}}, {{"type", 1}, {"name", "J2"}}});
        const auto folder = startRun(runs, scripts + "/compose_tools.py", "job");
        composed["ran"] = waitFor(idle, 120000) &&
                          readJson(folder + "/run.json")["status"].toString() == "succeeded";
        const auto result = readJson(folder + "/outputs/composed.json");
        mReport["composedJson"] = result;
        const auto values = [](const QJsonValue &list) {
            QJsonObject map;
            for (const auto &entry : list.toArray()) {
                const auto object = entry.toObject();
                map[object["title"].toString()] =
                    object.contains("value") ? object["value"] : object["path"];
            }
            return map;
        };
        const auto given = values(result["given"]);
        const auto defaulted = values(result["defaulted"]);
        const auto isolated = values(result["isolated"]);
        composed["givenValues"] = given["Nodes"].toString() == "J1" &&
                                  given["Result"].toString() == "1" &&
                                  given["Summary table"].toString().startsWith(folder);
        composed["defaultsFromSelection"] =
            sortedNames(defaulted["Nodes"].toString()) == QStringList{"J1", "J2"};
        composed["isolatedToolInProcess"] =
            isolated["Doubled"].toString() == "8.0" && isolated["Mode"].toString() == "job" &&
            isolated["Process"].toString() == QString::number(result["pid"].toInt()) &&
            result["pid"].toInt() == QCoreApplication::applicationPid();
        QStringList listed;
        for (const auto &id : result["listed"].toArray())
            listed << id.toString();
        composed["listed"] =
            listed.contains(base + "summary") && listed.contains("py.demo-tools.greet");
        composed["noHistoryEntry"] = historyCount(base + "isolated-double") == 0;
        mReport["composed"] = composed;
        checks["appToolsRunComposes"] = allTrue(composed);

        // New Tool: a template file, opened, registered and run.
        QJsonObject created;
        const auto path = invoke<QString>(editor, "newTool", QString("Flow check"), QString());
        created["path"] = path;
        created["inTools"] = path == scripts + "/tools/flow_check.py" && QFileInfo::exists(path);
        created["opened"] = waitFor([&] { return editorText(path) != nullptr; }, 10000);
        created["registered"] =
            waitFor([&] { return !toolboxPath("Flow check").isEmpty(); }, 30000);
        const auto flow = runFromPanel(runs, "Flow check", base + "flow-check");
        created["run"] = flow;
        created["completed"] = flow["history"].toObject()["status"].toString() == "Completed" &&
                               flow["history"].toObject()["results"].toObject()["Value"] == "1.0";
        mReport["created"] = created;
        checks["newToolRuns"] = allTrue(created);

        // Save Script as Tool: a wrapper that runs the script inside the tool's run.
        QJsonObject saved;
        QFile::copy(tests.filePath("report.py"), scripts + "/report.py");
        const auto wrapper = invoke<QString>(editor, "saveScriptAsTool", scripts + "/report.py");
        saved["path"] = wrapper;
        saved["inTools"] =
            wrapper == scripts + "/tools/report_tool.py" && QFileInfo::exists(wrapper);
        saved["opened"] = waitFor([&] { return editorText(wrapper) != nullptr; }, 10000);
        saved["registered"] =
            waitFor([&] { return !toolboxPath("Run report.py").isEmpty(); }, 30000);
        const auto report = runFromPanel(runs, "Run report.py", base + "report-script");
        saved["run"] = report;
        saved["completed"] = report["history"].toObject()["status"].toString() == "Completed";
        saved["scriptRanInTheToolRun"] =
            readText(report["folder"].toString() + "/outputs/report.txt") == "report from job\n";
        mReport["saved"] = saved;
        checks["scriptSavedAsToolRuns"] = allTrue(saved);

        // The package's tool runs from its panel; its record is in the project's workspace.
        QJsonObject packaged;
        const auto greet = runFromPanel(runs, "Greet from a package", "py.demo-tools.greet");
        packaged["run"] = greet;
        packaged["completed"] =
            greet["history"].toObject()["status"].toString() == "Completed" &&
            greet["history"].toObject()["results"].toObject()["Greeting"] == "hello world";
        const auto record = readJson(greet["folder"].toString() + "/run.json");
        packaged["module"] = record["tool"].toObject()["module"].toString() == "demo_tools.tools";
        packaged["recordInProject"] =
            greet["folder"].toString().startsWith(scripts + "/.swmmvis/runs/");
        packaged["pythonInToolenv"] = python->property("environment").toString() == "toolenv";
        mReport["packaged"] = packaged;
        checks["packageToolRuns"] = allTrue(packaged);

        // Save the project for the second start.
        auto *save = mHost->ui()->mainWindow()->findChild<QAction *>("actionSave");
        if (save)
            save->trigger();
        checks["projectSaved"] =
            waitFor([&] { return QFileInfo::exists(run.filePath("weir_model.oswp")); }, 10000);

        mReport["commands"] = commands;
        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    void driveToolsComposeReopen()
    {
        QJsonObject checks;
        checks["settingsCarried"] = mSettingsCarried;
        // The Plugins dialog is modal: read it from a timer while it is open, then close it.
        QJsonArray children, rows;
        bool seen = false;
        auto *reader = new QTimer(this);
        connect(reader, &QTimer::timeout, this, [&]() {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "PluginsDialog")
                return;
            // Plugins are grouped under category rows; find the plugin's row anywhere.
            if (auto *tree = dialog->findChild<QTreeWidget *>("pluginsTree"))
                for (QTreeWidgetItemIterator it(tree); *it; ++it) {
                    auto *item = *it;
                    if (item->text(0) != "SWMMVis Automation")
                        continue;
                    rows.append(QJsonObject{{"caption", item->text(0)},
                                            {"id", item->data(0, Qt::UserRole).toString()},
                                            {"children", item->childCount()}});
                    for (int j = 0; j < item->childCount(); ++j)
                        children.append(QJsonObject{{"caption", item->child(j)->text(0)},
                                                    {"version", item->child(j)->text(1)},
                                                    {"license", item->child(j)->text(3)}});
                }
            seen = true;
            reader->stop();
            dialog->reject();
        });
        reader->start(200);
        auto *plugins = mHost->ui()->mainWindow()->findChild<QAction *>("actionPlugins");
        checks["pluginsAction"] = plugins != nullptr;
        if (plugins)
            plugins->trigger();
        reader->stop();
        reader->deleteLater();
        mReport["children"] = children;
        mReport["pluginRows"] = rows;
        checks["dialogRead"] = seen;
        bool listed = false;
        for (const auto &child : children)
            listed = listed ||
                     (child.toObject()["caption"] == "demo-tools" &&
                      child.toObject()["version"] == "1.0" && child.toObject()["license"] == "MIT");
        checks["packageListedAsChild"] = listed;
        checks["packageToolInToolbox"] =
            waitFor([&] { return !toolboxPath("Greet from a package").isEmpty(); }, 30000);
        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    void driveCoupling()
    {
        QJsonObject checks;
        auto *catalog = pluginObject("tools");
        auto *workspaces = pluginObject("workspaces");
        auto *runs = pluginObject("runs");
        checks["found"] = catalog && workspaces && runs;
        if (!checks["found"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto tests = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto idle = [runs] { return runs->property("state").toString() == "idle"; };

        // A workspace with the template, the receiver model and two configurations.
        QJsonObject setup;
        const auto folder = run.filePath("couple");
        QDir().mkpath(folder + "/coupling");
        QDir().mkpath(folder + "/models");
        setup["template"] = QFile::copy(
            tests.filePath("../../python/swmmvis/templates/coupling/two_engine_exchange.py"),
            folder + "/coupling/exchange.py");
        setup["slow"] =
            QFile::copy(tests.filePath("coupling/slow_driver.py"), folder + "/coupling/slow.py");
        setup["receiver"] = QFile::copy(tests.filePath("../data/coupling_receiver.inp"),
                                        folder + "/models/receiver.inp");
        writeText(
            folder + "/swmmvis-workspace.json",
            QJsonDocument(
                QJsonObject{
                    {"name", "Couple"},
                    {"runs",
                     QJsonArray{
                         QJsonObject{{"name", "Exchange"},
                                     {"kind", "coupling"},
                                     {"driver", "coupling/exchange.py"},
                                     {"models", QJsonObject{{"upstream", "../weir_model.inp"},
                                                            {"downstream", "models/receiver.inp"}}},
                                     {"interval", 300},
                                     {"parameters", QJsonObject{{"outfall", "O1"}, {"cell", 0}}},
                                     {"mode", "isolated"}},
                         QJsonObject{{"name", "Slow"},
                                     {"kind", "coupling"},
                                     {"driver", "coupling/slow.py"},
                                     {"models", QJsonObject{{"upstream", "../weir_model.inp"}}},
                                     {"interval", 60},
                                     {"parameters", QJsonObject{{"pause_seconds", 0.5}}},
                                     {"mode", "isolated"}}}}})
                .toJson());
        invoke<bool>(workspaces, "addFolder", folder);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, folder);
        setup["listed"] = waitFor([&] { return !toolboxPath("Exchange").isEmpty(); }, 30000);
        setup["path"] = QJsonArray::fromStringList(toolboxPath("Exchange"));
        setup["underCoupling"] =
            toolboxPath("Exchange") == QStringList{"Python tools", "Coupling", "Exchange"};
        mReport["setup"] = setup;
        checks["configurationListed"] = allTrue(setup);
        if (!checks["configurationListed"].toBool()) { // nothing below can run
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }

        // "Exchange" from the Workspace dock: choose the folder, select it, Run.
        QJsonObject exchange;
        const QString id = "py.coupling.couple.exchange";
        auto *choice = pluginWidget<QComboBox>("workspace.choice");
        if (choice) {
            choice->setCurrentIndex(choice->findData(folder));
            QCoreApplication::processEvents();
        }
        auto *runButton = runRowButton("exchange");
        if (runButton)
            runButton->click();
        exchange["dock"] = choice && runButton;
        exchange["finished"] = waitFor(
            [&] {
                const auto status = historyStatus(id);
                return (status == "Completed" || status == "Failed") && idle();
            },
            300000);
        auto entry = historyRecord(id);
        exchange["history"] = entry;
        exchange["completed"] = entry["status"].toString() == "Completed";
        const auto runFolder = runs->property("folder").toString();
        const auto record = readJson(runFolder + "/run.json");
        exchange["isolated"] =
            record["mode"].toString() == "isolated" && record["status"].toString() == "succeeded";
        const auto receipts = readJson(runFolder + "/outputs/receipts.json");
        const auto totals = receipts["totals"].toObject();
        mReport["receiptTotals"] = totals;
        const double exported = totals["exported_m3"].toDouble();
        const double requested = totals["requested_m3"].toDouble();
        const double applied = totals["applied_m3"].toDouble();
        const double rejected = totals["rejected_m3"].toDouble();
        const double tolerance = 1e-9 * std::max(1.0, exported);
        exchange["exportedSomething"] = exported > 1.0;
        exchange["requestedEqualsExported"] = std::abs(requested - exported) <= tolerance;
        exchange["requestedEqualsAppliedPlusRejected"] =
            std::abs(requested - applied - rejected) <= tolerance;
        exchange["windows"] = receipts["windows"].toArray().size() == 24;
        exchange["receiptsInHistory"] = entry["results"].toObject().contains("Requested m³");
        // Live progress: updates reached the GUI while the run ran.
        QSet<double> fractions;
        bool beforeFinish = true;
        const auto finished =
            QDateTime::fromString(record["finished"].toString(), Qt::ISODateWithMs);
        for (const auto &event : record["progressEvents"].toArray()) {
            fractions.insert(event.toObject()["fraction"].toDouble());
            beforeFinish = beforeFinish && QDateTime::fromString(event.toObject()["at"].toString(),
                                                                 Qt::ISODateWithMs) <= finished;
        }
        exchange["progressEvents"] = int(record["progressEvents"].toArray().size());
        exchange["liveProgress"] = fractions.size() >= 3 && beforeFinish;
        const auto coupling = readJson(runFolder + "/coupling.json");
        mReport["couplingJson"] = coupling;
        const auto roles = coupling["roles"].toObject();
        exchange["upstreamSnapshot"] =
            roles["upstream"].toObject()["open"].toBool() &&
            roles["upstream"].toObject()["inp"].toString().startsWith(runFolder +
                                                                      "/models/upstream/") &&
            QFileInfo::exists(roles["upstream"].toObject()["inp"].toString());
        exchange["downstreamCopy"] =
            !roles["downstream"].toObject()["open"].toBool() &&
            roles["downstream"].toObject()["inp"].toString() ==
                runFolder + "/models/downstream/receiver.inp" &&
            QFileInfo::exists(roles["downstream"].toObject()["inp"].toString());
        mReport["exchange"] = exchange;
        checks["exchangeRunsIsolatedAndConserves"] = allTrue(exchange);

        // Its outputs in the GUI: the open model shows the upstream output, and it plots.
        QJsonObject shown;
        auto *instance = mHost->activeInstance();
        const auto upstreamOut = roles["upstream"].toObject()["out"].toString();
        const auto downstreamOut = roles["downstream"].toObject()["out"].toString();
        QJsonArray loaded;
        bool active = false;
        for (const auto &result : instance ? instance->results() : QList<QVariantMap>{}) {
            loaded.append(QJsonObject::fromVariantMap(result));
            active = active ||
                     (result["resultsPath"].toString() == upstreamOut && result["active"].toBool());
        }
        shown["loaded"] = loaded;
        shown["upstreamOutputActive"] = active;
        shown["recordAttached"] = record["attached"].toArray().contains(QJsonValue(upstreamOut));
        QString key;
        for (const auto &variable :
             instance ? mHost->plots()->variables(instance, "node") : QList<QVariantMap>{})
            if (key.isEmpty() || variable["label"].toString().startsWith("Depth"))
                key = variable["key"].toString();
        shown["variableKey"] = key;
        const auto plotWidgets = [] {
            int count = 0;
            for (auto *widget : QApplication::allWidgets())
                count += QString(widget->metaObject()->className()).contains("Plot");
            return count;
        };
        const int before = plotWidgets();
        shown["plotted"] =
            instance && !key.isEmpty() && mHost->plots()->timeSeries(instance, "node", "O1", key);
        QCoreApplication::processEvents();
        shown["plotWidgetsBefore"] = before;
        shown["plotWidgetsAfter"] = plotWidgets();
        shown["plotOpened"] = plotWidgets() > before;
        const auto results = entry["results"].toObject();
        shown["upstreamOutputListed"] = results["upstream output"].toString() == upstreamOut;
        shown["downstreamOutputListed"] =
            results["downstream output"].toString() == downstreamOut &&
            QFileInfo::exists(downstreamOut);
        mReport["shown"] = shown;
        checks["outputsOpenInThePlots"] = allTrue(shown);

        // "Slow", canceled from History.
        QJsonObject slow;
        const QString slowId = "py.coupling.couple.slow";
        openToolRow("Slow");
        auto *panel = toolPanel(slowId);
        slow["runClicked"] = clickPart(panel, "run");
        slow["running"] = waitFor(
            [&] {
                return historyStatus(slowId) == "Running" &&
                       historyRecord(slowId)["summary"].toString().contains("Exchange");
            },
            60000);
        auto *cancel = historyCancel(slowId);
        QElapsedTimer timer;
        timer.start();
        if (cancel)
            cancel->click();
        slow["canceled"] =
            waitFor([&] { return historyStatus(slowId) == "Canceled" && idle(); }, 10000);
        slow["milliseconds"] = qint64(timer.elapsed());
        slow["within3s"] = timer.elapsed() <= 3000;
        const auto slowRecord = readJson(runs->property("folder").toString() + "/run.json");
        const auto pid = slowRecord["exit"].toObject()["pid"].toInteger();
        slow["pid"] = pid;
        // `ps -p` exits 1 when no process has the id (macOS and Linux).
        QProcess ps;
        ps.start("ps", {"-p", QString::number(pid)});
        ps.waitForFinished(10000);
        slow["childGone"] =
            pid > 0 && ps.exitStatus() == QProcess::NormalExit && ps.exitCode() == 1;
        slow["recordStopped"] = slowRecord["status"].toString() == "stopped";
        mReport["slow"] = slow;
        checks["cancelEndsTheChild"] = allTrue(slow);

        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief A coupling configuration's entry in a workspace's swmmvis-workspace.json. */
    static QJsonObject configurationIn(const QString &workspace, const QString &name)
    {
        for (const auto &value : readJson(workspace + "/swmmvis-workspace.json")["runs"].toArray())
            if (value.toObject()["name"].toString() == name)
                return value.toObject();
        return {};
    }
    /** @brief Change a configuration's parameters or models in the file, then refresh. */
    static void updateConfiguration(QObject *workspaces, const QString &workspace,
                                    const QString &name, const QString &field,
                                    const QJsonObject &values)
    {
        const auto path = workspace + "/swmmvis-workspace.json";
        auto document = readJson(path);
        auto runs = document["runs"].toArray();
        for (int i = 0; i < runs.size(); ++i) {
            auto run = runs[i].toObject();
            if (run["name"].toString() != name)
                continue;
            auto current = run[field].toObject();
            for (auto it = values.begin(); it != values.end(); ++it)
                current[it.key()] = it.value();
            run[field] = current;
            runs[i] = run;
        }
        document["runs"] = runs;
        writeText(path, QJsonDocument(document).toJson());
        QMetaObject::invokeMethod(workspaces, "refresh", Qt::DirectConnection);
    }

    void driveCouplingTemplates()
    {
        QJsonObject checks;
        auto *catalog = pluginObject("tools");
        auto *workspaces = pluginObject("workspaces");
        auto *runs = pluginObject("runs");
        auto *editor = pluginObject("editor");
        checks["found"] = catalog && workspaces && runs && editor;
        if (!checks["found"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto tests = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto scripts = run.filePath("scripts");
        QDir().mkpath(scripts + "/models");
        QFile::copy(tests.filePath("../data/split_peers.inp"), scripts + "/models/split_peers.inp");
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, scripts);
        const QString base = "py.coupling.weir-model-scripts.";
        const auto idle = [runs] { return runs->property("state").toString() == "idle"; };
        const auto toolParameters = [catalog](const QString &id) {
            for (const auto &tool : invoke<QVariantList>(catalog, "tools"))
                if (tool.toMap()["id"].toString() == id)
                    return QJsonObject::fromVariantMap(
                        tool.toMap()["configuration"].toMap()["parameters"].toMap());
            return QJsonObject{};
        };
        const auto runFromToolbox = [&](const QString &title, const QString &id) {
            // The toolbox rebuilds its tree on the next turn of the event loop after a change.
            waitFor([&] { return !toolboxPath(title).isEmpty(); }, 30000);
            QJsonObject result{{"path", QJsonArray::fromStringList(toolboxPath(title))}};
            result["activated"] = openToolRow(title);
            auto *panel = toolPanel(id);
            result["opened"] = panel != nullptr;
            if (!panel) {
                QJsonArray panels;
                for (auto *widget : QApplication::allWidgets())
                    if (widget->objectName().startsWith("ext." + pluginId + ".tool.panel."))
                        panels.append(widget->objectName());
                result["panels"] = panels;
                return result;
            }
            result["clicked"] = clickPart(panel, "run");
            result["settled"] = waitFor(
                [&] {
                    const auto status = historyStatus(id);
                    return (status == "Completed" || status == "Completed with warnings" ||
                            status == "Failed" || status == "Canceled") &&
                           idle();
                },
                180000);
            result["history"] = historyRecord(id);
            result["folder"] = runs->property("folder").toString();
            result["record"] = readJson(result["folder"].toString() + "/run.json");
            return result;
        };

        // New Coupling Run: external_inflow.py as "Inflow".
        QJsonObject made;
        const auto driver = invoke<QString>(editor, "newCoupling", QString("external_inflow.py"),
                                            QString("Inflow"), QString());
        made["driver"] = driver;
        made["written"] = driver == scripts + "/coupling/inflow.py" && QFileInfo::exists(driver);
        made["opened"] = waitFor([&] { return editorText(driver) != nullptr; }, 10000);
        const auto inflow = configurationIn(scripts, "Inflow");
        made["configuration"] = inflow;
        made["configured"] =
            inflow["kind"].toString() == "coupling" &&
            inflow["driver"].toString() == "coupling/inflow.py" &&
            inflow["models"].toObject()["model"].toString() == "../weir_model.inp" &&
            inflow["mode"].toString() == "job";
        made["listed"] = waitFor(
            [&] {
                return toolboxPath("Inflow") == QStringList{"Python tools", "Coupling", "Inflow"};
            },
            30000);
        mReport["made"] = made;
        checks["newCouplingRunMakesAConfiguration"] = allTrue(made);
        if (!checks["newCouplingRunMakesAConfiguration"].toBool()) { // nothing below can run
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }

        // Inflow runs as a job and hands volume to J1.
        QJsonObject inflowRun;
        updateConfiguration(workspaces, scripts, "Inflow", "parameters", {{"node", "J1"}});
        inflowRun["updated"] = waitFor(
            [&] { return toolParameters(base + "inflow")["node"].toString() == "J1"; }, 30000);
        const auto inflowResult = runFromToolbox("Inflow", base + "inflow");
        inflowRun["run"] = inflowResult;
        inflowRun["completed"] =
            inflowResult["history"].toObject()["status"].toString() == "Completed";
        inflowRun["job"] = inflowResult["record"].toObject()["mode"].toString() == "job";
        inflowRun["csv"] =
            QFileInfo::exists(inflowResult["folder"].toString() + "/outputs/inflow.csv");
        inflowRun["volumeHanded"] = inflowResult["history"]
                                        .toObject()["results"]
                                        .toObject()["Inflow volume m³"]
                                        .toString()
                                        .toDouble() > 0;
        mReport["inflow"] = inflowRun;
        checks["externalInflowRunsAsAJob"] = allTrue(inflowRun);

        // Control runs isolated and moves W1's setting within [0, 1].
        QJsonObject control;
        invoke<QString>(editor, "newCoupling", QString("control_loop.py"), QString("Control"),
                        QString());
        updateConfiguration(workspaces, scripts, "Control", "parameters",
                            {{"node", "J2"}, {"link", "W1"}, {"target_depth", 0.6}});
        control["updated"] = waitFor(
            [&] { return toolParameters(base + "control")["link"].toString() == "W1"; }, 30000);
        const auto controlResult = runFromToolbox("Control", base + "control");
        control["run"] = controlResult;
        control["completed"] =
            controlResult["history"].toObject()["status"].toString() == "Completed";
        control["isolated"] = controlResult["record"].toObject()["mode"].toString() == "isolated";
        QSet<QString> settings;
        bool inRange = true;
        const auto rows = readText(controlResult["folder"].toString() + "/outputs/control.csv")
                              .split('\n', Qt::SkipEmptyParts);
        for (const auto &row : rows.mid(1)) {
            const auto setting = row.section(',', -1).toDouble();
            inRange = inRange && setting >= 0 && setting <= 1;
            settings.insert(row.section(',', -1));
        }
        control["rows"] = int(rows.size()) - 1;
        control["settingsInRange"] = inRange && rows.size() > 2;
        control["settingChanges"] = settings.size() >= 2;
        mReport["control"] = control;
        checks["controlLoopRunsIsolated"] = allTrue(control);

        // Peers settles, and History says how.
        QJsonObject peers;
        invoke<QString>(editor, "newCoupling", QString("split_peers.py"), QString("Peers"),
                        QString());
        updateConfiguration(workspaces, scripts, "Peers", "models",
                            {{"model", "models/split_peers.inp"}});
        peers["updated"] = waitFor(
            [&] {
                for (const auto &tool : invoke<QVariantList>(catalog, "tools"))
                    if (tool.toMap()["id"].toString() == base + "peers")
                        return tool.toMap()["configuration"]
                            .toMap()["models"]
                            .toMap()["model"]
                            .toString()
                            .endsWith("split_peers.inp");
                return false;
            },
            30000);
        const auto peersResult = runFromToolbox("Peers", base + "peers");
        peers["run"] = peersResult;
        peers["settled"] = peersResult["settled"];
        peers["status"] = peersResult["history"].toObject()["status"];
        peers["saysHow"] = !peersResult["history"].toObject()["summary"].toString().isEmpty();
        mReport["peers"] = peers;
        checks["splitPeersSettles"] = allTrue(peers);

        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief Ask the main window to close while a timer answers the unsaved-scripts box with
     * button; record what the box said. @return Whether the window accepted the close. */
    bool closeAnswering(QMessageBox::StandardButton button, QJsonObject *seen)
    {
        auto *answer = new QTimer(this);
        connect(answer, &QTimer::timeout, this, [answer, button, seen]() {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box || box->objectName() != "ext." + pluginId + ".editor.unsaved")
                return;
            (*seen)["shown"] = true;
            (*seen)["text"] = box->text();
            (*seen)["files"] = box->informativeText();
            (*seen)["buttons"] = box->button(QMessageBox::SaveAll) &&
                                 box->button(QMessageBox::Discard) &&
                                 box->button(QMessageBox::Cancel);
            answer->stop();
            if (auto *choice = box->button(button))
                choice->click();
        });
        answer->start(100);
        const bool closed = mHost->ui()->mainWindow()->close();
        answer->stop();
        answer->deleteLater();
        return closed;
    }

    /** @brief Copy the folder tree from into to (files only; folders as needed). */
    static bool copyTree(const QString &from, const QString &to)
    {
        bool ok = QDir().mkpath(to);
        QDirIterator files(from, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            const auto file = files.next();
            const auto target = to + "/" + QDir(from).relativeFilePath(file);
            ok = QDir().mkpath(QFileInfo(target).path()) && QFile::copy(file, target) && ok;
        }
        return ok;
    }

    /** @brief W1: a workspace's scripts import the modules beside them and at the workspace's
     * root in every run mode; a script in a package uses relative imports; an edited module is
     * read again; sys.path comes back; a relative import outside a package gets a hint; a
     * workspace tool imports beside it and relatively; the editor completes a sibling module. */
    void driveImports()
    {
        QJsonObject checks;
        auto *runs = pluginObject("runs");
        auto *workspaces = pluginObject("workspaces");
        auto *catalog = pluginObject("tools");
        auto *editor = pluginObject("editor");
        checks["found"] = runs && workspaces && catalog && editor;
        if (!checks["found"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto folder = run.filePath("scripts");
        const auto fixture = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"))
                                 .filePath("../data/workspaces/imports");
        const auto settle = [runs] { return waitFor([runs] { return idle(runs); }, 120000); };
        checks["copied"] = copyTree(fixture, folder);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, folder);
        QMetaObject::invokeMethod(workspaces, "refresh", Qt::DirectConnection);
        const auto main = folder + "/analysis/main.py";

        // main.py imports helper (beside it) and common (the root) in every mode.
        QJsonObject modes;
        for (const auto &mode : {QString("job"), QString("interactive"), QString("isolated")}) {
            const auto runFolder = startRun(runs, main, mode);
            const bool finished = !runFolder.isEmpty() && settle();
            const auto result = readJson(runFolder + "/outputs/imports.json");
            const auto record = readJson(runFolder + "/run.json");
            modes[mode + ".result"] = result;
            modes[mode + ".finished"] = finished;
            modes[mode + ".succeeded"] = record["status"].toString() == "succeeded";
            modes[mode + ".helper"] = result["helper"].toString() == "first";
            modes[mode + ".common"] = result["common"].toString() == "common";
            modes[mode + ".recordsWorkspace"] = record["workspace"].toString() == folder;
        }
        mReport["modes"] = modes;
        checks["siblingAndRootImportInEveryMode"] = allTrue(modes);

        // A script in a package runs as its module: relative imports work.
        QJsonObject package;
        for (const auto &mode : {QString("job"), QString("isolated")}) {
            const auto runFolder = startRun(runs, folder + "/pkg/report.py", mode);
            package[mode + ".finished"] = !runFolder.isEmpty() && settle();
            const auto result = readJson(runFolder + "/outputs/package.json");
            package[mode + ".result"] = result;
            package[mode + ".relative"] =
                result["util"].toString() == "pkg.util" && result["name"].toString() == "pkg.util";
            package[mode + ".asModule"] =
                result["module"].toString() == "__main__" && result["package"].toString() == "pkg";
            package[mode + ".root"] = result["common"].toString() == "common";
        }
        mReport["package"] = package;
        checks["packageScriptUsesRelativeImports"] = allTrue(package);

        // A cell from the editor imports beside its file.
        QJsonObject cell;
        const auto cells = folder + "/analysis/cells.py";
        cell["opened"] = invoke<bool>(editor, "open", cells, 0);
        if (auto *text = editorText(cells)) {
            moveTo(text, "import helper");
            cell["triggered"] = triggerEditor(text, "run-cell");
            cell["finished"] = settle();
            cell["text"] = readText(runs->property("folder").toString() + "/outputs/cell.txt");
            cell["imported"] = cell["text"].toString() == "first";
        } else {
            cell["view"] = false;
        }
        mReport["cell"] = cell;
        checks["cellImportsBesideItsFile"] = allTrue(cell);

        // An edited module is read again by the next in-process run.
        QJsonObject edited;
        writeText(folder + "/analysis/helper.py", "VALUE = \"second, edited\"\n");
        const auto again = startRun(runs, main, "job");
        edited["finished"] = !again.isEmpty() && settle();
        edited["helper"] = readJson(again + "/outputs/imports.json")["helper"].toString();
        edited["readAgain"] = edited["helper"].toString() == "second, edited";
        mReport["edited"] = edited;
        checks["editedModuleReadAgain"] = allTrue(edited);

        // After those runs, a script in another folder sees none of this workspace's folders.
        QJsonObject restored;
        const auto other = run.filePath("other");
        QDir().mkpath(other);
        writeText(other + "/path_probe.py",
                  "import json\nimport sys\n\nfrom swmmvis import current_run\n\n"
                  "(current_run().outputs / \"path.json\").write_text(json.dumps(sys.path))\n");
        restored["added"] = invoke<bool>(workspaces, "addFolder", other);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, other);
        const auto probe = startRun(runs, other + "/path_probe.py", "job");
        restored["finished"] = !probe.isEmpty() && settle();
        const auto entries =
            QJsonDocument::fromJson(readText(probe + "/outputs/path.json").toUtf8());
        restored["path"] = entries.array();
        bool leaked = false;
        for (const auto &entry : entries.array())
            leaked = leaked || entry.toString().startsWith(folder);
        restored["read"] = entries.isArray() && !entries.array().isEmpty();
        restored["noWorkspaceFolder"] = !leaked;
        restored["otherFirst"] = entries.array().size() > 1 &&
                                 canonical(entries.array()[0].toString()) == canonical(other);
        mReport["restored"] = restored;
        checks["pathComesBack"] = allTrue(restored);

        // A relative import outside a package fails, and Output says what to do.
        QJsonObject relative;
        const auto failed = startRun(runs, folder + "/analysis/relative.py", "job");
        relative["finished"] = !failed.isEmpty() && settle();
        relative["failed"] = readJson(failed + "/run.json")["status"].toString() == "failed";
        relative["hint"] = output().contains("relative.py is not in a package") &&
                           output().contains("__init__.py");
        mReport["relative"] = relative;
        checks["relativeImportOutsidePackageHinted"] = allTrue(relative);

        // A workspace tool imports beside it, relatively and from the root.
        QJsonObject tool;
        const QString id = "py.weir-model-scripts.import-check";
        const auto hasTool = [catalog, &id] {
            for (const auto &value : invoke<QVariantList>(catalog, "tools"))
                if (value.toMap()["id"].toString() == id)
                    return true;
            return false;
        };
        tool["registered"] = waitFor(hasTool, 30000);
        tool["opened"] = openToolRow("Import check");
        tool["runClicked"] = clickPart(toolPanel(id), "run");
        tool["completed"] =
            waitFor([&] { return historyStatus(id) == "Completed" && idle(runs); }, 120000);
        const auto entry = historyRecord(id);
        const auto results = entry["results"].toObject();
        tool["history"] = entry;
        tool["sibling"] = results["Sibling"].toString() == "tool helper";
        tool["relative"] = results["Relative"].toString() == "tool helper";
        tool["root"] = results["Root"].toString() == "common";
        mReport["tool"] = tool;
        checks["workspaceToolImports"] = allTrue(tool);

        // The editor completes the names of a module beside the file and one at the root.
        QJsonObject completion;
        invoke<bool>(editor, "open", main, 0);
        if (auto *text = editorText(main)) {
            text->moveCursor(QTextCursor::End);
            bool replied = false;
            auto items =
                nextCompletions(text, [text] { typeLine(text, "helper."); }, 90000, &replied);
            completion["helperReplied"] = replied;
            completion["helperItems"] = QJsonArray::fromStringList(items);
            completion["helperValue"] = items.contains("VALUE");
            text->insertPlainText("VALUE\n");
            items = nextCompletions(text, [text] { typeLine(text, "common."); }, 60000, &replied);
            completion["commonReplied"] = replied;
            completion["commonItems"] = QJsonArray::fromStringList(items);
            completion["commonName"] = items.contains("NAME");
        } else {
            completion["view"] = false;
        }
        mReport["completion"] = completion;
        checks["editorCompletesSiblingAndRoot"] = allTrue(completion);

        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    /** @brief UI-1 (the design mockup): the Automation tab's three groups and their buttons; the
     * run commands registered but not on the ribbon; the Panels buttons show their docks; the
     * Workspace and Console hidden until asked for, the Console at the bottom beside Output, the
     * Workspace on the right with only the hidden Debug dock behind it; the console's channel
     * tabs; the editor's status line. */
    void driveUiLayout()
    {
        trustProjectScripts();
        QJsonObject checks;
        auto *main = mHost->ui()->mainWindow();
        auto *window = qobject_cast<QMainWindow *>(main);
        auto *editor = pluginObject("editor");
        checks["found"] = window && editor;
        if (!checks["found"].toBool()) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto prefix = "ext." + pluginId + ".";
        const auto actionIds = [&prefix](QWidget *group) {
            QStringList ids;
            for (auto *button : group->findChildren<QToolButton *>())
                if (auto *action = button->defaultAction();
                    action && action->objectName().startsWith(prefix) &&
                    !ids.contains(action->objectName().mid(prefix.size())))
                    ids << action->objectName().mid(prefix.size());
            return ids;
        };

        // The Automation tab: Python, Scripts and tools, Panels.
        QJsonObject ribbon;
        auto *bar = main->findChild<QToolBar *>(prefix + "automation");
        ribbon["tab"] = bar != nullptr;
        QJsonObject groups;
        QStringList captions;
        for (auto *group : bar ? bar->findChildren<QWidget *>() : QList<QWidget *>{})
            if (group->objectName().startsWith("ribbonGroup")) {
                captions << group->objectName();
                groups[group->objectName()] = QJsonArray::fromStringList(actionIds(group));
            }
        ribbon["captions"] = QJsonArray::fromStringList(captions);
        ribbon["groups"] = groups;
        ribbon["threeGroups"] =
            captions ==
            QStringList{"ribbonGroupPython", "ribbonGroupScriptsandtools", "ribbonGroupPanels"};
        ribbon["python"] = groups["ribbonGroupPython"].toArray() == QJsonArray{"check"};
        ribbon["scripts"] = groups["ribbonGroupScriptsandtools"].toArray() ==
                            QJsonArray{"open-script", "new-tool", "new-coupling"};
        ribbon["panels"] = groups["ribbonGroupPanels"].toArray() ==
                           QJsonArray{"show-workspace", "show-console", "show-toolbox"};
        QStringList registered;
        for (auto *action : main->actions())
            if (action->objectName().startsWith(prefix))
                registered << action->objectName().mid(prefix.size());
        ribbon["registered"] = QJsonArray::fromStringList(registered);
        bool runCommands = true;
        for (const auto &id : {"run-script", "run-interactive", "run-isolated", "stop"})
            runCommands = runCommands && registered.contains(id);
        ribbon["runCommandsStillRegistered"] = runCommands;
        mReport["ribbon"] = ribbon;
        checks["ribbonHasTheThreeGroups"] =
            ribbon["threeGroups"].toBool() && ribbon["python"].toBool() &&
            ribbon["scripts"].toBool() && ribbon["panels"].toBool() && runCommands;

        // The Workspace and the Console start hidden: no saved layout places them here.
        QJsonObject start;
        for (const auto &id : {"workspace", "console"}) {
            auto *dock = main->findChild<QDockWidget *>(prefix + id);
            start[id] = dock && dock->isHidden();
        }
        mReport["hiddenAtStart"] = start;
        checks["docksHiddenUntilAskedFor"] = allTrue(start);

        // The Panels buttons show and raise their docks. A dock is visible only in a shown window.
        main->show();
        mReport["windowShown"] = main->isVisible();
        QJsonObject panels;
        const QList<QPair<QString, QString>> docks{{"show-workspace", prefix + "workspace"},
                                                   {"show-console", prefix + "console"},
                                                   {"show-toolbox", "dockWidgetAnalysisToolBox"}};
        for (const auto &[actionId, dockName] : docks) {
            auto *dock = main->findChild<QDockWidget *>(dockName);
            QAction *action = nullptr;
            for (auto *candidate : main->actions())
                if (candidate->objectName() == prefix + actionId)
                    action = candidate;
            if (dock)
                dock->hide();
            if (action)
                action->trigger();
            panels[actionId] = dock && action && action->isEnabled() &&
                               waitFor([dock] { return dock->isVisible(); }, 3000);
        }
        mReport["panels"] = panels;
        checks["panelButtonsShowTheirDocks"] = allTrue(panels);

        // The Console along the bottom beside Output; the Workspace on the right, alone among
        // the shown docks.
        QJsonObject placement;
        auto *consoleDock = main->findChild<QDockWidget *>(prefix + "console");
        auto *workspaceDock = main->findChild<QDockWidget *>(prefix + "workspace");
        const auto names = [window](QDockWidget *dock) {
            QStringList list;
            for (auto *other : dock ? window->tabifiedDockWidgets(dock) : QList<QDockWidget *>{})
                list << other->objectName();
            return list;
        };
        placement["consoleArea"] = consoleDock ? int(window->dockWidgetArea(consoleDock)) : -1;
        placement["workspaceArea"] =
            workspaceDock ? int(window->dockWidgetArea(workspaceDock)) : -1;
        placement["consoleTabbedWith"] = QJsonArray::fromStringList(names(consoleDock));
        placement["workspaceTabbedWith"] = QJsonArray::fromStringList(names(workspaceDock));
        placement["consoleBottom"] = placement["consoleArea"].toInt() == Qt::BottomDockWidgetArea;
        placement["consoleBesideOutput"] = names(consoleDock).contains("dockExtensionOutput");
        placement["workspaceRight"] = placement["workspaceArea"].toInt() == Qt::RightDockWidgetArea;
        placement["workspaceAlone"] = workspaceDock && names(workspaceDock).isEmpty();
        // The Debug dock sits behind the Workspace, hidden until a debug session pauses; a
        // dock's tab bar lists only shown docks, so it is shown for the check.
        auto *debuggerDock = main->findChild<QDockWidget *>(prefix + "debugger");
        placement["debuggerHidden"] = debuggerDock && debuggerDock->isHidden();
        if (debuggerDock)
            debuggerDock->show();
        placement["debuggerBehindTheWorkspace"] =
            debuggerDock &&
            waitFor([&] { return names(workspaceDock) == QStringList{prefix + "debugger"}; }, 5000);
        if (debuggerDock)
            debuggerDock->hide();
        mReport["placement"] = placement;
        checks["docksWhereTheDesignPutsThem"] =
            placement["consoleBottom"].toBool() && placement["consoleBesideOutput"].toBool() &&
            placement["workspaceRight"].toBool() && placement["workspaceAlone"].toBool() &&
            placement["debuggerHidden"].toBool() &&
            placement["debuggerBehindTheWorkspace"].toBool();

        // A workspace whose folder does not exist yet hides the files tree; the dock's rows
        // then sit together at the top, not spread over the dock's height.
        QJsonObject packed;
        auto *folders = pluginWidget<QComboBox>("workspace.choice");
        auto *panel = folders ? folders->parentWidget() : nullptr;
        packed["found"] = folders && panel && panel->layout();
        if (packed["found"].toBool()) {
            const int before = folders->currentIndex();
            const int mine = folders->findText("My scripts");
            folders->setCurrentIndex(mine);
            packed["folderMissing"] =
                mine >= 0 && !QFileInfo::exists(folders->itemData(mine).toString());
            int bottom = 0;
            waitFor(
                [&] {
                    bottom = 0;
                    for (auto *child :
                         panel->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
                        if (!child->isHidden())
                            bottom = qMax(bottom, child->geometry().bottom());
                    return false;
                },
                500);
            const int needed = panel->layout()->totalHeightForWidth(panel->width());
            packed["panelHeight"] = panel->height();
            packed["rowsEndAt"] = bottom;
            packed["rowsNeed"] = needed;
            packed["tallEnoughToTell"] = panel->height() > needed + 40;
            packed["rowsTogetherAtTheTop"] = bottom <= needed + 8;
            folders->setCurrentIndex(before);
        }
        mReport["workspaceRows"] = packed;
        checks["workspaceRowsPackWithoutTheTree"] = allTrue(packed);

        // The dock's folder and environment: a caption each, the combo box across the dock,
        // the status with Check and Sync on a line of their own.
        QJsonObject rows;
        auto *environmentChoice = pluginWidget<QComboBox>("workspace.environment");
        auto *chip = pluginWidget<QLabel>("workspace.environment.chip");
        auto *statusLine = pluginWidget<QLabel>("workspace.environment.status");
        auto *check = pluginWidget<QAbstractButton>("workspace.check");
        auto *sync = pluginWidget<QAbstractButton>("workspace.sync");
        rows["found"] =
            packed["found"].toBool() && environmentChoice && chip && statusLine && check && sync;
        if (rows["found"].toBool()) {
            QStringList labels;
            for (auto *label : panel->findChildren<QLabel *>(QString(), Qt::FindDirectChildrenOnly))
                if (!label->isHidden())
                    labels << label->text();
            rows["captions"] = labels.contains("FOLDER") && labels.contains("ENVIRONMENT") &&
                               !labels.contains("Folder") && !labels.contains("Environment:");
            const auto margins = panel->layout()->contentsMargins();
            const int left = margins.left();
            const int right = panel->width() - margins.right();
            const auto settled = [&](const std::function<bool()> &test) {
                return waitFor(test, 2000);
            };
            rows["folderTakesTheWidth"] = settled([&] {
                return folders->geometry().left() <= left + 2 &&
                       folders->geometry().right() >= right - 3;
            });
            rows["environmentAndChipTakeTheWidth"] = settled([&] {
                return environmentChoice->geometry().left() <= left + 2 &&
                       chip->geometry().left() >= environmentChoice->geometry().right() &&
                       chip->geometry().right() >= right - 3;
            });
            rows["statusOnItsOwnLine"] = settled([&] {
                return statusLine->geometry().top() > environmentChoice->geometry().bottom() &&
                       statusLine->geometry().left() <= left + 2;
            });
            rows["actionsBesideTheStatus"] = settled([&] {
                return check->geometry().top() > environmentChoice->geometry().bottom() &&
                       check->geometry().left() >= statusLine->geometry().right() &&
                       sync->geometry().left() >= check->geometry().right() &&
                       sync->geometry().right() >= right - 3;
            });
        }
        mReport["workspaceEnvironmentRows"] = rows;
        checks["workspaceFolderAndEnvironmentRows"] = allTrue(rows);

        // The editor's status line follows the cursor and says what Save does.
        QJsonObject status;
        const auto script = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT"))
                                .dir()
                                .filePath("scripts/ui_layout.py");
        QDir().mkpath(QFileInfo(script).path());
        writeText(script, "import os\n\nvalue = 1\nprint(value)\n");
        status["opened"] = invoke<bool>(editor, "open", script, 0);
        auto *text = editorText(script);
        auto *label =
            text ? text->parentWidget()->findChild<QLabel *>(prefix + "editor.status") : nullptr;
        status["label"] = label != nullptr;
        if (text && label) {
            status["atStart"] = label->text();
            status["startsAtLine1"] = label->text().startsWith("Ln 1, Col 1");
            const int line = moveTo(text, "print(value)");
            text->moveCursor(QTextCursor::Right);
            QCoreApplication::processEvents();
            status["afterMove"] = label->text();
            status["followsCursor"] = label->text().startsWith(QString("Ln %1, Col 2").arg(line));
            status["saysSave"] = label->text().endsWith(" · formats and lints on save");
        }
        mReport["status"] = status;
        checks["editorStatusLine"] = allTrue(status);

        // The design's icons: on every Automation ribbon button, and on the script's tab, which
        // shows the icon the editor view sets (the host copies it to the tab).
        QJsonObject icons;
        for (const auto &id : {"check", "open-script", "new-tool", "new-coupling", "show-workspace",
                               "show-console", "show-toolbox"})
            icons[id] = false;
        for (auto *button : bar ? bar->findChildren<QToolButton *>() : QList<QToolButton *>{})
            if (auto *action = button->defaultAction();
                action && icons.contains(action->objectName().mid(prefix.size())))
                icons[action->objectName().mid(prefix.size())] =
                    !action->icon().isNull() && !button->icon().pixmap(24).isNull();
        QMdiSubWindow *scriptTab = nullptr;
        for (auto *widget = text ? text->parentWidget() : nullptr; widget && !scriptTab;
             widget = widget->parentWidget())
            scriptTab = qobject_cast<QMdiSubWindow *>(widget);
        auto *area = scriptTab ? scriptTab->mdiArea() : nullptr;
        auto *tabBar = area ? area->findChild<QTabBar *>() : nullptr;
        icons["scriptViewSetsItsIcon"] = scriptTab &&
                                         scriptTab->widget()->testAttribute(Qt::WA_SetWindowIcon) &&
                                         !scriptTab->widget()->windowIcon().pixmap(16).isNull();
        icons["scriptTabShowsIt"] =
            scriptTab && tabBar &&
            tabBar->tabIcon(int(area->subWindowList().indexOf(scriptTab))).cacheKey() ==
                scriptTab->widget()->windowIcon().cacheKey();
        mReport["icons"] = icons;
        if (bar)
            mReport["ribbonImage"] =
                bar->grab().save(QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT"))
                                     .dir()
                                     .filePath("ui-ribbon.png"));
        checks["designIcons"] = allTrue(icons);

        // The console's channels are tabs: REPL first; Problems counts the open files' problems.
        QJsonObject tabs;
        auto *channels = main->findChild<QTabBar *>(prefix + "console.channels");
        tabs["tabBar"] = channels != nullptr;
        if (channels && text) {
            tabs["first"] = channels->tabText(0);
            tabs["replFirst"] = channels->tabText(0) == "REPL";
            triggerEditor(text, "save");
            tabs["problemsCounted"] = waitFor(
                [channels] {
                    for (int i = 0; i < channels->count(); ++i)
                        if (channels->tabText(i) == "Problems (1)")
                            return true;
                    return false;
                },
                30000);
            QJsonArray texts;
            for (int i = 0; i < channels->count(); ++i)
                texts.append(channels->tabText(i));
            tabs["texts"] = texts;
        }
        mReport["consoleTabs"] = tabs;
        checks["consoleChannelTabs"] = allTrue(tabs);

        mReport["output"] = output();
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }

    /** @brief Images of the Automation UI for design review: the main window with the plugin's
     * docks, a script open and the Automation tab chosen, and Preferences ▸ Python. */
    void driveUiCapture()
    {
        QJsonObject checks;
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto tests = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        QDir().mkpath(run.filePath("scripts/tools"));
        const auto script = run.filePath("scripts/raise_weirs.py");
        writeText(script, "from swmmvis import app\n\ninst = app.active_instance()\n\n"
                          "# %% Raise the selected weir crests\n"
                          "with inst.native_edit(\"Raise weir crests\") as s:\n"
                          "    for name in inst.selection.links:\n"
                          "        s.links[name].weir.crest_height = 1.2\n\n"
                          "# %% Run and read the peak\n"
                          "run = inst.run(interactive=False)\nrun.wait()\n");
        QFile::copy(tests.filePath("tools/run_tools.py"),
                    run.filePath("scripts/tools/run_tools.py"));
        trustProjectScripts(); // after the files are there, so that their tools are listed
        auto *main = mHost->ui()->mainWindow();
        auto *window = qobject_cast<QMainWindow *>(main);
        main->showNormal();
        main->resize(1440, 960);
        QJsonArray docks;
        for (auto *dock : main->findChildren<QDockWidget *>()) {
            docks.append(QJsonObject{{"name", dock->objectName()},
                                     {"title", dock->windowTitle()},
                                     {"visible", dock->isVisible()},
                                     {"area", window ? int(window->dockWidgetArea(dock)) : -1}});
            const auto title = dock->windowTitle();
            if (title == "Workspace" || title == "Python Console" ||
                title.startsWith("Analysis Toolbox"))
                dock->show();
        }
        mReport["docks"] = docks;
        auto *editor = pluginObject("editor");
        checks["scriptOpened"] = invoke<bool>(editor, "open", script, 9, 0);
        QJsonArray ribbonTabs;
        for (auto *bar : main->findChildren<QTabBar *>())
            for (int i = 0; i < bar->count(); ++i) {
                ribbonTabs.append(bar->tabText(i));
                if (bar->tabText(i) == "Automation")
                    bar->setCurrentIndex(i);
            }
        mReport["tabBars"] = ribbonTabs;
        waitFor([] { return false; }, 1500);
        const auto mainImage = run.filePath("ui-main.png");
        checks["mainCaptured"] = main->grab().save(mainImage);
        // Preferences, on the plugin's Python page.
        bool captured = false;
        auto *reader = new QTimer(this);
        connect(reader, &QTimer::timeout, this, [&]() {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "PreferencesDialog")
                return;
            reader->stop();
            QJsonArray pages;
            for (auto *list : dialog->findChildren<QListWidget *>())
                for (int row = 0; row < list->count(); ++row) {
                    pages.append(list->item(row)->text());
                    if (list->item(row)->text().endsWith("Python"))
                        list->setCurrentRow(row);
                }
            for (auto *tree : dialog->findChildren<QTreeWidget *>())
                for (QTreeWidgetItemIterator it(tree); *it; ++it) {
                    pages.append((*it)->text(0));
                    if ((*it)->text(0).endsWith("Python"))
                        tree->setCurrentItem(*it);
                }
            mReport["preferencesPages"] = pages;
            dialog->resize(880, 700);
            QCoreApplication::processEvents();
            if (auto *table = dialog->findChild<QTableView *>("ext." + pluginId +
                                                              ".preferences.environments")) {
                QJsonArray sections;
                for (int column = 0; column < table->model()->columnCount(); ++column)
                    sections.append(table->horizontalHeader()->sectionSize(column));
                mReport["preferencesTable"] =
                    QJsonObject{{"viewport", table->viewport()->width()},
                                {"headerLength", table->horizontalHeader()->length()},
                                {"sections", sections}};
            }
            captured = dialog->grab().save(run.filePath("ui-preferences.png"));
            dialog->reject();
        });
        reader->start(200);
        if (auto *settings = main->findChild<QAction *>("actionSettings"))
            settings->trigger();
        reader->stop();
        reader->deleteLater();
        checks["preferencesCaptured"] = captured;
        // A tool's panel: Peak summary (run_tools.py) with J1 and J2 selected, in its dock.
        if (auto *instance = mHost->activeInstance())
            instance->select({{{"type", 1}, {"name", "J1"}}, {{"type", 1}, {"name", "J2"}}});
        checks["toolListed"] =
            waitFor([] { return !toolboxPath("Peak summary").isEmpty(); }, 30000);
        openToolRow("Peak summary");
        QWidget *toolDock = toolPanel("py.weir-model-scripts.summary");
        floatPanelDock(toolDock, 420, 640);
        while (toolDock && !qobject_cast<QDockWidget *>(toolDock))
            toolDock = toolDock->parentWidget();
        waitFor([] { return false; }, 1000);
        checks["toolCaptured"] = toolDock && toolDock->grab().save(run.filePath("ui-tool.png"));
        // UI-4b: the tool after a run (its latest run's results), and the toolbox's History.
        clickPart(toolPanel("py.weir-model-scripts.summary"), "run");
        checks["toolRan"] = waitFor(
            [] { return historyStatus("py.weir-model-scripts.summary") == "Completed"; }, 60000);
        waitFor([] { return false; }, 1000);
        checks["toolRunCaptured"] =
            toolDock && toolDock->grab().save(run.filePath("ui-tool-run.png"));
        QWidget *historyDock = history();
        for (auto *parent = historyDock; parent; parent = parent->parentWidget())
            if (auto *tabs = qobject_cast<QTabWidget *>(parent))
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->widget(i) == historyDock ||
                        tabs->widget(i)->isAncestorOf(historyDock))
                        tabs->setCurrentIndex(i);
        floatPanelDock(historyDock, 420, 640);
        while (historyDock && !qobject_cast<QDockWidget *>(historyDock))
            historyDock = historyDock->parentWidget();
        waitFor([] { return false; }, 1000);
        checks["historyCaptured"] =
            historyDock && historyDock->grab().save(run.filePath("ui-history.png"));
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief 2d.2 launch 1: an environment holding the demo extensions becomes the default. */
    void driveExtensions()
    {
        QJsonObject checks;
        QJsonArray commands;
        auto *model = pluginObject("environments");
        auto *controller = pluginObject("environments.controller");
        auto *extensions = pluginObject("extensions");
        checks["found"] = model && controller && extensions;
        if (!checks["found"].toBool()) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto scripts = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto env = run.filePath("envs/ext");
        bool started = false;
        QMetaObject::invokeMethod(controller, "create", Qt::DirectConnection,
                                  Q_RETURN_ARG(bool, started), Q_ARG(QString, "ext"),
                                  Q_ARG(QString, env));
        const auto status = [model] {
            QString value;
            QMetaObject::invokeMethod(model, "status", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, value), Q_ARG(QString, "ext"));
            return value;
        };
        checks["created"] =
            started &&
            waitFor([&] { return !controller->property("busy").toBool() && status() == "Ready"; },
                    180000);
        // Nothing is discovered at this start: the environment did not exist yet.
        checks["noneDiscoveredYet"] = invoke<QStringList>(extensions, "names").isEmpty();
        const auto python = env + "/bin/python3";
        const auto wheels = run.filePath("wheels");
        QProcess maker;
        maker.start(python, {"-I", "-B", scripts.filePath("../python/dummy_wheels.py"),
                             "--extension-package", wheels});
        maker.waitForFinished(60000);
        const auto wheel = QString::fromUtf8(maker.readAllStandardOutput()).trimmed();
        checks["wheelMade"] = QFileInfo(wheel).isFile();
        auto bypass = QProcessEnvironment::systemEnvironment();
        bypass.insert("PIP_CONFIG_FILE", "/dev/null");
        checks["installed"] = runProgram(python,
                                         {"-I", "-B", "-m", "pip", "install", "--no-index",
                                          "--no-deps", "--disable-pip-version-check", wheel},
                                         &commands, bypass) == 0;
        QMetaObject::invokeMethod(model, "setDefaultEnvironment", Qt::DirectConnection,
                                  Q_ARG(QString, "ext"));
        mReport["commands"] = commands;
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief 2d.2 launch 2: the demo extension loaded at start; the broken one is reported.
     * Both are then disabled through the plugin's Python extensions page. */
    void driveExtensionsReopen()
    {
        QJsonObject checks;
        checks["settingsCarried"] = mSettingsCarried;
        auto *extensions = pluginObject("extensions");
        checks["found"] = extensions != nullptr;
        if (!extensions) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto state = [extensions](const QString &name) {
            QString value;
            QMetaObject::invokeMethod(extensions, "status", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, value), Q_ARG(QString, name));
            return value;
        };
        mReport["names"] = QJsonArray::fromStringList(invoke<QStringList>(extensions, "names"));
        mReport["demoStatus"] = state("demo");
        mReport["brokenStatus"] = state("broken");
        checks["demoLoaded"] = state("demo") == "loaded";
        checks["brokenReported"] =
            state("broken").startsWith("failed") && state("broken").contains("broken on purpose");
        auto *main = mHost->ui()->mainWindow();
        const QString prefix = "ext." + pluginId + ".";
        auto *tab = main->findChild<QToolBar *>(prefix + "demo.demo");
        // Extension actions belong to the plugin; the host adds them to the window's actions.
        QAction *hello = nullptr;
        for (auto *candidate : main->actions())
            if (candidate->objectName() == prefix + "demo.hello")
                hello = candidate;
        auto *label = main->findChild<QLabel *>("demo.selection.label");
        checks["ribbonTab"] = tab != nullptr;
        checks["action"] = hello != nullptr;
        checks["dock"] = label != nullptr && label->text() == "Nothing selected";
        if (hello)
            hello->trigger();
        QCoreApplication::processEvents();
        checks["actionRanPython"] = label && label->text() == "Hello 1";
        if (auto *instance = mHost->activeInstance())
            instance->select({{{"type", 1}, {"name", "J1"}}});
        checks["dockFollowsSelection"] =
            label && waitFor([&] { return label->text() == "J1"; }, 5000);
        mReport["labelText"] = label ? label->text() : QString();
        // The Plugins dialog lists both under SWMMVis Automation.
        QStringList children;
        bool pluginsRead = false;
        auto *reader = new QTimer(this);
        connect(reader, &QTimer::timeout, this, [&]() {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "PluginsDialog")
                return;
            if (auto *tree = dialog->findChild<QTreeWidget *>("pluginsTree"))
                for (QTreeWidgetItemIterator it(tree); *it; ++it)
                    if ((*it)->text(0) == "SWMMVis Automation")
                        for (int j = 0; j < (*it)->childCount(); ++j)
                            children << (*it)->child(j)->text(0);
            pluginsRead = true;
            reader->stop();
            dialog->reject();
        });
        reader->start(200);
        if (auto *plugins = main->findChild<QAction *>("actionPlugins"))
            plugins->trigger();
        reader->stop();
        mReport["pluginChildren"] = QJsonArray::fromStringList(children);
        checks["pluginsListThem"] =
            pluginsRead && children.contains("demo") && children.contains("broken");
        // Preferences: the demo's page is there; uncheck both on Python extensions, then OK.
        bool demoPage = false, listed = false, preferencesRead = false;
        connect(reader, &QTimer::timeout, this, [&]() {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "PreferencesDialog")
                return;
            auto *page = dialog->findChild<QWidget *>(prefix + "demo.page");
            demoPage = page && page->findChild<QCheckBox *>("demo.preferences.option");
            if (auto *list = dialog->findChild<QListWidget *>(prefix + "extensions.list")) {
                for (int row = 0; row < list->count(); ++row) {
                    auto *item = list->item(row);
                    listed = listed || item->data(Qt::UserRole).toString() == "demo";
                    item->setCheckState(Qt::Unchecked);
                }
            }
            preferencesRead = true;
            reader->stop();
            if (auto *buttons = dialog->findChild<QDialogButtonBox *>())
                buttons->button(QDialogButtonBox::Ok)->click();
            else
                dialog->reject();
        });
        reader->start(200);
        if (auto *settings = main->findChild<QAction *>("actionSettings"))
            settings->trigger();
        reader->stop();
        reader->deleteLater();
        checks["preferencesRead"] = preferencesRead;
        checks["demoPreferencesPage"] = demoPage;
        checks["extensionsListed"] = listed;
        checks["bothDisabled"] = !invoke<QStringList>(extensions, "disabled").isEmpty() &&
                                 invoke<QStringList>(extensions, "disabled").contains("demo") &&
                                 invoke<QStringList>(extensions, "disabled").contains("broken");
        mReport["output"] = output();
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief 2d.2 launch 3: both disabled, so nothing of theirs is there and Python did not
     * start. */
    void driveExtensionsReopen2()
    {
        QJsonObject checks;
        checks["settingsCarried"] = mSettingsCarried;
        auto *extensions = pluginObject("extensions");
        auto *session = pluginObject("session");
        checks["found"] = extensions && session;
        const auto state = [extensions](const QString &name) {
            QString value;
            if (extensions)
                QMetaObject::invokeMethod(extensions, "status", Qt::DirectConnection,
                                          Q_RETURN_ARG(QString, value), Q_ARG(QString, name));
            return value;
        };
        mReport["demoStatus"] = state("demo");
        checks["demoDisabled"] = state("demo") == "disabled";
        checks["brokenDisabled"] = state("broken") == "disabled";
        auto *main = mHost->ui()->mainWindow();
        const QString prefix = "ext." + pluginId + ".";
        checks["noRibbonTab"] = !main->findChild<QToolBar *>(prefix + "demo.demo");
        bool action = false;
        for (auto *candidate : main->actions())
            action = action || candidate->objectName() == prefix + "demo.hello";
        checks["noAction"] = !action;
        checks["noDock"] = !main->findChild<QLabel *>("demo.selection.label");
        mReport["sessionState"] = session ? session->property("state").toString() : QString();
        checks["pythonNotStarted"] =
            session && session->property("state").toString() == "not-started";
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief 2d.1: the base runtime's PySide6 inside SWMMVis, on SWMMVis's own Qt. */
    void drivePyside()
    {
        trustProjectScripts();
        QJsonObject checks;
        auto *action = findAction();
        auto *root = action ? action->parent() : nullptr;
        auto *runs = root ? root->findChild<QObject *>("ext." + pluginId + ".runs") : nullptr;
        checks["found"] = runs != nullptr;
        if (!runs) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto probe = run.filePath("scripts/pyside_probe.py");
        QDir().mkpath(run.filePath("scripts"));
        QFile::copy(
            QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS")).filePath("pyside/probe.py"),
            probe);
        const auto results = run.filePath("pyside-results.json");
        QString runFolder;
        QMetaObject::invokeMethod(runs, "start", Qt::DirectConnection,
                                  Q_RETURN_ARG(QString, runFolder), Q_ARG(QString, probe),
                                  Q_ARG(QString, "interactive"),
                                  Q_ARG(QStringList, QStringList{results}));
        const auto probed = readJson(results);
        mReport["probe"] = probed;
        checks["imported"] = probed["imported"].toBool();
        checks["fromTheBase"] =
            probed["pysideFile"].toString().contains("/swmmvis_python/python/lib/") &&
            probed["shibokenFile"].toString().contains("/swmmvis_python/python/lib/");
        // PySide6 is pinned for the app's Qt version (cmake/RuntimePins.cmake).
        const auto appQt = QString::fromLatin1(qVersion());
        checks["qtVersionsMatch"] =
            probed["qtRuntime"].toString() == appQt && probed["qtCompiled"].toString() == appQt;
        bool onlyTheApp = !probed["qtFrameworks"].toArray().isEmpty();
        int qtCore = 0;
        for (const auto &image : probed["qtFrameworks"].toArray()) {
            onlyTheApp = onlyTheApp && image.toString().contains("SWMMVis.app/Contents/Frameworks");
            qtCore += image.toString().contains("QtCore.framework") ? 1 : 0;
        }
        checks["onlyTheAppsQt"] = onlyTheApp;
        checks["oneQtCore"] = qtCore == 1;
        checks["hostApplication"] = probed["application"].toString() == "QApplication";
        checks["pyqt6Refused"] = probed["pyqt6"].toString().contains("SWMMVis runs on its own Qt");
        auto *main = mHost->ui()->mainWindow();
        auto *dock = main->findChild<QDockWidget *>("pyside.probe.dock");
        auto *label = main->findChild<QLabel *>("pyside.probe.label");
        auto *triggered = main->findChild<QAction *>("pyside.probe.action");
        checks["dockFoundFromCpp"] = dock != nullptr;
        checks["labelFoundFromCpp"] = label && label->text() == "Hello from PySide6";
        if (triggered)
            triggered->trigger();
        QCoreApplication::processEvents();
        checks["slotRanFromCpp"] = label && label->text() == "Triggered from C++";
        mReport["output"] = output();
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief The number of History cards of toolId. */
    static int historyCount(const QString &toolId) { return int(historyCards(toolId).size()); }
    /** @brief UI-2.1 (W2): the Workspace dock's files; see `workspace-files` above. */
    void driveWorkspaceFiles()
    {
        QJsonObject checks;
        auto *workspaces = pluginObject("workspaces");
        auto *main = mHost->ui()->mainWindow();
        auto *choice = pluginWidget<QComboBox>("workspace.choice");
        auto *tree = pluginWidget<QTreeView>("workspace.files");
        // The panel, not its dock: the host names the dock as the panel.
        QWidget *panel = tree;
        while (panel && panel->objectName() != "ext." + pluginId + ".workspace")
            panel = panel->parentWidget();
        auto *open = pluginWidget<QAbstractButton>("workspace.files.open");
        const QList<QAbstractButton *> runButtons{
            pluginWidget<QAbstractButton>("workspace.files.run"),
            pluginWidget<QAbstractButton>("workspace.files.run.interactive"),
            pluginWidget<QAbstractButton>("workspace.files.run.isolated")};
        const auto action = [main](const QString &suffix) {
            return main->findChild<QAction *>("ext." + pluginId + ".workspace.files." + suffix);
        };
        const auto shown = workspaceFiles(tree);
        auto *visible = shown.first;
        auto *files = shown.second;
        bool actions = true;
        for (const auto *name :
             {"new-file", "new-folder", "rename", "delete", "copy-path", "reveal"})
            actions = actions && action(name);
        checks["found"] = workspaces && choice && tree && panel && open &&
                          !runButtons.contains(nullptr) && visible && files && actions;
        if (!checks["found"].toBool()) {
            mReport["checks"] = checks;
            finish(false);
            return;
        }

        // A trusted folder with a file of each kind, a cache and dot-entries.
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto folder = run.filePath("files");
        QDir().mkpath(folder + "/__pycache__");
        QDir().mkpath(folder + "/.hidden");
        writeText(folder + "/script.py", "print('hello')\n");
        writeText(folder + "/notes.txt", "notes\n");
        writeText(folder + "/picture.png", "not really a picture\n");
        writeText(folder + "/__pycache__/script.cpython-313.pyc", "");
        writeText(folder + "/.dotfile", "");
        writeText(
            folder + "/swmmvis-workspace.json",
            R"({"name": "Files", "runs": [{"name": "Hello", "script": "script.py", "mode": "job"}]})");
        QJsonObject setup;
        setup["modelCopied"] = QFile::copy(run.filePath("weir_model.inp"), folder + "/model.inp");
        setup["added"] = invoke<bool>(workspaces, "addFolder", folder);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, folder);
        choice->setCurrentIndex(choice->findData(folder));
        const auto listed = [&](const QString &name) {
            const auto index = visible->mapFromSource(files->index(folder + "/" + name));
            return index.isValid() && index.parent() == tree->rootIndex();
        };
        setup["listsFiles"] = waitFor(
            [&] {
                return listed("script.py") && listed("notes.txt") && listed("model.inp") &&
                       listed("picture.png");
            },
            10000);
        // The cache is loaded by the file system model, and hidden by the dock.
        setup["cacheLoaded"] =
            waitFor([&] { return files->index(folder + "/__pycache__").isValid(); }, 5000);
        setup["hidesCache"] = !listed("__pycache__");
        setup["hidesDotEntries"] = !listed(".hidden") && !listed(".dotfile");
        setup["runRow"] = runRowButton("hello") != nullptr;
        mReport["setup"] = setup;
        checks["setup"] = allTrue(setup);

        const auto select = [&](const QString &name) {
            tree->setCurrentIndex(name.isEmpty()
                                      ? QModelIndex()
                                      : visible->mapFromSource(files->index(folder + "/" + name)));
            QCoreApplication::processEvents();
        };
        // Open for every file; the three Run buttons for the Python file only.
        QJsonObject buttons;
        bool buttonsRight = true;
        for (const QString name : {"script.py", "notes.txt", "model.inp", "picture.png"}) {
            select(name);
            int runs = 0;
            for (auto *button : runButtons)
                runs += button->isEnabled() ? 1 : 0;
            buttons[name] = QJsonObject{{"open", open->isEnabled()}, {"runButtonsEnabled", runs}};
            buttonsRight =
                buttonsRight && open->isEnabled() && runs == (name == "script.py" ? 3 : 0);
        }
        mReport["buttons"] = buttons;
        checks["openForAllRunForPython"] = buttonsRight;
        // The dock as it now looks, the Python file selected.
        select("script.py");
        mReport["dockCaptured"] = panel->grab().save(run.filePath("ui-workspace.png"));

        // Open by kind.
        QJsonObject opened;
        select("notes.txt");
        open->click();
        opened["textInEditor"] =
            waitFor([&] { return editorText(folder + "/notes.txt") != nullptr; }, 10000);
        select("script.py");
        open->click();
        opened["pythonInEditor"] =
            waitFor([&] { return editorText(folder + "/script.py") != nullptr; }, 10000);
        mOpenedUrls.clear();
        QDesktopServices::setUrlHandler("file", this, "recordOpenedUrl");
        select("picture.png");
        open->click();
        QDesktopServices::unsetUrlHandler("file");
        opened["systemAsked"] = QJsonArray::fromStringList(mOpenedUrls);
        opened["otherToTheSystem"] = mOpenedUrls == QStringList{folder + "/picture.png"};
        select("model.inp");
        open->click();
        opened["modelInSwmmvis"] = waitFor(
            [&] {
                for (const auto &session : mSessions->stateSnapshot().sessions)
                    if (QFileInfo(session.inputPath) == QFileInfo(folder + "/model.inp") &&
                        session.status == SessionStatus::Ready)
                        return true;
                return false;
            },
            60000);
        mReport["opened"] = opened;
        checks["openByKind"] = allTrue(opened);

        // The file commands, their dialogs answered as a person would.
        QStringList answers, seen;
        QTimer answer;
        answer.setInterval(50);
        connect(&answer, &QTimer::timeout, this, [&] {
            auto *modal = QApplication::activeModalWidget();
            if (auto *input = qobject_cast<QInputDialog *>(modal); input && !answers.isEmpty()) {
                seen << input->windowTitle() + ": " + input->textValue();
                input->setTextValue(answers.takeFirst());
                input->accept();
            } else if (auto *box = qobject_cast<QMessageBox *>(modal)) {
                seen << box->windowTitle() + ": " + box->text();
                if (auto *yes = box->button(QMessageBox::Yes))
                    yes->click();
                else
                    box->reject();
            }
        });
        answer.start();
        QJsonObject commands;
        select({});
        answers = {"made.py"};
        action("new-file")->trigger();
        commands["newFileOnDisk"] = QFileInfo(folder + "/made.py").isFile();
        commands["newFileListed"] = waitFor([&] { return listed("made.py"); }, 10000);
        answers = {"made-folder"};
        action("new-folder")->trigger();
        commands["newFolderOnDisk"] = QFileInfo(folder + "/made-folder").isDir();
        commands["newFolderListed"] = waitFor([&] { return listed("made-folder"); }, 10000);
        select("made.py");
        answers = {"renamed.py"};
        action("rename")->trigger();
        commands["renamedOnDisk"] =
            !QFileInfo::exists(folder + "/made.py") && QFileInfo(folder + "/renamed.py").isFile();
        commands["renamedListed"] =
            waitFor([&] { return listed("renamed.py") && !listed("made.py"); }, 10000);
        select("renamed.py");
        answers = {"../escape.py"};
        action("rename")->trigger();
        commands["escapeRefused"] = QFileInfo(folder + "/renamed.py").isFile() &&
                                    !QFileInfo::exists(run.filePath("escape.py"));
        commands["escapeReasonInOutput"] = output().contains("A name cannot contain");
        // Delete: to the Trash after its question; the test then removes its own file there.
        select("renamed.py");
        action("delete")->trigger();
        const auto trashed = panel->property("lastTrashed").toString();
        commands["trashedAt"] = trashed;
        commands["askedFirst"] = seen.filter("Move renamed.py to the").size() == 1;
        commands["goneFromTheFolder"] = !QFileInfo::exists(folder + "/renamed.py");
        commands["inTheTrash"] = !trashed.isEmpty() && QFileInfo::exists(trashed);
        commands["removedFromTheTrash"] = !trashed.isEmpty() && QFile::remove(trashed);
        answer.stop();
        commands["dialogs"] = QJsonArray::fromStringList(seen);
        select("notes.txt");
        action("copy-path")->trigger();
        commands["copiedPath"] =
            QGuiApplication::clipboard()->text() == QDir::toNativeSeparators(folder + "/notes.txt");
        commands["revealOffered"] = action("reveal")->isEnabled();
        mReport["commands"] = commands;
        QJsonObject gate = commands;
        gate.remove("trashedAt");
        gate.remove("dialogs");
        checks["fileCommands"] = allTrue(gate);

        mReport["output"] = output();
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief 2k mode B: a participant run configuration from the Workspace dock (2k.B2). */
    void driveParticipantDock()
    {
        QJsonObject checks;
        auto *workspaces = pluginObject("workspaces");
        auto *runs = pluginObject("runs");
        auto *modelRuns = qobject_cast<IModelRuns *>(mHost->lifetime());
        auto *choice = pluginWidget<QComboBox>("workspace.choice");
        auto *status = pluginWidget<QLabel>("workspace.runs.status");
        checks["found"] = workspaces && runs && modelRuns && mActivity && choice && status;
        // Each configuration's row has its own button; look it up each time.
        const auto buttonText = [](const QString &slug) {
            auto *button = runRowButton(slug);
            return button ? button->text() : QString();
        };
        const auto click = [](const QString &slug) {
            if (auto *button = runRowButton(slug))
                button->click();
        };
        if (!checks["found"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto tests = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto folder = run.filePath("dock");
        const auto results = run.filePath("dock-results.json");
        const QString toolId = "py.participant.dock.inflow";
        QDir().mkpath(folder);
        QJsonObject setup;
        setup["driver"] =
            QFile::copy(tests.filePath("participants/inflow_driver.py"), folder + "/inflow.py");
        setup["raisingDriver"] =
            QFile::copy(tests.filePath("participants/raising_driver.py"), folder + "/raising.py");
        writeText(
            folder + "/swmmvis-workspace.json",
            QJsonDocument(
                QJsonObject{{"name", "Dock"},
                            {"runs", QJsonArray{QJsonObject{{"name", "Inflow"},
                                                            {"kind", "participant"},
                                                            {"driver", "inflow.py"},
                                                            {"interval", 0},
                                                            {"parameters",
                                                             QJsonObject{{"flow", 0.1},
                                                                         {"node", "J1"},
                                                                         {"results", results}}}},
                                                QJsonObject{{"name", "Raising"},
                                                            {"kind", "participant"},
                                                            {"driver", "raising.py"}}}}})
                .toJson());
        invoke<bool>(workspaces, "addFolder", folder);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, folder);
        setup["listed"] = waitFor([&] { return !toolboxPath("Inflow").isEmpty(); }, 30000);
        setup["path"] = QJsonArray::fromStringList(toolboxPath("Inflow"));
        setup["underParticipants"] =
            toolboxPath("Inflow") == QStringList{"Python tools", "Participants", "Inflow"};
        // Reading the folder's tools again keeps its participants: they come from its
        // configuration, which the scan does not read.
        QMetaObject::invokeMethod(pluginObject("tools"), "rescan", Qt::DirectConnection);
        waitFor([] { return false; }, 500); // the toolbox rebuilds on the next pass
        setup["participantsKeptOnRescan"] =
            !toolboxPath("Inflow").isEmpty() && !toolboxPath("Raising").isEmpty();
        choice->setCurrentIndex(choice->findData(folder));
        QCoreApplication::processEvents();
        setup["buttonReadsAttach"] = buttonText("inflow") == "Attach";
        mReport["setup"] = setup;
        checks["setup"] = allTrue(setup);

        auto finished = std::make_shared<QHash<QUuid, ProcessState>>();
        auto *observer = new QObject(this);
        mActivity->observeActivity(observer, {{ActivityEventKind::OperationFinished}, {}, {}},
                                   [finished](const ActivityEvent &event) {
                                       finished->insert(event.process.operationId, event.process);
                                   });
        const auto runModel = [&](const QString &label) {
            const auto session = readySession();
            RunRequest request;
            request.sessionId = session.sessionId;
            request.loadGeneration = session.loadGeneration;
            request.outputDirectory = run.filePath("dock-runs/" + label);
            request.label = label;
            request.overwriteOutputs = true;
            request.interactive = false;
            request.attachResults = false;
            QString error;
            const auto id = modelRuns->startRun(request, &error);
            waitFor([&] { return id.isNull() || finished->contains(id); }, 120000);
            waitFor([] { return false; }, 300); // queued History posts land
            return finished->value(id);
        };

        // Attach from the dock, run, and read History and the ledger.
        QJsonObject attached;
        click("inflow");
        attached["buttonReadsDetach"] =
            waitFor([&] { return buttonText("inflow") == "Detach"; }, 10000);
        attached["statusAfterAttach"] = status->text();
        attached["buttonText"] = buttonText("inflow");
        attached["tooltipNamesTheModel"] =
            runRowButton("inflow") && runRowButton("inflow")->toolTip().contains("weir_model");
        const int before = historyCount(toolId);
        const auto state = runModel("attached");
        const auto record = historyRecord(toolId);
        const auto ledger = readJson(results);
        const double predicted = 0.1 * ledger["seconds"].toDouble();
        attached["runSucceeded"] = state.phase == ProcessPhase::Succeeded;
        attached["oneNewRecord"] = historyCount(toolId) == before + 1;
        attached["record"] = record;
        // History shows a Succeeded outcome as "Completed".
        attached["recordSucceeded"] = record["status"].toString() == "Completed";
        attached["recordHasTheLog"] =
            record["messages"].toString().contains("Adding 0.1 m3/s at J1.");
        attached["ledgerWithin1e-6"] =
            predicted > 0 &&
            std::abs(ledger["forcedM3"].toDouble() - predicted) / predicted <= 1e-6;
        mReport["attached"] = attached;
        checks["attached"] = allTrue(attached);

        // Detach: the button reads Attach again, and a run adds no record.
        QJsonObject detached;
        click("inflow");
        detached["buttonReadsAttach"] =
            waitFor([&] { return buttonText("inflow") == "Attach"; }, 10000);
        detached["statusAfterDetach"] = status->text();
        const int count = historyCount(toolId);
        const auto plain = runModel("detached");
        detached["runSucceeded"] = plain.phase == ProcessPhase::Succeeded;
        detached["noNewRecord"] = historyCount(toolId) == count;
        mReport["detached"] = detached;
        checks["detached"] = allTrue(detached);

        // A raising participant fails the run; its History record has the failure and the error.
        QJsonObject raised;
        click("raising");
        raised["attached"] = waitFor([&] { return buttonText("raising") == "Detach"; }, 10000);
        const auto failedRun = runModel("raising");
        const auto raisingRecord = historyRecord("py.participant.dock.raising");
        raised["runError"] = failedRun.error;
        raised["runFailed"] = failedRun.phase == ProcessPhase::Failed;
        raised["runErrorHasTheException"] =
            failedRun.error.contains("ValueError: participant failed on purpose");
        raised["record"] = raisingRecord;
        raised["recordFailed"] = raisingRecord["status"].toString() == "Failed";
        raised["recordHasTheException"] = raisingRecord["messages"].toString().contains(
            "ValueError: participant failed on purpose");
        click("raising");
        raised["detached"] = waitFor([&] { return buttonText("raising") == "Attach"; }, 10000);
        mReport["raised"] = raised;
        checks["raised"] = allTrue(raised);

        // 2k.B3: New Coupling Run makes a participant configuration from participant_inflow.py;
        // with its node set, it is attached and run, and History logs the volume it added.
        QJsonObject templated;
        auto *editor = pluginObject("editor");
        const auto made =
            editor ? invoke<QString>(editor, "newCoupling", QString("participant_inflow.py"),
                                     QString("Template inflow"), folder)
                   : QString();
        templated["driver"] = made;
        templated["written"] = QFileInfo::exists(made);
        const auto configured = configurationIn(folder, "Template inflow");
        templated["configuration"] = configured;
        templated["isParticipant"] =
            configured["kind"].toString() == "participant" && !configured.contains("models") &&
            !configured.contains("mode") && configured["interval"].toDouble() == 0.;
        auto document = readJson(folder + "/swmmvis-workspace.json");
        auto entries = document["runs"].toArray();
        for (int i = 0; i < entries.size(); ++i)
            if (entries[i].toObject()["name"].toString() == "Template inflow") {
                auto entry = entries[i].toObject();
                auto parameters = entry["parameters"].toObject();
                parameters["node"] = "J1"; // the template leaves the node to the user
                entry["parameters"] = parameters;
                entries[i] = entry;
            }
        document["runs"] = entries;
        writeText(folder + "/swmmvis-workspace.json", QJsonDocument(document).toJson());
        QMetaObject::invokeMethod(workspaces, "refresh", Qt::DirectConnection);
        templated["listed"] = waitFor(
            [&] {
                return toolboxPath("Template inflow") ==
                       QStringList{"Python tools", "Participants", "Template inflow"};
            },
            30000);
        QString templateTool;
        for (const auto &value : invoke<QVariantList>(workspaces, "runConfigurations", folder))
            if (value.toMap()["name"].toString() == "Template inflow")
                templateTool = value.toMap()["tool"].toString();
        QCoreApplication::processEvents();
        click("template-inflow");
        templated["attached"] =
            waitFor([&] { return buttonText("template-inflow") == "Detach"; }, 10000);
        const auto templateRun = runModel("template");
        const auto templateRecord = historyRecord(templateTool);
        templated["tool"] = templateTool;
        templated["record"] = templateRecord;
        templated["runSucceeded"] = templateRun.phase == ProcessPhase::Succeeded;
        templated["recordCompleted"] = templateRecord["status"].toString() == "Completed";
        templated["loggedTheVolume"] = templateRecord["messages"].toString().contains(
            "Forced inflow: 720.000 m3 over 7200 s (succeeded).");
        click("template-inflow");
        templated["detached"] =
            waitFor([&] { return buttonText("template-inflow") == "Attach"; }, 10000);
        mReport["template"] = templated;
        checks["template"] = allTrue(templated);

        // Attached again, then the model's window closed: the attachment ends.
        QJsonObject closed;
        click("template-inflow");
        closed["attachedAgain"] =
            waitFor([&] { return buttonText("template-inflow") == "Detach"; }, 10000);
        auto *mdi = mHost->ui()->mainWindow()->findChild<QMdiArea *>();
        closed["windowFound"] = mdi && mdi->activeSubWindow();
        // A question on close (unsaved changes) is answered No, as a user keeping the file would.
        QStringList dialogs;
        QTimer dismiss;
        dismiss.setInterval(20);
        connect(&dismiss, &QTimer::timeout, this, [&dialogs] {
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *box = qobject_cast<QMessageBox *>(widget); box && box->isVisible()) {
                    dialogs << box->text();
                    if (auto *no = box->button(QMessageBox::No))
                        no->click();
                    else if (auto *discard = box->button(QMessageBox::Discard))
                        discard->click();
                    else
                        box->reject();
                }
        });
        dismiss.start();
        if (mdi && mdi->activeSubWindow())
            mdi->activeSubWindow()->close();
        closed["modelClosed"] = waitFor([&] { return mHost->activeInstance() == nullptr; }, 30000);
        closed["buttonReadsAttach"] =
            waitFor([&] { return buttonText("template-inflow") == "Attach"; }, 30000);
        dismiss.stop();
        closed["dialogs"] = QJsonArray::fromStringList(dialogs);
        mReport["closed"] = closed;
        checks["closed"] = allTrue(closed);

        // Attach with no model: the refusal is shown, and nothing is attached.
        QJsonObject refused;
        click("template-inflow");
        QCoreApplication::processEvents();
        refused["status"] = status->text();
        refused["refusalShown"] = status->text().contains("Open a model first");
        refused["buttonStillReadsAttach"] = buttonText("template-inflow") == "Attach";
        mReport["refused"] = refused;
        checks["refused"] = allTrue(refused);

        delete observer;
        mReport["output"] = output();
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief 2k mode B: Python participants in the application's own runs (2k.B1). */
    void driveParticipant()
    {
        QJsonObject checks;
        auto *workspaces = pluginObject("workspaces");
        auto *runs = pluginObject("runs");
        auto *modelRuns = qobject_cast<IModelRuns *>(mHost->lifetime());
        checks["found"] = workspaces && runs && modelRuns && mActivity;
        if (!checks["found"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto tests = QDir(qEnvironmentVariable("AUTOMATION_TEST_SCRIPTS"));
        const auto folder = run.filePath("participate");
        const auto results = run.filePath("participant-results");
        QDir().mkpath(folder);
        QDir().mkpath(results);
        QJsonObject setup;
        setup["attachScript"] =
            QFile::copy(tests.filePath("participants/attach.py"), folder + "/attach.py");
        setup["detachScript"] =
            QFile::copy(tests.filePath("participants/detach.py"), folder + "/detach.py");
        writeText(folder + "/swmmvis-workspace.json",
                  QJsonDocument(QJsonObject{{"name", "Participate"}}).toJson());
        invoke<bool>(workspaces, "addFolder", folder);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, folder);
        // The overhead case's model: six hours at one-second steps (21,601 steps).
        const auto modelPath = readySession().inputPath;
        auto longModel = readText(modelPath).toUtf8();
        longModel.replace("END_TIME 02:00:00", "END_TIME 06:00:00");
        longModel.replace("ROUTING_STEP 5", "ROUTING_STEP 1");
        const auto longInput = run.filePath("long/long.inp");
        QDir().mkpath(run.filePath("long"));
        writeText(longInput, longModel);
        setup["longModel"] = longModel.contains("ROUTING_STEP 1");
        mReport["setup"] = setup;
        checks["setup"] = allTrue(setup);

        // An interactive run of a workspace script, on the GUI thread; true when it succeeded.
        const auto script = [&](const QString &name, const QStringList &arguments) {
            QString runFolder;
            QMetaObject::invokeMethod(runs, "start", Qt::DirectConnection,
                                      Q_RETURN_ARG(QString, runFolder),
                                      Q_ARG(QString, folder + "/" + name),
                                      Q_ARG(QString, "interactive"), Q_ARG(QStringList, arguments));
            return !runFolder.isEmpty() &&
                   readJson(runFolder + "/run.json")["status"].toString() == "succeeded";
        };
        const auto attach = [&](const QString &kind, double interval = 0.) {
            return script("attach.py",
                          {kind, results + "/" + kind + ".json", QString::number(interval)});
        };
        const auto resultsOf = [&](const QString &kind) {
            return readJson(results + "/" + kind + ".json");
        };
        // A run of the active model through IModelRuns, as the application's Run would start one.
        const auto startModel = [&](const QString &label, const QString &input = {}) {
            const auto session = readySession();
            RunRequest request;
            request.sessionId = session.sessionId;
            request.loadGeneration = session.loadGeneration;
            request.inputPath = input;
            request.outputDirectory = run.filePath("model-runs/" + label);
            request.label = label;
            request.overwriteOutputs = true;
            request.interactive = false;
            request.attachResults = false;
            QString error;
            const auto id = modelRuns->startRun(request, &error);
            if (id.isNull())
                qWarning().noquote() << "Run refused:" << error;
            return id;
        };
        auto finished = std::make_shared<QHash<QUuid, ProcessState>>();
        auto *observer = new QObject(this);
        mActivity->observeActivity(observer, {{ActivityEventKind::OperationFinished}, {}, {}},
                                   [finished](const ActivityEvent &event) {
                                       finished->insert(event.process.operationId, event.process);
                                   });
        const auto waitRun = [&](const QUuid &id) {
            waitFor([&] { return id.isNull() || finished->contains(id); }, 120000);
            waitFor([&] { return idle(runs); }, 5000);
            return finished->value(id);
        };
        const auto runModel = [&](const QString &label, const QString &input = {}) {
            return waitRun(startModel(label, input));
        };
        const auto detachAll = [&](const QString &record = {}) {
            return script("detach.py", record.isEmpty() ? QStringList{} : QStringList{record});
        };

        // (a) Forcing: a baseline run with a reader, then a run that adds Q at J1 every step.
        QJsonObject forcing;
        forcing["attachReader"] = attach("reader");
        const auto baseline = runModel("baseline");
        forcing["detachReader"] = detachAll();
        forcing["attachForcing"] = attach("forcing");
        const auto forced = runModel("forced");
        forcing["detachForcing"] = detachAll();
        const auto reader = resultsOf("reader");
        const auto added = resultsOf("forcing");
        const double seconds = added["seconds"].toDouble();
        const double predicted = 0.1 * seconds;
        const double ledgerError = std::abs(added["forcedM3"].toDouble() - predicted) / predicted;
        const double shortfall =
            (predicted - (added["exportedM3"].toDouble() - reader["exportedM3"].toDouble())) /
            predicted;
        forcing["baselineSucceeded"] = baseline.phase == ProcessPhase::Succeeded;
        forcing["forcedSucceeded"] = forced.phase == ProcessPhase::Succeeded;
        forcing["readerForcedNothing"] = reader["forcedM3"].toDouble() == 0.;
        forcing["calledEveryStep"] =
            added["prepare"].toInt() == 1 && added["before"].toInt() > 100 &&
            added["before"] == added["after"] && added["finish"].toInt() == 1 &&
            added["outcome"].toString() == "succeeded";
        forcing["borrowedSolver"] = added["borrowed"].toBool();
        forcing["operationIsTheRun"] =
            QUuid::fromString(added["operation"].toString()) == forced.operationId;
        forcing["ledgerRelativeError"] = QString::number(ledgerError, 'g', 6);
        forcing["exportShortfall"] = QString::number(shortfall, 'g', 6);
        forcing["ledgerWithin1e-6"] = ledgerError <= 1e-6;
        forcing["exportWithin2Percent"] = shortfall >= 0. && shortfall <= 0.02;
        forcing["reader"] = reader;
        forcing["forcing"] = added;
        mReport["forcing"] = forcing;
        checks["forcing"] = allTrue(forcing);

        // (b) A participant that raises fails the run with its Python error.
        QJsonObject raising;
        raising["attached"] = attach("raising");
        const auto failed = runModel("raising");
        raising["detached"] = detachAll();
        const auto raised = resultsOf("raising");
        raising["error"] = failed.error;
        raising["failed"] = failed.phase == ProcessPhase::Failed;
        raising["errorNamesThePlugin"] = failed.error.contains("org.hydrocouple.swmmvis.python");
        raising["errorHasTheException"] =
            failed.error.contains("ValueError: participant failed on purpose");
        raising["stoppedAtTheThirdCall"] = raised["after"].toInt() == 3;
        raising["finishedFailed"] =
            raised["finish"].toInt() == 1 && raised["outcome"].toString() == "failed";
        mReport["raising"] = raising;
        checks["raising"] = allTrue(raising);

        // (c) Calls to the application from the run thread are refused.
        QJsonObject guiCall;
        guiCall["attached"] = attach("gui-call");
        const auto refused = runModel("gui-call");
        guiCall["detached"] = detachAll();
        const auto called = resultsOf("gui-call");
        guiCall["refusal"] = called["guiCallRefusal"];
        guiCall["runSucceeded"] = refused.phase == ProcessPhase::Succeeded;
        guiCall["refusedWithReason"] =
            called["guiCallRefusal"].toString().contains("not available inside a run participant");
        mReport["guiCall"] = guiCall;
        checks["guiCall"] = allTrue(guiCall);

        // (d) Detaching mid-run, from the GUI thread, returns promptly; no call follows.
        QJsonObject detach;
        detach["attached"] = attach("slow");
        const auto slowId = startModel("slow");
        waitFor([] { return false; }, 300); // let the run get going
        detach["runningAtDetach"] = !slowId.isNull() && !finished->contains(slowId);
        detach["detached"] = detachAll(results + "/detach.json");
        const auto slow = waitRun(slowId);
        const auto record = QJsonDocument::fromJson(readText(results + "/detach.json").toUtf8())
                                .array()
                                .at(0)
                                .toObject();
        const auto calls = resultsOf("slow");
        detach["record"] = record;
        detach["seconds"] = record["seconds"];
        detach["within2Seconds"] = record["seconds"].toDouble() < 2.;
        detach["noCallAfter"] =
            calls["before"].toInt() + calls["after"].toInt() == record["callsAfterDetach"].toInt();
        detach["runSucceeded"] = slow.phase == ProcessPhase::Succeeded;
        detach["noFinish"] = calls["finish"].toInt() == 0;
        mReport["detach"] = detach;
        checks["detach"] = allTrue(detach);

        // (e) Overhead of one idle participant (interval 0), alternating runs on 21,601 steps.
        QJsonObject overhead;
        QJsonArray loopWithout, loopWith, wallWithout, wallWith;
        bool allSucceeded = true;
        for (int i = 0; i < 5; ++i)
            for (const bool with : {false, true}) {
                if (with)
                    allSucceeded = attach("idle") && allSucceeded;
                const auto label = QString("%1%2").arg(with ? "with" : "without").arg(i);
                QElapsedTimer timer;
                timer.start();
                const auto state = runModel(label, longInput);
                const double wall = double(timer.nsecsElapsed()) / 1e6;
                if (with)
                    allSucceeded = detachAll() && allSucceeded;
                allSucceeded = allSucceeded && state.phase == ProcessPhase::Succeeded;
                (with ? wallWith : wallWithout).append(wall);
                (with ? loopWith : loopWithout)
                    .append(stepLoopMs(run.filePath("model-runs/" + label + "/long.runlog.txt")));
            }
        const auto median = [](const QJsonArray &values) {
            QList<double> sorted;
            for (const auto &value : values)
                sorted.append(value.toDouble());
            std::sort(sorted.begin(), sorted.end());
            return sorted.isEmpty() ? -1. : sorted[sorted.size() / 2];
        };
        const int steps = resultsOf("idle")["before"].toInt();
        overhead["steps"] = steps;
        overhead["stepLoopWithoutMs"] = loopWithout;
        overhead["stepLoopWithMs"] = loopWith;
        overhead["wallWithoutMs"] = wallWithout;
        overhead["wallWithMs"] = wallWith;
        const double difference = median(loopWith) - median(loopWithout);
        overhead["medianStepLoopDifferenceMs"] = QString::number(difference);
        overhead["perStepMicroseconds"] =
            QString::number(steps > 0 ? difference * 1e3 / steps : -1.);
        overhead["allSucceeded"] = allSucceeded;
        overhead["measured"] =
            steps >= 21600 && median(loopWith) >= 0. && median(loopWithout) >= 0.;
        mReport["overhead"] = overhead;
        checks["overhead"] = allTrue(overhead);

        delete observer;
        mReport["output"] = output();
        mReport["checks"] = checks;
        finish(allTrue(checks));
    }
    /** @brief Milliseconds between a run log's "step loop" and "end" lines; -1 if absent. */
    static double stepLoopMs(const QString &path)
    {
        QDateTime begin, end;
        for (const auto &line : readText(path).split('\n')) {
            const auto when = QDateTime::fromString(line.left(23), Qt::ISODateWithMs);
            if (line.endsWith(" step loop"))
                begin = when;
            else if (line.endsWith(" end"))
                end = when;
        }
        return begin.isValid() && end.isValid() ? double(begin.msecsTo(end)) : -1.;
    }
    void driveCloseGuard()
    {
        QJsonObject checks;
        auto *workspaces = pluginObject("workspaces");
        auto *editor = pluginObject("editor");
        auto *documents = pluginObject("documents");
        checks["found"] = workspaces && editor && documents;
        if (!checks["found"].toBool()) {
            mReport["output"] = output();
            mReport["checks"] = checks;
            finish(false);
            return;
        }
        const auto run = QFileInfo(qEnvironmentVariable("AUTOMATION_TEST_REPORT")).dir();
        const auto scripts = run.filePath("scripts");
        QDir().mkpath(scripts);
        QMetaObject::invokeMethod(workspaces, "trust", Qt::DirectConnection, scripts);
        const auto file = scripts + "/guarded.py";
        writeText(file, "x = 1\n");
        invoke<bool>(editor, "open", file, 0);
        QJsonObject dirty;
        dirty["opened"] = waitFor([&] { return editorText(file) != nullptr; }, 10000);
        if (auto *text = editorText(file)) {
            text->moveCursor(QTextCursor::End);
            text->insertPlainText("y = 2\n");
        }
        dirty["dirty"] = invoke<bool>(documents, "isDirty", file);
        mReport["dirty"] = dirty;
        checks["documentDirty"] = allTrue(dirty);

        // Cancel: SWMMVis stays open, the text stays dirty, the file is unchanged.
        QJsonObject cancel;
        QJsonObject seen;
        const bool visibleBefore = mHost->ui()->mainWindow()->isVisible();
        cancel["visibleBefore"] = visibleBefore ? "visible" : "hidden (offscreen)";
        cancel["closeRefused"] = !closeAnswering(QMessageBox::Cancel, &seen);
        cancel["seen"] = seen;
        cancel["boxShown"] = seen["shown"].toBool() && seen["buttons"].toBool() &&
                             seen["files"].toString().contains("guarded.py");
        cancel["stayedOpen"] = cancel["closeRefused"].toBool() &&
                               mHost->ui()->mainWindow()->isVisible() == visibleBefore;
        cancel["stillDirty"] = invoke<bool>(documents, "isDirty", file);
        cancel["fileUnchanged"] = readText(file) == "x = 1\n";
        mReport["cancel"] = cancel;
        checks["cancelKeepsSWMMVisOpen"] = allTrue(cancel);

        // Save All: the file is written and the window closes.
        QJsonObject save;
        QJsonObject seenAgain;
        save["closed"] = closeAnswering(QMessageBox::SaveAll, &seenAgain);
        save["boxShown"] = seenAgain["shown"].toBool();
        save["written"] = readText(file).contains("y = 2");
        save["clean"] = !invoke<bool>(documents, "isDirty", file);
        mReport["save"] = save;
        checks["saveAllWritesAndCloses"] = allTrue(save);

        mReport["output"] = output();
        bool ok = true;
        for (const auto &value : checks)
            ok = ok && value.toBool();
        mReport["checks"] = checks;
        finish(ok);
    }

    ExtensionHost *mHost = nullptr;
    ISessionEvents *mSessions = nullptr;
    IActivityEvents *mActivity = nullptr;
    QElapsedTimer mWait;
    QJsonObject mReport;
    QVariantMap mSettingsBefore; ///< The plugin's settings group when the driver loaded.
    bool mSettingsCarried = false; ///< `workspaces-reopen` put launch 1's settings back first.
    QStringList mOpenedUrls;       ///< Files the application asked the system to open.
};

#include "driver.moc"
