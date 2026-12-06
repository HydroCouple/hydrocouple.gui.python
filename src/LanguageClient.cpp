/**
 * @file LanguageClient.cpp
 * @brief The editor's language servers; see LanguageClient.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "LanguageClient.hpp"
#include "ConsoleModel.hpp"
#include "EnvironmentModel.hpp"
#include "ScriptDocument.hpp"
#include "WorkspaceModel.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>

#include <utility>

namespace SwmmvisAutomation
{
namespace
{
const char *const logChannel = "language-server";
}

LanguageServer::LanguageServer(QString root, QString environment, QString environmentPython,
                               const QString &basePython, const QString &cache,
                               ConsoleModel *console, QObject *parent)
    : QObject(parent), mRoot(std::move(root)), mEnvironment(std::move(environment)),
      mEnvironmentPython(std::move(environmentPython)), mConsole(console),
      mProcess(new QProcess(this))
{
    auto environmentVariables = QProcessEnvironment::systemEnvironment();
    for (const auto *name : {"PYTHONHOME", "PYTHONPATH", "PYTHONSTARTUP"})
        environmentVariables.remove(name);
    // The server runs with -B; jedi's inspection subprocess of the analyzed interpreter does not.
    environmentVariables.insert("PYTHONDONTWRITEBYTECODE", "1");
    environmentVariables.insert("PYTHONNOUSERSITE", "1");
    mProcess->setProcessEnvironment(environmentVariables);
    mProcess->setProgram(basePython);
    mProcess->setArguments({"-I", "-B", "-m", "swmmvis._lsp", "--cache", cache});
    mProcess->setWorkingDirectory(mRoot);
    connect(mProcess, &QProcess::readyReadStandardOutput, this, &LanguageServer::read);
    connect(mProcess, &QProcess::readyReadStandardError, this, [this]() {
        for (const auto &line : QString::fromUtf8(mProcess->readAllStandardError()).split('\n'))
            if (!line.trimmed().isEmpty())
                log(line);
    });
    connect(mProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        log(tr("The language server did not start: %1").arg(mProcess->errorString()));
        const auto pending = std::exchange(mPending, {});
        for (const auto &reply : pending)
            reply(QJsonValue());
        emit ended();
    });
    connect(mProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        log(tr("The language server for %1 ended (exit code %2).")
                .arg(QDir::toNativeSeparators(mRoot))
                .arg(code));
        const auto pending = std::exchange(mPending, {});
        for (const auto &reply : pending)
            reply(QJsonValue());
        emit ended();
    });
    log(tr("Starting the language server for %1 in the environment %2.")
            .arg(QDir::toNativeSeparators(mRoot), mEnvironment));
    mProcess->start();

    const auto rootUri = LanguageClient::uriOf(mRoot);
    const QJsonObject capabilities{
        {"textDocument",
         QJsonObject{{"synchronization", QJsonObject{{"didSave", false}}},
                     {"completion",
                      QJsonObject{{"completionItem",
                                   QJsonObject{{"snippetSupport", false},
                                               {"documentationFormat", QJsonArray{"plaintext"}}}}}},
                     {"hover", QJsonObject{{"contentFormat", QJsonArray{"markdown", "plaintext"}}}},
                     {"signatureHelp",
                      QJsonObject{{"signatureInformation",
                                   QJsonObject{{"documentationFormat", QJsonArray{"plaintext"}},
                                               {"parameterInformation",
                                                QJsonObject{{"labelOffsetSupport", true}}}}}}},
                     {"definition", QJsonObject{}},
                     {"rename", QJsonObject{{"prepareSupport", false}}}}},
        {"workspace", QJsonObject{{"workspaceEdit", QJsonObject{{"documentChanges", true}}},
                                  {"workspaceFolders", true}}}};
    const QJsonObject options{{"diagnostics", QJsonObject{{"enable", false}}},
                              {"completion", QJsonObject{{"disableSnippets", true}}},
                              {"markupKindPreferred", "markdown"},
                              {"workspace", QJsonObject{{"environmentPath", mEnvironmentPython}}}};
    const QJsonObject initialize{
        {"jsonrpc", "2.0"},
        {"id", mNextId},
        {"method", "initialize"},
        {"params", QJsonObject{{"processId", qint64(QCoreApplication::applicationPid())},
                               {"rootUri", rootUri},
                               {"rootPath", mRoot},
                               {"workspaceFolders",
                                QJsonArray{QJsonObject{{"uri", rootUri},
                                                       {"name", QFileInfo(mRoot).fileName()}}}},
                               {"capabilities", capabilities},
                               {"initializationOptions", options}}}};
    mPending.insert(mNextId++, [this](const QJsonValue &) {
        mInitialized = true;
        send({{"jsonrpc", "2.0"}, {"method", "initialized"}, {"params", QJsonObject{}}});
        for (const auto &message : std::exchange(mQueued, {}))
            send(message);
    });
    const auto body = QJsonDocument(initialize).toJson(QJsonDocument::Compact);
    mProcess->write("Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
}

LanguageServer::~LanguageServer()
{
    if (mProcess->state() != QProcess::NotRunning) {
        disconnect(mProcess, nullptr, this, nullptr);
        mProcess->kill();
        mProcess->waitForFinished(1000);
    }
}

void LanguageServer::sync(ScriptDocument *document)
{
    const auto uri = LanguageClient::uriOf(document->path());
    const int revision = document->document()->revision();
    if (mVersions.contains(uri) && mRevisions.value(uri) == revision)
        return;
    const auto text = document->document()->toPlainText();
    if (!mVersions.contains(uri)) {
        mVersions[uri] = 1;
        send({{"jsonrpc", "2.0"},
              {"method", "textDocument/didOpen"},
              {"params", QJsonObject{{"textDocument", QJsonObject{{"uri", uri},
                                                                  {"languageId", "python"},
                                                                  {"version", 1},
                                                                  {"text", text}}}}}});
    } else {
        send(
            {{"jsonrpc", "2.0"},
             {"method", "textDocument/didChange"},
             {"params", QJsonObject{{"textDocument",
                                     QJsonObject{{"uri", uri}, {"version", ++mVersions[uri]}}},
                                    {"contentChanges", QJsonArray{QJsonObject{{"text", text}}}}}}});
    }
    mRevisions[uri] = revision;
}

void LanguageServer::request(const QString &method, const QJsonObject &params, Reply reply)
{
    if (mProcess->state() == QProcess::NotRunning && mInitialized) {
        reply(QJsonValue());
        return;
    }
    mPending.insert(mNextId, std::move(reply));
    send({{"jsonrpc", "2.0"}, {"id", mNextId++}, {"method", method}, {"params", params}});
}

void LanguageServer::shutdown()
{
    if (mProcess->state() == QProcess::NotRunning)
        return;
    request("shutdown", {},
            [this](const QJsonValue &) { send({{"jsonrpc", "2.0"}, {"method", "exit"}}); });
    QTimer::singleShot(1000, mProcess, [process = mProcess]() {
        if (process->state() != QProcess::NotRunning)
            process->kill();
    });
}

void LanguageServer::send(const QJsonObject &message)
{
    if (!mInitialized) {
        mQueued.append(message);
        return;
    }
    const auto body = QJsonDocument(message).toJson(QJsonDocument::Compact);
    mProcess->write("Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
}

void LanguageServer::read()
{
    mBuffer += mProcess->readAllStandardOutput();
    for (;;) {
        const auto end = mBuffer.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        qsizetype length = -1;
        for (const auto &header : mBuffer.left(end).split('\n'))
            if (header.trimmed().toLower().startsWith("content-length:"))
                length = header.mid(header.indexOf(':') + 1).trimmed().toLongLong();
        if (length < 0) {
            mBuffer.remove(0, end + 4);
            continue;
        }
        if (mBuffer.size() < end + 4 + length)
            return;
        const auto body = mBuffer.mid(end + 4, length);
        mBuffer.remove(0, end + 4 + length);
        handle(QJsonDocument::fromJson(body).object());
    }
}

void LanguageServer::handle(const QJsonObject &message)
{
    const auto method = message["method"].toString();
    if (!method.isEmpty() && message.contains("id")) {
        // A request from the server: answer it, empty.
        QJsonValue result;
        if (method == "workspace/configuration") {
            QJsonArray items;
            for (int i = 0; i < message["params"]["items"].toArray().size(); ++i)
                items.append(QJsonValue());
            result = items;
        }
        const auto body =
            QJsonDocument(
                QJsonObject{{"jsonrpc", "2.0"}, {"id", message["id"]}, {"result", result}})
                .toJson(QJsonDocument::Compact);
        mProcess->write("Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        return;
    }
    if (!method.isEmpty()) {
        if (method == "window/logMessage" || method == "window/showMessage")
            log(message["params"]["message"].toString());
        return;
    }
    const int id = message["id"].toInt();
    const auto reply = mPending.take(id);
    if (message.contains("error"))
        log(tr("The language server answered with an error: %1")
                .arg(message["error"]["message"].toString()));
    if (reply)
        reply(message.contains("error") ? QJsonValue() : message["result"]);
}

void LanguageServer::log(const QString &text)
{
    if (!mConsole)
        return;
    mConsole->addChannel(logChannel, tr("Language server"));
    mConsole->append(logChannel, text);
}

LanguageClient::LanguageClient(WorkspaceModel *workspaces, EnvironmentModel *environments,
                               ConsoleModel *console, QObject *parent)
    : QObject(parent), mWorkspaces(workspaces), mEnvironments(environments), mConsole(console)
{
    connect(workspaces, &WorkspaceModel::changed, this, &LanguageClient::prune);
}

QVariantList LanguageClient::servers() const
{
    QVariantList result;
    for (const auto &server : mServers)
        if (server)
            result.append(QVariantMap{{"root", server->root()},
                                      {"environment", server->environment()},
                                      {"python", server->environmentPython()}});
    return result;
}

bool LanguageClient::request(ScriptDocument *document, const QString &method, QJsonObject params,
                             LanguageServer::Reply reply, QString *why)
{
    auto *server = serverFor(document->path(), why);
    if (!server)
        return false;
    server->sync(document);
    params["textDocument"] = QJsonObject{{"uri", uriOf(document->path())}};
    server->request(method, params, std::move(reply));
    return true;
}

QString LanguageClient::rootOf(const QString &path) const
{
    const auto folder = mWorkspaces->workspaceOf(path);
    return DocumentRegistry::identity(folder.isEmpty() ? QFileInfo(path).path() : folder);
}

QString LanguageClient::pathOf(const QString &uri)
{
    return QUrl(uri).toLocalFile();
}

QString LanguageClient::uriOf(const QString &path)
{
    return QUrl::fromLocalFile(path).toString();
}

LanguageServer *LanguageClient::serverFor(const QString &path, QString *why)
{
    const auto folder = mWorkspaces->workspaceOf(path);
    if (!folder.isEmpty() && !mWorkspaces->isTrusted(folder)) {
        *why = tr("Completion is off for %1 until its workspace is trusted.")
                   .arg(QFileInfo(path).fileName());
        return nullptr;
    }
    const auto environment = folder.isEmpty() ? mEnvironments->defaultEnvironment()
                                              : mWorkspaces->effectiveEnvironment(folder);
    QString reason;
    if (!mEnvironments->canStartIn(environment, &reason)) {
        *why = tr("Completion is off for %1: the environment %2 cannot be used: %3.")
                   .arg(QFileInfo(path).fileName(), environment, reason);
        return nullptr;
    }
    const auto python = environment == EnvironmentModel::base()
                            ? mEnvironments->basePython()
                            : EnvironmentModel::pythonIn(mEnvironments->path(environment));
    const auto root = rootOf(path);
    for (const auto &server : mServers)
        if (server && server->root() == root && server->environmentPython() == python)
            return server;
    const auto cache =
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/python/jedi";
    QDir().mkpath(cache);
    auto *server = new LanguageServer(root, environment, python, mEnvironments->basePython(), cache,
                                      mConsole, this);
    connect(server, &LanguageServer::ended, this, [this, server]() {
        mServers.removeAll(server);
        server->deleteLater();
    });
    mServers.append(server);
    return server;
}

void LanguageClient::prune()
{
    // A workspace whose trust or environment changed gets a new server at its next request.
    for (const auto &server : QList(mServers)) {
        if (!server)
            continue;
        const auto kind = mWorkspaces->kind(server->root());
        if (kind.isEmpty())
            continue;
        const auto environment = mWorkspaces->effectiveEnvironment(server->root());
        if (!mWorkspaces->isTrusted(server->root()) || environment != server->environment()) {
            mServers.removeAll(server);
            server->shutdown();
        }
    }
}
}
