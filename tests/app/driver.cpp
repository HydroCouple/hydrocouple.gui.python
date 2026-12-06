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
 *   and a simulated run left behind by an application crash. Each run's record is checked.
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
 * Every scenario restores the plugin's settings group when it ends.
 * Only the installed SDK and Qt are used.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include <sdk/ExtensionHost.hpp>
#include <sdk/IActivityEvents.hpp>
#include <sdk/IGuiExtension.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/ISessionEvents.hpp>
#include <sdk/IUiHost.hpp>

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QAbstractItemView>
#include <QDialog>
#include <QMdiArea>
#include <QMessageBox>
#include <QNetworkProxy>
#include <QProcess>
#include <QScopeGuard>
#include <QMdiSubWindow>
#include <QCryptographicHash>
#include <QPlainTextEdit>
#include <QSettings>
#include <QTextBlock>
#include <QTextDocument>
#include <QThread>
#include <QTimer>
#include <QUndoStack>
#include <QWidget>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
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
        // The host's settings are the user's: put the plugin's group back when the test ends.
        QSettings settings;
        settings.beginGroup("extensions/" + pluginId);
        for (const auto &key : settings.allKeys())
            mSettingsBefore.insert(key, settings.value(key));
        if (scenario == "section4" || scenario == "modes" || scenario == "console" ||
            scenario == "environments") {
            mSessions = qobject_cast<ISessionEvents *>(host->lifetime());
            mActivity = qobject_cast<IActivityEvents *>(host->lifetime());
            mWait.start();
            waitForModel();
            return true;
        }
        // The plugin may load after this driver; wait for the event loop.
        QTimer::singleShot(1000, this, &AutomationDriver::drive);
        return true;
    }
    void shutdown() override { mHost = nullptr; }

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
            else if (mReport["scenario"] == "console")
                QTimer::singleShot(500, this, &AutomationDriver::driveConsole);
            else if (mReport["scenario"] == "environments")
                QTimer::singleShot(500, this, &AutomationDriver::driveEnvironments);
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
    static QString readText(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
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
                                 "isolated_snapshot.py", "crash.py"})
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
    void driveConsole()
    {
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
            const auto channelLines = lines(channel);
            const auto printed = "console: " + mode;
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
        call(model, "setDefaultEnvironment", "alpha");
        restart["clearedWhenBack"] = !model->property("restartRequired").toBool();
        mReport["restart"] = restart;
        checks["changeAfterFirstUseAsksForRestart"] = allTrue(restart);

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
        QTimer::singleShot(1000, this, [&page]() {
            auto *dialog = QApplication::activeModalWidget();
            page["dialog"] = dialog ? dialog->objectName() : QString();
            auto *table = dialog ? dialog->findChild<QAbstractItemView *>(
                                       "ext." + pluginId + ".preferences.environments")
                                 : nullptr;
            QJsonArray rows;
            for (int row = 0; table && row < table->model()->rowCount(); ++row) {
                QJsonArray cells;
                for (int column = 0; column < table->model()->columnCount(); ++column)
                    cells.append(table->model()->index(row, column).data().toString());
                rows.append(cells);
            }
            page["rows"] = rows;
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

    ExtensionHost *mHost = nullptr;
    ISessionEvents *mSessions = nullptr;
    IActivityEvents *mActivity = nullptr;
    QElapsedTimer mWait;
    QJsonObject mReport;
    QVariantMap mSettingsBefore; ///< The plugin's settings group when the driver loaded.
};

#include "driver.moc"
