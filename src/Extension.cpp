/**
 * @file Extension.cpp
 * @brief SWMMVis Automation: Python scripting for SWMMVis, built against the installed SDK only.
 * @details Registers commands on an Automation ribbon tab. "Check Python" starts the bundled
 * interpreter if needed, checks that Python uses the application's own engine, and has Python
 * print `openswmm.engine.abi_tag()` to this plugin's Output. "Run Script" runs a Python file as a
 * job, "Run Interactive" on the GUI thread and "Run Isolated" in a child process; "Stop" stops a
 * job or isolated run. The "Python Console" dock shows each run's output and has a REPL.
 * Preferences ▸ Python manages environments made from the bundled Python. Python starts in the
 * environment the first open project's workspace names, else in the default one, or in the base
 * when that cannot be used; the status bar shows Python's version and that environment. The
 * "Workspace" dock shows the folders scripts live in; a workspace's
 * scripts run only once the user trusts it. "Open Script" and the Workspace dock open Python files
 * in editor tabs, which save with the project and format and check with ruff on save; an editor
 * runs its file, a `# %%` cell or a selection, and completes, explains and renames names through
 * a language server for its workspace. "Debug" runs a file isolated under debugpy, pausing at the
 * breakpoints set in the editor's margin; the Debug dock (behind the Workspace) then shows the
 * stack and variables and evaluates expressions. Python tools in a trusted workspace's `tools/` folder appear
 * in the Analysis Toolbox, read from their syntax tree by a child process of the bundled Python;
 * a tool's panel runs it as a job, or isolated, and History shows its results. Installed packages
 * that advertise `swmmvis.tools` entry points add tools too, and are listed as this plugin's
 * children. "New Tool" writes a tool from a template; scripts call tools with `app.tools.run`.
 * Coupling run configurations drive engines in step from a script; "New Coupling Run" makes one
 * from a template.
 * Loading the plugin loads no Python.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "AutomationIcons.hpp"
#include "BreakpointModel.hpp"
#include "ConsoleModel.hpp"
#include "ConsolePanel.hpp"
#include "DebugPanel.hpp"
#include "DebugSession.hpp"
#include "EditorController.hpp"
#include "EditorView.hpp"
#include "EnvironmentController.hpp"
#include "EnvironmentModel.hpp"
#include "EnvironmentPreferences.hpp"
#include "HostApi.hpp"
#include "LanguageClient.hpp"
#include "Participants.hpp"
#include "PythonExtensions.hpp"
#include "PythonSession.hpp"
#include "PythonStatusItem.hpp"
#include "RunController.hpp"
#include "RuntimeLayout.hpp"
#include "ScriptDocument.hpp"
#include "ToolCatalog.hpp"
#include "ToolPanel.hpp"
#include "WorkspaceModel.hpp"
#include "WorkspacePanel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IGuiExtension.hpp>
#include <sdk/IStatusBarItems.hpp>

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonArray>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>

#include <functional>
#include <memory>

using namespace OpenSWMM::Sdk;
using namespace SwmmvisAutomation;

/** @brief Plugin root: owns the Python session and its command for this host. */
class AutomationExtension final : public QObject, public IGuiExtension
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OPENSWMM_GUI_EXTENSION_IID FILE "plugin.json")
    Q_INTERFACES(OpenSWMM::Sdk::IGuiExtension)
