/**
 * @file driver.cpp
 * @brief Test extension that drives SWMMVis Automation inside the real application.
 * @details Loaded beside the plugin by run_app_test.cmake. After the event loop starts it records
 * the loaded images, triggers the plugin's "Check Python" command twice, reads the plugin's
 * session state and Output pane, writes report.json and exits the application. Image counting is
 * its own code, not the plugin's. Only the installed SDK and Qt are used.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include <sdk/ExtensionHost.hpp>
#include <sdk/IGuiExtension.hpp>

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPlainTextEdit>
#include <QTimer>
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

    ExtensionHost *mHost = nullptr;
    QJsonObject mReport;
};

#include "driver.moc"
