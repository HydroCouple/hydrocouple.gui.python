/**
 * @file Extension.cpp
 * @brief SWMMVis Automation: Python scripting for SWMMVis, built against the installed SDK only.
 * @details Registers two commands on an Automation ribbon tab. "Check Python" starts the bundled
 * interpreter if needed, checks that Python uses the application's own engine, and has Python
 * print `openswmm.engine.abi_tag()` to this plugin's Output. "Run Script" runs a Python file on
 * the GUI thread with `swmmvis` available. Loading the plugin loads no Python.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "HostApi.hpp"
#include "PythonSession.hpp"
#include "RuntimeLayout.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IGuiExtension.hpp>

#include <QAction>
#include <QFileDialog>
#include <QPointer>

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
        auto *run = new QAction(tr("Run Script"), host->lifetime());
        run->setToolTip(tr("Run a Python file in SWMMVis; it can read and edit the open models"));
        connect(run, &QAction::triggered, mSession, [host, session = mSession]() {
            const auto path = QFileDialog::getOpenFileName(
                host->ui()->mainWindow(), tr("Run Python Script"), {}, tr("Python files (*.py)"));
            if (!path.isEmpty() && session)
                session->runFile(path);
        });
        const RibbonTabSpec tab{
            "automation", tr("Automation"), false, {{tr("Python"), {"check", "run-script"}}}};
        if (!host->ui()->registerAction("check", check) ||
            !host->ui()->registerAction("run-script", run) || !host->ui()->registerRibbonTab(tab)) {
            if (error)
                *error = tr("The Automation commands could not be registered.");
            return false;
        }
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
    QStringList contributions() const override { return {"ribbon"}; }

private:
    QPointer<PythonSession> mSession;
};

#include "Extension.moc"
