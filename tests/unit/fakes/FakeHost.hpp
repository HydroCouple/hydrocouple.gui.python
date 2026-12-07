/**
 * @file FakeHost.hpp
 * @brief An ExtensionHost for unit tests, with the services the plugin's models call: commands,
 * Output, settings, the Analysis Toolbox, open projects and notifications.
 * @details Each fake records what the plugin asked of it, for the test to read. Services the
 * models never call return null. List this header in a test's sources so AUTOMOC sees FakeToolbox.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include "FakeSettings.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IToolbox.hpp>

#include <QCoreApplication>
#include <QMap>
#include <QPointer>

namespace SwmmvisAutomation::Testing
{
/** @brief Commands by id, as the host's action registry refuses a repeated id. */
class FakeUiHost final : public OpenSWMM::Sdk::IUiHost
{
public:
    bool registerAction(const QString &id, QAction *action) override
    {
        if (actions.contains(id))
            return false;
        actions.insert(id, action);
        return true;
    }
    void unregisterAction(const QString &id) override { actions.remove(id); }
    bool registerRibbonTab(const OpenSWMM::Sdk::RibbonTabSpec &) override { return true; }
    void unregisterRibbonTab(const QString &) override {}
    bool registerDockPanelFactory(OpenSWMM::Sdk::IDockPanelFactory *) override { return true; }
    void unregisterDockPanelFactory(const QString &) override {}
    bool registerDocumentViewFactory(OpenSWMM::Sdk::IDocumentViewFactory *) override
    {
        return true;
    }
    void unregisterDocumentViewFactory(const QString &) override {}
    QWidget *openDocumentView(const QString &, OpenSWMM::Sdk::IModelInstance *) override
    {
        return nullptr;
    }
    bool registerPreferencesPage(OpenSWMM::Sdk::IPreferencesPageFactory *) override { return true; }
    void unregisterPreferencesPage(const QString &) override {}
    void showDock(const QString &) override {}
    void statusMessage(const QString &, int) override {}
    void message(const QString &, const QString &) override {}
    void postToMainThread(std::function<void()> callback) override
    {
        QMetaObject::invokeMethod(QCoreApplication::instance(), std::move(callback),
                                  Qt::QueuedConnection);
    }
    QWidget *mainWindow() const override { return nullptr; }

    QMap<QString, QPointer<QAction>> actions; ///< Registered commands by id.
};

/** @brief Output lines, kept in order. */
class FakeConsole final : public OpenSWMM::Sdk::IConsole
{
public:
    /** @brief One line of Output. */
    struct Line {
        QString level;
        QString text;
        QString path; ///< Empty for a line without a location.
        int line = 0;
    };
    void append(const QString &level, const QString &text) override
    {
        lines.append({level, text, {}, 0});
    }
    void clear() override { lines.clear(); }
    void appendLocation(const QString &level, const QString &text, const QString &path,
                        int line) override
    {
        lines.append({level, text, path, line});
    }
    void setLocationHandler(QObject *, std::function<void(const QString &, int)>) override {}

    QList<Line> lines; ///< Everything written, oldest first.
};

/** @brief The Analysis Toolbox: tools by id, as the host refuses a repeated id. */
class FakeToolbox final : public QObject, public OpenSWMM::Sdk::IToolbox
{
    Q_OBJECT
    Q_INTERFACES(OpenSWMM::Sdk::IToolbox)
public:
    bool registerTool(const OpenSWMM::Sdk::ToolSpec &spec, QObject *,
                      std::function<QWidget *(OpenSWMM::Sdk::ExtensionHost *)>,
                      QString *error = nullptr) override
    {
        if (tools.contains(spec.id)) {
            if (error)
                *error = QStringLiteral("the id %1 is already registered").arg(spec.id);
            return false;
        }
        tools.insert(spec.id, spec);
        ++registrations;
        return true;
    }
    void unregisterTool(const QString &id) override { tools.remove(id); }
    bool openTool(const QString &, QString * = nullptr) override { return false; }

    QMap<QString, OpenSWMM::Sdk::ToolSpec> tools; ///< Registered tools by id.
    int registrations = 0;                        ///< Successful registerTool() calls.
};

/** @brief The host: services above, the open projects a test lists, and notifications. */
class FakeHost final : public OpenSWMM::Sdk::ExtensionHost
{
public:
    OpenSWMM::Sdk::CompatibilityManifest manifest() const override { return {}; }
    QString pluginId() const override { return QStringLiteral("swmmvis.python"); }
    QObject *lifetime() const override { return lifetimeObject; }
    QList<OpenSWMM::Sdk::IProject *> projects() const override { return openProjects; }
    OpenSWMM::Sdk::IProject *activeProject() const override
    {
        return openProjects.isEmpty() ? nullptr : openProjects.first();
    }
    QList<OpenSWMM::Sdk::IModelInstance *> instances() const override { return {}; }
    OpenSWMM::Sdk::IModelInstance *activeInstance() const override { return nullptr; }
    OpenSWMM::Sdk::IUiHost *ui() override { return &uiHost; }
    OpenSWMM::Sdk::ISettings *settings() override { return &pluginSettings; }
    OpenSWMM::Sdk::IConsole *console() override { return &output; }
    OpenSWMM::Sdk::INetworkPolicy *network() override { return nullptr; }
    OpenSWMM::Sdk::IRunRegistry *runRegistry() override { return nullptr; }
    OpenSWMM::Sdk::IPlotService *plots() override { return nullptr; }
    OpenSWMM::Sdk::IDialogs *dialogs() override { return nullptr; }
    bool isDark() const override { return false; }
    QColor themeColor(QPalette::ColorRole) const override { return {}; }
    QMetaObject::Connection
    observe(QObject *context,
            std::function<void(const QString &event, const QVariantMap &data)> callback) override
    {
        observers.append({context, std::move(callback)});
        return {};
    }
    OpenSWMM::Sdk::IJob *runJob(const QString &, std::function<void(OpenSWMM::Sdk::IJobContext &)>,
                                std::function<void(bool, const QString &)>) override
    {
        return nullptr;
    }
    void prepareShutdown() override {}

    /** @brief Deliver @p event to every observer whose context is alive, as the host does. */
    void notify(const QString &event, const QVariantMap &data = {})
    {
        for (const auto &observer : observers)
            if (observer.context)
                observer.callback(event, data);
    }

    FakeUiHost uiHost;
    FakeConsole output;
    FakeSettings pluginSettings;
    FakeToolbox toolbox;
    QObject *lifetimeObject = &toolbox; ///< Set to a plain QObject for a host without a toolbox.
    QList<OpenSWMM::Sdk::IProject *> openProjects;

private:
    struct Observer {
        QPointer<QObject> context;
        std::function<void(const QString &, const QVariantMap &)> callback;
    };
    QList<Observer> observers;
};
}
