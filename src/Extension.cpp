/**
 * @file Extension.cpp
 * @brief SWMMVis Automation: Python scripting for SWMMVis, built against the installed SDK only.
 * @details Registers commands on an Automation ribbon tab. "Check Python" starts the bundled
 * interpreter if needed, checks that Python uses the application's own engine, and has Python
 * print `openswmm.engine.abi_tag()` to this plugin's Output. "Run Script" runs a Python file as a
 * job, "Run Interactive" on the GUI thread and "Run Isolated" in a child process; "Stop" stops a
 * job or isolated run. The "Python Console" dock shows each run's output and has a REPL. Loading
 * the plugin loads no Python.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "ConsoleModel.hpp"
#include "ConsolePanel.hpp"
#include "HostApi.hpp"
#include "PythonSession.hpp"
#include "RunController.hpp"
#include "RuntimeLayout.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IGuiExtension.hpp>

#include <QAction>
#include <QFileDialog>
#include <QPointer>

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
        const auto layout =
            RuntimeLayout::beside(currentLibraryPath(), QStringLiteral(SWMMVIS_LIBPYTHON_RELATIVE),
                                  QStringLiteral(SWMMVIS_BRIDGE_FILE_NAME));
        auto *api = new HostApi(host, host->lifetime());
        mSession = new PythonSession(layout, host->manifest().engineAbiTag, host->console(), api,
                                     host->lifetime());
        mSession->setObjectName("ext." + info().id + ".session");
        auto *check = new QAction(tr("Check Python"), host->lifetime());
        check->setToolTip(tr("Start Python if needed and print the engine ABI tag to Output"));
        connect(check, &QAction::triggered, mSession, &PythonSession::printEngineAbiTag);
        auto *console = new ConsoleModel(host->lifetime());
        console->setObjectName("ext." + info().id + ".console.model");
        api->setConsoleSink([console](const QString &method, const QJsonObject &arguments) {
            if (method == "Console.write")
                console->append(arguments["channel"].toString(), arguments["text"].toString());
            else if (method == "Console.prompt")
                console->setMore(arguments["more"].toBool());
        });
        auto *runs = new RunController(host, mSession, api, console, host->lifetime());
        runs->setObjectName("ext." + info().id + ".runs");
        const auto runCommand = [host, runs](const QString &text, const QString &tip,
                                             const QString &mode) {
            auto *action = new QAction(text, host->lifetime());
            action->setToolTip(tip);
            connect(action, &QAction::triggered, runs, [host, runs, mode]() {
                const auto path =
                    QFileDialog::getOpenFileName(host->ui()->mainWindow(), tr("Run Python Script"),
                                                 {}, tr("Python files (*.py)"));
                if (!path.isEmpty())
                    runs->start(path, mode);
            });
            return action;
        };
        auto *job =
            runCommand(tr("Run Script"),
                       tr("Run a Python file on a worker; it edits models with inst.apply"), "job");
        auto *interactive = runCommand(
            tr("Run Interactive"),
            tr("Run a Python file on the GUI thread; it can read and edit the open models"),
            "interactive");
        auto *isolated =
            runCommand(tr("Run Isolated"),
                       tr("Run a Python file in its own process on a model snapshot"), "isolated");
        auto *stop = new QAction(tr("Stop"), host->lifetime());
        stop->setToolTip(tr("Stop the running script"));
        stop->setEnabled(false);
        connect(stop, &QAction::triggered, runs, &RunController::stop);
        connect(runs, &RunController::changed, stop, [runs, stop, job, interactive, isolated]() {
            const bool idle = runs->state() == "idle";
            stop->setEnabled(runs->state() == "running" && runs->mode() != "interactive");
            for (auto *action : {job, interactive, isolated})
                action->setEnabled(idle);
        });
        const RibbonTabSpec tab{
            "automation",
            tr("Automation"),
            false,
            {{tr("Python"), {"check", "run-script", "run-interactive", "run-isolated", "stop"}}}};
        if (!host->ui()->registerAction("check", check) ||
            !host->ui()->registerAction("run-script", job) ||
            !host->ui()->registerAction("run-interactive", interactive) ||
            !host->ui()->registerAction("run-isolated", isolated) ||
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
        if (mSession)
            mSession->detach();
    }
    QStringList contributions() const override { return {"ribbon", "dock"}; }

private:
    QPointer<PythonSession> mSession;
    std::unique_ptr<ConsolePanelFactory> mConsoleFactory; ///< Borrowed by the host.
};

#include "Extension.moc"
