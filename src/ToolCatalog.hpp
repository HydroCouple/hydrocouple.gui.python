/**
 * @file ToolCatalog.hpp
 * @brief Python tools in the Analysis Toolbox: found by their syntax tree, registered, and kept in
 * step with their files.
 * @details objectName `ext.<id>.tools`; the single source of the plugin's tools. Its sources are
 * the `tools/` folders (top-level `.py` files) of trusted workspaces; an untrusted workspace is not
 * read at all. A source's files are read by `swmmvis._toolscan` in a child process of the base
 * runtime's Python, which parses them and runs none of their code, so Python in SWMMVis does not
 * start for it. A source without Python files starts no process.
 *
 * Each tool gets the id `py.<source>.<tool id>`: the source is the workspace name's slug (`user`
 * for the user workspace; `-2`, `-3` for a repeated slug). It gets one command registered under
 * that id and an Analysis Toolbox entry under "Python tools" › workspace name › its toolset. The
 * toolbox creates a tool's panel, through the panel factory, only when the tool is first opened.
 *
 * A QFileSystemWatcher reads a source again 200 ms after its folder or files change. A changed
 * title, description or parameter list updates the tool in place (toolChanged()); changed tags or
 * toolset register it again, which closes an open panel. Distrusting or removing a workspace
 * unregisters its tools. A tool that cannot be read is not registered, and Output says why, at
 * its file and line, once per distinct error.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class QAction;
class QFileSystemWatcher;
class QProcess;
class QTimer;
class QWidget;

namespace OpenSWMM::Sdk
{
class ExtensionHost;
}

namespace SwmmvisAutomation
{
class EnvironmentModel;
class WorkspaceModel;

/** @brief The plugin's Python tools and their toolbox registrations; GUI thread. */
class ToolCatalog final : public QObject
{
    Q_OBJECT
public:
    /** @brief Create the catalog and read the trusted workspaces' tools. All pointers are
     * borrowed and outlive it. @param[in] parent Owner. */
    ToolCatalog(OpenSWMM::Sdk::ExtensionHost *host, WorkspaceModel *workspaces,
                EnvironmentModel *environments, QObject *parent = nullptr);
    ~ToolCatalog() override;
    /** @brief The registered tools, by id: maps of `id`, `localId`, `source`, `sourceTitle`,
     * `workspace`, `file`, `line`, `function`, `title`, `description`, `toolset`, `tags`,
     * `isolated`, `validate` and `parameters` (as `swmmvis._toolscan` describes them). */
    Q_INVOKABLE QVariantList tools() const;
    /** @brief Tools that could not be read: maps of `file`, `line`, `function`, `message`. */
    Q_INVOKABLE QVariantList errors() const;
    /** @brief Read every source again. */
    Q_INVOKABLE void rescan();
    /** @brief One tool as tools() lists it; empty when there is none. */
    QVariantMap tool(const QString &id) const;
    /** @brief How a tool's panel is made, on the tool's first opening; without one, opening a
     * tool is refused. @param[in] factory Called with the tool's id; returns the new panel. */
    void setPanelFactory(std::function<QWidget *(const QString &id)> factory)
    {
        mPanelFactory = std::move(factory);
    }

signals:
    /** @brief Tools or errors changed. */
    void changed();
    /** @brief A registered tool's title, description or parameters changed in place. */
    void toolChanged(const QString &id);

private:
    struct Source {
        QString slug;         ///< The id's source part.
        QString title;        ///< The toolbox folder's caption: the workspace's name.
        QStringList reported; ///< Errors already in Output.
        QProcess *scan = nullptr;
        bool again = false; ///< Read again when the running scan ends.
        QTimer *timer = nullptr;
    };
    struct Entry {
        QString folder; ///< Its source's workspace folder.
        QVariantMap tool;
        QAction *action = nullptr;
    };
    void updateSources();
    void dropSource(const QString &folder);
    void watch(const QString &folder);
    void pathChanged(const QString &path);
    void scan(const QString &folder);
    void apply(const QString &folder, const QJsonObject &files);
    void registerTool(const QString &folder, const QVariantMap &tool);
    void unregisterTool(const QString &id);
    void warn(const QString &text, const QString &file, int line);

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    WorkspaceModel *mWorkspaces = nullptr;
    EnvironmentModel *mEnvironments = nullptr;
    QFileSystemWatcher *mWatcher = nullptr;
    QHash<QString, Source> mSources;      ///< By workspace folder.
    QMap<QString, Entry> mTools;          ///< By tool id.
    QHash<QString, QVariantList> mErrors; ///< By workspace folder.
    bool mToldNoToolbox = false;
    std::function<QWidget *(const QString &)> mPanelFactory;
};
}
