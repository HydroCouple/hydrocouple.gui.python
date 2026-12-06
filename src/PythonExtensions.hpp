/**
 * @file PythonExtensions.hpp
 * @brief Python extensions (package 2d): discovery, the disabled list, loading at start, and the
 * C++ proxies that put their PySide6 contributions into SWMMVis's window.
 * @details An extension is a `[swmmvis.extensions]` entry point (`name = module:Class`) of a
 * distribution in the environment Python starts in, or the base; it is read from dist-info text
 * without Python. When at least one is enabled, Python starts during the plugin's initialize()
 * and `swmmvis.ui._load()` sets each one up. Its contributions come back through
 * `_swmmvis.register_ui()`: actions and ribbon tabs are registered directly; docks and preferences
 * pages through proxies that ask Python for their widgets; selection callbacks are called when the
 * active model's selection changes. Everything is on the GUI thread.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once

#include "bridge/swmmvis_bridge.h"

#include <sdk/IGuiExtension.hpp>

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QStringList>

#include <functional>
#include <memory>
#include <vector>

namespace OpenSWMM::Sdk
{
class ExtensionHost;
class IDockPanelFactory;
class IPreferencesPageFactory;
}

namespace SwmmvisAutomation
{
class PythonSession;

/** @brief The plugin's Python extensions; GUI thread. */
class PythonExtensions final : public QObject
{
    Q_OBJECT
public:
    /** @param[in] host Borrowed host. @param[in] session Python. @param[in] sites The
     * site-packages folders to read, environment first. @param[in] parent Owner. */
    PythonExtensions(OpenSWMM::Sdk::ExtensionHost *host, PythonSession *session,
                     std::function<QStringList()> sites, QObject *parent = nullptr);
    ~PythonExtensions() override;
    /** @brief The bridge functions that call and release Python objects, once Python started. */
    void setBridge(swmmvis_bridge_object_call_fn call, swmmvis_bridge_object_release_fn release);
    /** @brief Read the extensions from the sites, and the disabled list from the settings. */
    void discover();
    /** @brief Start Python and set up the enabled extensions, if any. Call once, from the
     * plugin's initialize(). */
    void activate();
    /** @return Every discovered extension's name. */
    Q_INVOKABLE QStringList names() const;
    /** @return `loaded`, `failed: <reason>`, `disabled`, `not loaded`, or empty if unknown. */
    Q_INVOKABLE QString status(const QString &name) const;
    /** @return The disabled names, from the plugin's settings. */
    Q_INVOKABLE QStringList disabled() const;
    /** @brief Enable or disable an extension from the next start. */
    Q_INVOKABLE void setEnabled(const QString &name, bool enabled);
    /** @return One Plugins-dialog child per extension. @param[in] pluginId This plugin's id. */
    QList<OpenSWMM::Sdk::ExtensionInfo> children(const QString &pluginId) const;
    /** @brief `_swmmvis.register_ui(kind, object, spec)`. @param[in] python New reference, owned
     * on success. @param[out] reply `{"result": …}` or the reason. @return True when registered. */
    bool registerUi(const QString &kind, void *python, const QByteArray &spec, QByteArray *reply);
    /** @brief `Ui.status`: what became of an extension while it was set up. */
    void setStatus(const QString &name, const QString &state, const QString &reason);
    /** @brief The plugin's own "Python extensions" page, to register with the host. */
    OpenSWMM::Sdk::IPreferencesPageFactory *preferencesPage() const;
    /** @brief Call a Python object's method. @param[out] ok Whether it returned.
     * @return Its `result` value, or the error text when not ok. */
    QJsonValue callPython(void *object, const QString &method, const QJsonObject &arguments,
                          bool *ok) const;
    /** @brief Release every Python object (plugin shutdown). */
    void shutdown();

signals:
    /** @brief The list or a status changed. */
    void changed();

private:
    struct Entry {
        QString name;
        QString target;
        QString distribution;
        QString version;
        QString license;
        QString state = QStringLiteral("not loaded");
    };
    void onSelectionChanged();

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    QPointer<PythonSession> mSession;
    std::function<QStringList()> mSites;
    swmmvis_bridge_object_call_fn mCall = nullptr;
    swmmvis_bridge_object_release_fn mRelease = nullptr;
    QList<Entry> mEntries;
    std::vector<void *> mObjects; ///< Python references the plugin owns.
    std::vector<void *> mSelectionCallbacks;
    std::vector<std::unique_ptr<OpenSWMM::Sdk::IDockPanelFactory>> mDocks;
    std::vector<std::unique_ptr<OpenSWMM::Sdk::IPreferencesPageFactory>> mPages;
    std::unique_ptr<OpenSWMM::Sdk::IPreferencesPageFactory> mOwnPage;
    bool mSubscribed = false;
};
}
