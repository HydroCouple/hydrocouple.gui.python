/**
 * @file ToolCatalog.hpp
 * @brief Python tools in the Analysis Toolbox: found by their syntax tree, registered, and kept in
 * step with their files.
 * @details objectName `ext.<id>.tools`; the single source of the plugin's tools. Its sources are
 * the `tools/` folders (top-level `.py` files) of trusted workspaces, and tool packages; an
 * untrusted workspace is not read at all. A tool package is a distribution, installed in the
 * environment Python runs in (or will start in) or in the base, whose `entry_points.txt` names
 * modules under `[swmmvis.tools]`; the entry points and the modules' files are found by reading
 * dist-info text, at once and without running anything. A source's files are read by
 * `swmmvis._toolscan` in a child process of the base runtime's Python, which parses them and runs
 * none of their code, so Python in SWMMVis does not start for it. A source without Python files
 * starts no process.
 *
 * Each tool gets the id `py.<source>.<tool id>`: the source is the workspace name's slug (`user`
 * for the user workspace), or the distribution's normalized name (`-2`, `-3` for a repeated
 * slug). A package's tools carry their `module`. Each tool gets one command registered under
 * that id and an Analysis Toolbox entry under "Python tools" › workspace or package › toolset. The
 * toolbox creates a tool's panel, through the panel factory, only when the tool is first opened.
 *
 * Each coupling run configuration of a trusted workspace is a tool too, under "Python tools" ›
 * Coupling, with its configuration's `tool` id, `kind` `coupling`, no parameters and its
 * `configuration`; its panel's Run starts the coupling run.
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
    /** @brief Reads files as `swmmvis._toolscan` does: answers `{"files": {path: {"tools": [...],
     * "errors": [...]}}}` for the files given. */
    using Scanner = std::function<QJsonObject(const QStringList &files)>;
    /** @brief Create the catalog and read the trusted workspaces' tools and the tool packages.
     * All pointers are borrowed and outlive it. @param[in] environmentFolder The folder of the
     * environment Python runs in, or will start in; empty for the base. @param[in] parent Owner.
     * @param[in] scanner Reads the files at once, in place of `swmmvis._toolscan` in a child
     * process; for tests. */
    ToolCatalog(OpenSWMM::Sdk::ExtensionHost *host, WorkspaceModel *workspaces,
                EnvironmentModel *environments, std::function<QString()> environmentFolder,
                QObject *parent = nullptr, Scanner scanner = {});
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
    /** @brief The tool packages: maps of `slug`, `distribution`, `version`, `license` and
     * `modules`. */
    QVariantList packages() const;
    /** @brief Find the sources again: trusted workspaces and tool packages. */
    void updateSources();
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
        bool package = false;
        QString slug;         ///< The id's source part.
        QString title;        ///< The toolbox folder's caption: the workspace's name.
        QStringList reported; ///< Errors already in Output.
        QProcess *scan = nullptr;
        bool again = false; ///< Read again when the running scan ends.
        QTimer *timer = nullptr;
        // A package's:
        QStringList files;               ///< Its modules' files.
        QHash<QString, QString> modules; ///< File -> module name.
        QString version;
        QString license;
    };
    struct Entry {
        QString folder; ///< Its source's workspace folder.
        QVariantMap tool;
        QAction *action = nullptr;
    };
    void updateCouplings();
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
    std::function<QString()> mEnvironmentFolder;
    bool mToldNoToolbox = false;
    std::function<QWidget *(const QString &)> mPanelFactory;
    Scanner mScanner;
};
}