public:
    /** @brief Describe the plugin. @return Metadata matching plugin.json. */
    ExtensionInfo info() const override
    {
        return {"org.hydrocouple.swmmvis.python",
                tr("SWMMVis Automation"),
                tr("Python scripting, tools and coupling for SWMMVis"),
                QStringLiteral(SWMMVIS_PYTHON_VERSION),
                "HydroCouple",
                {},
                "GPL-3.0-or-later",
                {"python", "automation"}};
    }
    /** @brief Create the session and register its commands; Python is not loaded here.
     * @param[in] host Borrowed host, valid until shutdown.
     * @param[out] error Reason when the commands cannot be registered.
     * @return True when the commands and their ribbon tab are registered. */
    bool initialize(ExtensionHost *host, QString *error) override
    {
        const auto layout = RuntimeLayout::forPlugin(currentLibraryPath(),
                                                     QStringLiteral(SWMMVIS_LIBPYTHON_RELATIVE),
                                                     QStringLiteral(SWMMVIS_BRIDGE_FILE_NAME));
        auto *api = new HostApi(host, host->lifetime());
        mSession = new PythonSession(layout, host->manifest().engineAbiTag, host->console(), api,
                                     host->lifetime());
        mSession->setObjectName("ext." + info().id + ".session");
        // Coupling mode B: Python participants in the application's own runs.
        mParticipants = new Participants(host, host->lifetime());
        mSession->setParticipants(mParticipants);
        api->setParticipants(mParticipants);
        auto *check = new QAction(tr("Check Python"), host->lifetime());
        check->setToolTip(tr("Start Python if needed and print the engine ABI tag to Output"));
        check->setIcon(automationIcon(AutomationIcon::CheckPython));
        connect(check, &QAction::triggered, mSession, &PythonSession::printEngineAbiTag);
        auto *console = new ConsoleModel(host->lifetime());
        console->setObjectName("ext." + info().id + ".console.model");
        api->setConsoleSink([console](const QString &method, const QJsonObject &arguments) {
            if (method == "Console.write")
                console->append(arguments["channel"].toString(), arguments["text"].toString());
            else if (method == "Console.prompt")
                console->setMore(arguments["more"].toBool());
        });
        auto *environments =
            new EnvironmentModel(host->settings(), layout.pythonHome, host->lifetime());
        environments->setObjectName("ext." + info().id + ".environments");
        auto *environmentJobs =
            new EnvironmentController(host, environments, console, host->lifetime());
        environmentJobs->setObjectName("ext." + info().id + ".environments.controller");
        auto *workspaces = new WorkspaceModel(host, environments, host->lifetime());
        workspaces->setObjectName("ext." + info().id + ".workspaces");
        environmentJobs->setWorkspaces(workspaces);
        // Tool packages come from the environment Python runs in, or the one it will start in.
        const auto environmentFolder = [session = mSession.data(), environments, workspaces]() {
            if (session->state() == "running")
                return session->environmentFolder();
            QString why;
            const auto name =
                environments->startEnvironment(workspaces->projectEnvironment(), &why);
            return environments->canStartIn(name, &why) ? environments->path(name) : QString();
        };
        auto *tools =
            new ToolCatalog(host, workspaces, environments, environmentFolder, host->lifetime());
        tools->setObjectName("ext." + info().id + ".tools");
        mTools = tools;
        connect(mSession, &PythonSession::changed, tools, &ToolCatalog::updateSources);
        api->setCatalogSink([tools](const QString &method, const QJsonObject &arguments,
                                    QString *why) -> QJsonValue {
            if (method == "Tools.list") {
                QJsonArray list;
                for (const auto &item : tools->tools()) {
                    const auto tool = item.toMap();
                    list.append(QJsonObject{{"id", tool["id"].toString()},
                                            {"title", tool["title"].toString()},
                                            {"file", tool["file"].toString()},
                                            {"module", tool["module"].toString()}});
                }
                return list;
            }
            if (method == "Tools.get") {
                const auto id = arguments["id"].toString();
                auto tool = QJsonObject::fromVariantMap(tools->tool(id));
                if (tool.isEmpty()) {
                    *why = tr("No Python tool %1 is in the Analysis Toolbox.").arg(id);
                    return {};
                }
                tool["userWorkspace"] = WorkspaceModel::userFolder();
                return tool;
            }
            *why = tr("Unknown call %1.").arg(method);
            return {};
        });
        // Never the base: the project's environment, else the default, else `default`, which
        // is made from the base on this first use.
        mSession->setEnvironmentResolver([environments, workspaces,
                                          host]() -> PythonSession::Environment {
            QString warning, why;
            const auto name =
                environments->startEnvironment(workspaces->projectEnvironment(), &warning);
            if (!warning.isEmpty())
                host->console()->append(
                    "warning", tr("Python starts in the environment %1: %2.").arg(name, warning));
            if (!environments->prepare(name, &why))
                return {name, {}, tr("the environment %1 cannot be used: %2").arg(name, why)};
            return {name, environments->path(name), {}};
        });
        connect(mSession, &PythonSession::changed, environments,
                [session = mSession.data(), environments]() {
                    if (session->state() == "running")
                        environments->setActiveEnvironment(session->environment());
                });
        // "Python 3.13 · environment <name>" in the status bar (SDK 1.13 IStatusBarItems).
        if (auto *items = qobject_cast<IStatusBarItems *>(host->lifetime()))
            new PythonStatusItem(items, mSession, environments, workspaces, host->lifetime());
        const auto restartId = "ext." + info().id + ".restart";
        connect(environments, &EnvironmentModel::restartNeeded, environments,
                [host, restartId](const QString &reason) {
                    host->console()->append("warning", reason);
                    auto *parent = QApplication::activeModalWidget();
                    auto *box = new QMessageBox(QMessageBox::Information, tr("Restart SWMMVis"),
                                                reason, QMessageBox::Ok,
                                                parent ? parent : host->ui()->mainWindow());
                    box->setObjectName(restartId);
                    box->setInformativeText(
                        tr("Quit SWMMVis and open it again to use the new choice."));
                    box->setAttribute(Qt::WA_DeleteOnClose);
                    box->open();
                });
        auto *runs = new RunController(host, mSession, api, console, host->lifetime());
        runs->setObjectName("ext." + info().id + ".runs");
        runs->setWorkspaces(workspaces);
        // The debugger: breakpoints are the user's (plugin settings); one session at a time.
        auto *breakpoints = new BreakpointModel(host->settings(), host->lifetime());
        breakpoints->setObjectName("ext." + info().id + ".breakpoints");
        auto *debug = new DebugSession(host, console, breakpoints, environments->basePython(),
                                       host->lifetime());
        debug->setObjectName("ext." + info().id + ".debug");
        runs->setDebugSession(debug);
        // A debugged job asks which breakpoints sit inside a callback it sends to the GUI thread.
        api->setBreakpointsSink([breakpoints]() {
            QJsonObject map;
            for (const auto &path : breakpoints->paths()) {
                QJsonArray lines;
                for (const int line : breakpoints->lines(path))
                    lines.append(line);
                map[path] = lines;
            }
            return map;
        });
        const auto runCommand = [host, runs](const QString &text, const QString &tip,
                                             const QString &mode, bool debug = false) {
            auto *action = new QAction(text, host->lifetime());
            action->setToolTip(tip);
            connect(action, &QAction::triggered, runs, [host, runs, mode, debug]() {
                const auto path =
                    QFileDialog::getOpenFileName(host->ui()->mainWindow(), tr("Run Python Script"),
                                                 {}, tr("Python files (*.py)"));
                if (!path.isEmpty())
                    runs->start(path, mode, {}, debug);
            });
            return action;
        };
        auto *job =
            runCommand(tr("Run Script"),
                       tr("Run a Python file on a worker; it edits models with inst.apply"), "job");
        auto *interactive = runCommand(
            tr("Run Interactive"),
            tr("Run a Python file on the GUI thread; it can read and edit the open models. "
               "SWMMVis waits for it and Stop cannot interrupt it, so use Run Script for "
               "anything long"),
            "interactive");
        auto *isolated =
            runCommand(tr("Run Isolated"),
                       tr("Run a Python file in its own process on a model snapshot"), "isolated");
        auto *debugJob = runCommand(
            tr("Debug"), tr("Run a Python file on a worker and pause at its breakpoints"), "job",
            true);
        auto *debugIsolated = runCommand(
            tr("Debug Isolated"),
            tr("Run a Python file in its own process on a model snapshot and pause at breakpoints"),
            "isolated", true);
        auto *documents = new DocumentRegistry(host->lifetime());
        documents->setObjectName("ext." + info().id + ".documents");
        auto *language = new LanguageClient(workspaces, environments, console, host->lifetime());
        language->setObjectName("ext." + info().id + ".language");
        auto *editor = new EditorController(host, documents, runs, workspaces, mSession, console,
                                            language, "ext." + info().id, host->lifetime());
        editor->setDebugger(breakpoints, debug);
        mParticipants->setServices(workspaces, mSession);
        tools->setPanelFactory([tools, runs, editor, host, participants = mParticipants.data(),
                                prefix = "ext." + info().id](const QString &id) -> QWidget * {
            auto *panel = new ToolPanel(id, tools, runs, editor, host, prefix);
            panel->setParticipants(participants);
            return panel;
        });
        // Unsaved script text is never lost to a close without asking (G-0017).
        editor->installCloseGuard(host->ui()->mainWindow());
        mEditor = editor;
        auto *open = new QAction(tr("Open Script"), host->lifetime());
        open->setToolTip(tr("Open a Python file in an editor tab"));
        open->setIcon(automationIcon(AutomationIcon::OpenScript));
        connect(open, &QAction::triggered, editor, [host, editor]() {
            const auto path = QFileDialog::getOpenFileName(
                host->ui()->mainWindow(), tr("Open Python Script"), {}, tr("Python files (*.py)"));
            if (!path.isEmpty())
                editor->open(path);
        });
        auto *newTool = new QAction(tr("New Tool"), host->lifetime());
        newTool->setToolTip(tr("Make a Python tool for the Analysis Toolbox from a template"));
        newTool->setIcon(automationIcon(AutomationIcon::NewTool));
        connect(newTool, &QAction::triggered, editor, [host, editor]() {
            bool ok = false;
            const auto title = QInputDialog::getText(host->ui()->mainWindow(), tr("New Tool"),
                                                     tr("Title:"), QLineEdit::Normal, {}, &ok);
            if (ok && !title.trimmed().isEmpty())
                editor->newTool(title);
        });
        auto *newCoupling = new QAction(tr("New Coupling Run"), host->lifetime());
        newCoupling->setToolTip(
            tr("Make a coupling run in the workspace from a template SWMMVis ships"));
        newCoupling->setIcon(automationIcon(AutomationIcon::NewCoupling));
        connect(newCoupling, &QAction::triggered, editor, [host, editor]() {
            QStringList titles, files;
            for (const auto &value : editor->couplingTemplates()) {
                titles << value.toMap()["title"].toString();
                files << value.toMap()["file"].toString();
            }
            bool ok = false;
            const auto title =
                QInputDialog::getItem(host->ui()->mainWindow(), tr("New Coupling Run"),
                                      tr("Template:"), titles, 0, false, &ok);
            if (!ok || title.isEmpty())
                return;
            const auto name =
                QInputDialog::getText(host->ui()->mainWindow(), tr("New Coupling Run"), tr("Name:"),
                                      QLineEdit::Normal, title, &ok);
            if (ok && !name.trimmed().isEmpty())
                editor->newCoupling(files.value(titles.indexOf(title)), name);
        });
        auto *stop = new QAction(tr("Stop"), host->lifetime());
        stop->setToolTip(tr("Stop the running script"));
        stop->setEnabled(false);
        connect(stop, &QAction::triggered, runs, &RunController::stop);
        const auto enableRuns = [runs, debug, stop, job, interactive, isolated, debugJob,
                                 debugIsolated]() {
            const bool idle = runs->state() == "idle";
            stop->setEnabled(runs->state() == "running" && runs->mode() != "interactive");
            for (auto *action : {job, interactive, isolated})
                action->setEnabled(idle);
            for (auto *action : {debugJob, debugIsolated})
                action->setEnabled(idle && debug->state() == "idle");
        };
        connect(runs, &RunController::changed, stop, enableRuns);
        connect(debug, &DebugSession::changed, stop, enableRuns);
        // Panels: show and raise a dock. The SDK shows only the plugin's own docks, so the
        // Analysis Toolbox is found by the host's object name; the button is off without it.
        const auto panel = [host](const QString &text, const QString &tip, AutomationIcon icon,
                                  const std::function<void()> &show) {
            auto *action = new QAction(text, host->lifetime());
            action->setToolTip(tip);
            action->setIcon(automationIcon(icon));
            connect(action, &QAction::triggered, host->lifetime(), show);
            return action;
        };
        auto *showWorkspace =
            panel(tr("Workspace"), tr("Show the Workspace panel"), AutomationIcon::Workspace,
                  [host]() { host->ui()->showDock("workspace"); });
        auto *showConsole =
            panel(tr("Python Console"), tr("Show the Python Console"), AutomationIcon::Console,
                  [host]() { host->ui()->showDock("console"); });
        const auto toolbox = [host]() {
            return host->ui()->mainWindow()->findChild<QDockWidget *>("dockWidgetAnalysisToolBox");
        };
        auto *showToolbox = panel(tr("Analysis Toolbox"), tr("Show the Analysis Toolbox"),
                                  AutomationIcon::Toolbox, [toolbox]() {
                                      if (auto *dock = toolbox()) {
                                          dock->show();
                                          dock->raise();
                                      }
                                  });
        showToolbox->setEnabled(toolbox() != nullptr);
        // The run commands stay registered (command palette, shortcuts); the editor and the
        // Workspace dock show them, so the ribbon does not (the design mockup, A1).
        const RibbonTabSpec tab{
            "automation",
            tr("Automation"),
            false,
            {{tr("Python"), {"check"}},
             {tr("Scripts and tools"), {"open-script", "new-tool", "new-coupling"}},
             {tr("Panels"), {"show-workspace", "show-console", "show-toolbox"}}}};
        if (!host->ui()->registerAction("check", check) ||
            !host->ui()->registerAction("show-workspace", showWorkspace) ||
            !host->ui()->registerAction("show-console", showConsole) ||
            !host->ui()->registerAction("show-toolbox", showToolbox) ||
            !host->ui()->registerAction("open-script", open) ||
            !host->ui()->registerAction("new-tool", newTool) ||
            !host->ui()->registerAction("new-coupling", newCoupling) ||
            !host->ui()->registerAction("run-script", job) ||
            !host->ui()->registerAction("run-interactive", interactive) ||
            !host->ui()->registerAction("run-isolated", isolated) ||
            !host->ui()->registerAction("debug-job", debugJob) ||
            !host->ui()->registerAction("debug-isolated", debugIsolated) ||
            !host->ui()->registerAction("stop", stop) || !host->ui()->registerRibbonTab(tab)) {
            if (error)
                *error = tr("The Automation commands could not be registered.");
            return false;
        }
        mConsoleFactory = std::make_unique<ConsolePanelFactory>(console, mSession,
                                                                "ext." + info().id + ".console");
        if (!host->ui()->registerDockPanelFactory(mConsoleFactory.get())) {
            if (error)
                *error = tr("The Python Console could not be registered.");
            return false;
        }
        mEditorFactory = std::make_unique<EditorViewFactory>(editor);
        if (!host->ui()->registerDocumentViewFactory(mEditorFactory.get())) {
            if (error)
                *error = tr("The editor could not be registered.");
            return false;
        }
        mWorkspaceFactory = std::make_unique<WorkspacePanelFactory>(
            workspaces, environmentJobs, runs, mSession, editor, "ext." + info().id + ".workspace");
        mWorkspaceFactory->setParticipants(mParticipants);
        if (!host->ui()->registerDockPanelFactory(mWorkspaceFactory.get())) {
            if (error)
                *error = tr("The Workspace dock could not be registered.");
            return false;
        }
        mDebugFactory = std::make_unique<DebugPanelFactory>(debug, "ext." + info().id);
        if (!host->ui()->registerDockPanelFactory(mDebugFactory.get())) {
            if (error)
                *error = tr("The Debug dock could not be registered.");
            return false;
        }
        // Hidden until a session pauses; the panel shows it then and hides it at the end.
        if (auto *window = host->ui()->mainWindow())
            if (auto *dock = window->findChild<QDockWidget *>("ext." + info().id + ".debugger"))
                dock->hide();
        mPreferences = std::make_unique<EnvironmentPreferencesFactory>(
            environments, environmentJobs, "ext." + info().id);
        if (!host->ui()->registerPreferencesPage(mPreferences.get())) {
            if (error)
                *error = tr("Preferences ▸ Python could not be registered.");
            return false;
        }
        mEditorPreferences = std::make_unique<EditorPreferencesFactory>("ext." + info().id);
        if (!host->ui()->registerPreferencesPage(mEditorPreferences.get())) {
            if (error)
                *error = tr("Preferences ▸ Python editor could not be registered.");
            return false;
        }
        // Python extensions (package 2d): read from the environment Python starts in, and set up
        // now when any is enabled, so their docks and pages exist before children() is read.
        mExtensions = new PythonExtensions(
            host, mSession,
            [environmentFolder, environments]() {
                QStringList sites;
                if (const auto folder = environmentFolder(); !folder.isEmpty())
                    sites << folder + "/" SWMMVIS_SITE_RELATIVE;
                sites << environments->pythonHome() + "/" SWMMVIS_SITE_RELATIVE;
                return sites;
            },
            host->lifetime());
        mExtensions->setObjectName("ext." + info().id + ".extensions");
        mSession->setExtensions(mExtensions);
        api->setExtensions(mExtensions);
        host->ui()->registerPreferencesPage(mExtensions->preferencesPage());
        mExtensions->discover();
        mExtensions->activate();
        runs->recoverCrashedRun();
        const auto missing = layout.missing();
        if (!missing.isEmpty())
            host->console()->append("warning", tr("The bundled Python runtime is incomplete; "
                                                  "missing: %1")
                                                   .arg(missing.join(", ")));
        return true;
    }
    /** @brief Stop Python from calling into this plugin before it unloads. */
    void shutdown() override
    {
        if (mEditor)
            mEditor->installCloseGuard(nullptr);
        // Before Python is detached: ending a registration releases its Python reference.
        if (mExtensions)
            mExtensions->shutdown();
        if (mParticipants)
            mParticipants->detachAll();
        if (mSession)
            mSession->detach();
    }
    /** @brief One child per Python tool package found at load (the host asks once). */
    QList<ExtensionInfo> children() const override
    {
        QList<ExtensionInfo> list;
        for (const auto &item : mTools ? mTools->packages() : QVariantList()) {
            const auto package = item.toMap();
            ExtensionInfo child;
            child.id = info().id + "." + package["slug"].toString();
            child.caption = package["distribution"].toString();
            child.description =
                tr("Python tools from %1").arg(package["modules"].toStringList().join(", "));
            child.version = package["version"].toString();
            child.licenseType = package["license"].toString();
            child.tags = {"python", "tools"};
            list << child;
        }
        if (mExtensions)
            list += mExtensions->children(info().id);
        return list;
    }
    QStringList contributions() const override
    {
        return {"ribbon", "dock", "document-view", "preferences", "toolbox"};
    }

private:
    QPointer<PythonSession> mSession;
    QPointer<EditorController> mEditor;
    QPointer<Participants> mParticipants;
    QPointer<PythonExtensions> mExtensions;
    std::unique_ptr<ConsolePanelFactory> mConsoleFactory; ///< Borrowed by the host.
    std::unique_ptr<EditorViewFactory> mEditorFactory;    ///< Borrowed by the host.
    std::unique_ptr<WorkspacePanelFactory> mWorkspaceFactory;    ///< Borrowed by the host.
    std::unique_ptr<DebugPanelFactory> mDebugFactory;            ///< Borrowed by the host.
    std::unique_ptr<EnvironmentPreferencesFactory> mPreferences; ///< Borrowed by the host.
    std::unique_ptr<EditorPreferencesFactory> mEditorPreferences; ///< Borrowed by the host.
    QPointer<ToolCatalog> mTools;
};

#include "Extension.moc"
