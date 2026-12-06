/**
 * @file LanguageClient.hpp
 * @brief The editor's language servers: jedi-language-server over stdio, one per workspace.
 * @details A server's process is the base runtime's Python (`-I -B -m swmmvis._lsp`), so nothing
 * installed in an environment can replace the server's own packages. jedi analyzes in the
 * workspace's environment, given as the `workspace.environmentPath` initialization option, so
 * completion sees the base's and that environment's packages. A file outside every workspace uses
 * its folder as the root and the default environment. An untrusted workspace gets no server: the
 * analyzed interpreter imports installed compiled modules to inspect them.
 *
 * The server's environment has no `PYTHONHOME`, `PYTHONPATH` or `PYTHONSTARTUP`, and has
 * `PYTHONDONTWRITEBYTECODE` and `PYTHONNOUSERSITE`, so jedi's inspection subprocess writes no
 * bytecode into the runtime. jedi's caches are in `<application cache>/python/jedi`. The server's
 * diagnostics are off (ruff reports problems). A document is sent whole just before a request,
 * when it changed since it was last sent. Requests from the server get empty answers, and its
 * messages go to the Python Console's `language-server` channel.
 *
 * When a workspace's environment or trust changes, servers that no longer match are shut down; the
 * next request starts a new one.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QVariantList>

#include <functional>

class QProcess;

namespace SwmmvisAutomation
{
class ConsoleModel;
class EnvironmentModel;
class ScriptDocument;
class WorkspaceModel;

/** @brief One jedi-language-server process; GUI thread. */
class LanguageServer final : public QObject
{
    Q_OBJECT
public:
    using Reply = std::function<void(const QJsonValue &result)>;
    /** @brief Start the server. @param[in] root Its workspace folder. @param[in] environment The
     * environment jedi analyzes in. @param[in] environmentPython That environment's `python`.
     * @param[in] basePython The base runtime's `python3`. @param[in] cache jedi's cache folder.
     * @param[in] console Its log channel. @param[in] parent Owner. */
    LanguageServer(QString root, QString environment, QString environmentPython,
                   const QString &basePython, const QString &cache, ConsoleModel *console,
                   QObject *parent = nullptr);
    ~LanguageServer() override;
    QString root() const { return mRoot; }
    QString environment() const { return mEnvironment; }
    QString environmentPython() const { return mEnvironmentPython; }
    /** @brief Send document's text if the server has not seen it as it is now. */
    void sync(ScriptDocument *document);
    /** @brief Send a request; reply gets the result, or null on an error or the server's end. */
    void request(const QString &method, const QJsonObject &params, Reply reply);
    /** @brief Ask the server to end; it is killed if it has not after a second. */
    void shutdown();

signals:
    /** @brief The process ended. */
    void ended();

private:
    void send(const QJsonObject &message);
    void read();
    void handle(const QJsonObject &message);
    void log(const QString &text);

    QString mRoot;
    QString mEnvironment;
    QString mEnvironmentPython;
    ConsoleModel *mConsole = nullptr;
    QProcess *mProcess = nullptr;
    QByteArray mBuffer;
    int mNextId = 1;
    bool mInitialized = false;
    QList<QJsonObject> mQueued; ///< Messages written once initialize has been answered.
    QHash<int, Reply> mPending;
    QHash<QString, int> mVersions;  ///< Document URI → version sent.
    QHash<QString, int> mRevisions; ///< Document URI → QTextDocument revision sent.
};

/** @brief The language servers by workspace; objectName `ext.<id>.language`; GUI thread. */
class LanguageClient final : public QObject
{
    Q_OBJECT
public:
    /** @brief Create the client; servers start on the first request. All pointers are borrowed.
     * @param[in] parent Owner. */
    LanguageClient(WorkspaceModel *workspaces, EnvironmentModel *environments,
                   ConsoleModel *console, QObject *parent = nullptr);
    /** @brief The running servers: maps of `root`, `environment` and `python`. */
    Q_INVOKABLE QVariantList servers() const;
    /** @brief Send a request about document to its server. params gains `textDocument`.
     * @param[out] why Why no server can take it (an untrusted workspace, an unusable
     * environment). @return False when there is no server for document. */
    bool request(ScriptDocument *document, const QString &method, QJsonObject params,
                 LanguageServer::Reply reply, QString *why);
    /** @brief The folder whose server answers for path: its workspace, else its folder. */
    QString rootOf(const QString &path) const;
    /** @brief A file URI's local path, and a local path's file URI. */
    static QString pathOf(const QString &uri);
    static QString uriOf(const QString &path);

private:
    LanguageServer *serverFor(const QString &path, QString *why);
    void prune();

    WorkspaceModel *mWorkspaces = nullptr;
    EnvironmentModel *mEnvironments = nullptr;
    ConsoleModel *mConsole = nullptr;
    QList<QPointer<LanguageServer>> mServers;
};
}
