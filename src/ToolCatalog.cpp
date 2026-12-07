/**
 * @file ToolCatalog.cpp
 * @brief Python tools found by syntax tree and registered in the Analysis Toolbox; see
 * ToolCatalog.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "ToolCatalog.hpp"
#include "EnvironmentModel.hpp"
#include "WorkspaceModel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IToolbox.hpp>
#include <sdk/IUiHost.hpp>

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSet>
#include <QTimer>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
QString slug(const QString &text)
{
    return WorkspaceModel::slug(text);
}
QString toolsFolder(const QString &folder)
{
    return folder + "/tools";
}
QStringList pythonFiles(const QString &folder)
{
    QStringList files;
    for (const auto &name : QDir(folder).entryList({"*.py"}, QDir::Files, QDir::Name))
        files << QDir(folder).filePath(name);
    return files;
}
QStringList textLines(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).split('\n')
                                          : QStringList();
}
/** @brief One distribution whose entry points name Python tool modules. */
struct Package {
    QString name;
    QString slug;
    QString version;
    QString license;
    QStringList files;
    QHash<QString, QString> modules; ///< File -> module name.
};
/** @brief The tool packages in sites, the first site first; read from dist-info text only. */
QList<Package> readPackages(const QStringList &sites)
{
    QList<Package> packages;
    QSet<QString> seen;
    for (const auto &site : sites) {
        const QDir folder(site);
        for (const auto &info : folder.entryList({"*.dist-info"}, QDir::Dirs, QDir::Name)) {
            QStringList modules;
            bool inSection = false;
            for (const auto &raw : textLines(folder.filePath(info + "/entry_points.txt"))) {
                const auto line = raw.trimmed();
                if (line.startsWith('['))
                    inSection = line == "[swmmvis.tools]";
                else if (inSection && line.contains('=') && !line.startsWith('#'))
                    modules << line.section('=', 1).section(':', 0, 0).section(
                        ' ', 0, 0, QString::SectionSkipEmpty);
            }
            if (modules.isEmpty())
                continue;
            Package package;
            for (const auto &line : textLines(folder.filePath(info + "/METADATA"))) {
                if (line.trimmed().isEmpty())
                    break;
                if (line.startsWith("Name:"))
                    package.name = line.mid(5).trimmed();
                else if (line.startsWith("Version:"))
                    package.version = line.mid(8).trimmed();
                else if (line.startsWith("License-Expression:"))
                    package.license = line.mid(19).trimmed();
                else if (line.startsWith("License:") && package.license.isEmpty())
                    package.license = line.mid(8).trimmed();
            }
            package.slug = slug(package.name);
            if (package.slug.isEmpty() || seen.contains(package.slug))
                continue;
            seen << package.slug;
            for (const auto &module : modules) {
                const auto relative = QString(module).replace('.', '/');
                for (const auto &where : sites) {
                    QString file = QDir(where).filePath(relative + ".py");
                    if (!QFileInfo(file).isFile())
                        file = QDir(where).filePath(relative + "/__init__.py");
                    if (QFileInfo(file).isFile()) {
                        package.files << file;
                        package.modules.insert(file, module);
                        break;
                    }
                }
            }
            packages << package;
        }
    }
    return packages;
}
}

ToolCatalog::ToolCatalog(ExtensionHost *host, WorkspaceModel *workspaces,
                         EnvironmentModel *environments, std::function<QString()> environmentFolder,
                         QObject *parent, Scanner scanner)
    : QObject(parent), mHost(host), mWorkspaces(workspaces), mEnvironments(environments),
      mWatcher(new QFileSystemWatcher(this)), mEnvironmentFolder(std::move(environmentFolder)),
      mScanner(std::move(scanner))
{
    connect(mWatcher, &QFileSystemWatcher::directoryChanged, this, &ToolCatalog::pathChanged);
    connect(mWatcher, &QFileSystemWatcher::fileChanged, this, &ToolCatalog::pathChanged);
    connect(mWorkspaces, &WorkspaceModel::changed, this, &ToolCatalog::updateSources);
    connect(mEnvironments, &EnvironmentModel::changed, this, &ToolCatalog::updateSources);
    updateSources();
}

ToolCatalog::~ToolCatalog()
{
    for (auto &source : mSources)
        if (source.scan)
            source.scan->disconnect(this);
}

QVariantList ToolCatalog::tools() const
{
    QVariantList list;
    for (const auto &entry : mTools)
        list << entry.tool;
    return list;
}

QVariantList ToolCatalog::errors() const
{
    QVariantList list;
    for (const auto &errors : mErrors)
        list << errors;
    return list;
}

void ToolCatalog::rescan()
{
    for (auto it = mSources.cbegin(); it != mSources.cend(); ++it)
        scan(it.key());
}

QVariantMap ToolCatalog::tool(const QString &id) const
{
    return mTools.value(id).tool;
}

QVariantList ToolCatalog::packages() const
{
    QVariantList list;
    for (const auto &source : mSources)
        if (source.package)
            list << QVariantMap{{"slug", source.slug},
                                {"distribution", source.title},
                                {"version", source.version},
                                {"license", source.license},
                                {"modules", QStringList(source.modules.values())}};
    return list;
}

void ToolCatalog::updateSources()
{
    // The trusted workspaces, in the model's order, then the tool packages; unique slugs. A
    // package source's key is "package:" and its slug.
    QHash<QString, Source> wanted;
    QSet<QString> slugs;
    const auto unique = [&slugs](const QString &base) {
        auto name = base;
        for (int i = 2; slugs.contains(name); ++i)
            name = base + "-" + QString::number(i);
        slugs << name;
        return name;
    };
    for (const auto &folder : mWorkspaces->folders()) {
        if (!mWorkspaces->isTrusted(folder))
            continue;
        Source source;
        source.title = mWorkspaces->name(folder);
        const auto base =
            mWorkspaces->kind(folder) == "user" ? QStringLiteral("user") : slug(source.title);
        source.slug = unique(base.isEmpty() ? QStringLiteral("workspace") : base);
        wanted.insert(folder, source);
    }
    QStringList sites;
    if (const auto environment = mEnvironmentFolder ? mEnvironmentFolder() : QString();
        !environment.isEmpty())
        sites << environment + "/" SWMMVIS_SITE_RELATIVE;
    sites << mEnvironments->pythonHome() + "/" SWMMVIS_SITE_RELATIVE;
    for (const auto &package : readPackages(sites)) {
        Source source;
        source.package = true;
        source.title = package.name;
        source.slug = unique(package.slug);
        source.version = package.version;
        source.license = package.license;
        source.files = package.files;
        source.modules = package.modules;
        wanted.insert("package:" + package.slug, source);
    }
    QStringList dropped;
    for (auto it = mSources.cbegin(); it != mSources.cend(); ++it) {
        const auto want = wanted.value(it.key());
        if (!wanted.contains(it.key()) || want.slug != it->slug || want.title != it->title ||
            want.files != it->files || want.version != it->version) // ids change: register again
            dropped << it.key();
    }
    for (const auto &folder : dropped)
        dropSource(folder);
    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it) {
        if (mSources.contains(it.key()))
            continue;
        Source source = it.value();
        source.timer = new QTimer(this);
        source.timer->setSingleShot(true);
        source.timer->setInterval(200);
        connect(source.timer, &QTimer::timeout, this, [this, folder = it.key()] { scan(folder); });
        mSources.insert(it.key(), source);
        scan(it.key());
    }
    updateCouplings();
    if (!dropped.isEmpty())
        emit changed();
}

void ToolCatalog::updateCouplings()
{
    QMap<QString, QVariantMap> wanted;
    for (const auto &folder : mWorkspaces->folders()) {
        if (!mWorkspaces->isTrusted(folder))
            continue;
        for (const auto &value : mWorkspaces->runConfigurations(folder)) {
            const auto configuration = value.toMap();
            const auto id = configuration["tool"].toString();
            const auto kind = configuration["kind"].toString();
            if ((kind != "coupling" && kind != "participant") || wanted.contains(id))
                continue;
            const auto driver = configuration["script"].toString();
            if (kind == "participant") {
                const auto interval = configuration["interval"].toDouble();
                wanted.insert(
                    id,
                    QVariantMap{
                        {"id", id},
                        {"kind", "participant"},
                        {"title", configuration["name"]},
                        {"description",
                         (interval > 0 ? tr("Takes part in every run of the active model, every %1 "
                                            "simulated s; driver %2.")
                                             .arg(interval)
                                       : tr("Takes part in every step of the active model's runs; "
                                            "driver %2."))
                             .arg(QFileInfo(driver).fileName())},
                        {"toolset", QStringList()},
                        {"tags", QStringList{"coupling", "participant"}},
                        {"parameters", QVariantList()},
                        {"file", driver},
                        {"line", 1},
                        {"function", QString()},
                        {"isolated", false},
                        {"workspace", folder},
                        {"source", "participant"},
                        {"sourceTitle", tr("Participants")},
                        {"configuration", configuration}});
                continue;
            }
            QStringList roles;
            const auto models = configuration["models"].toMap();
            for (auto it = models.cbegin(); it != models.cend(); ++it)
                roles << tr("%1 (%2)").arg(it.key(), QFileInfo(it.value().toString()).fileName());
            wanted.insert(id,
                          QVariantMap{{"id", id},
                                      {"kind", "coupling"},
                                      {"title", configuration["name"]},
                                      {"description", tr("Couples %1 every %2 s; driver %3.")
                                                          .arg(roles.join(", "))
                                                          .arg(configuration["interval"].toDouble())
                                                          .arg(QFileInfo(driver).fileName())},
                                      {"toolset", QStringList()},
                                      {"tags", QStringList{"coupling"}},
                                      {"parameters", QVariantList()},
                                      {"file", driver},
                                      {"line", 1},
                                      {"function", QString()},
                                      {"isolated", configuration["mode"].toString() == "isolated"},
                                      {"workspace", folder},
                                      {"source", "coupling"},
                                      {"sourceTitle", tr("Coupling")},
                                      {"configuration", configuration}});
        }
    }
    bool any = false;
    for (const auto &id : mTools.keys())
        if ((mTools[id].tool.value("kind") == "coupling" ||
             mTools[id].tool.value("kind") == "participant") &&
            (!wanted.contains(id) || mTools[id].tool != wanted[id])) {
            unregisterTool(id);
            any = true;
        }
    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it)
        if (!mTools.contains(it.key())) {
            registerTool(it.value()["workspace"].toString(), it.value());
            any = true;
        }
    if (any)
        emit changed();
}

void ToolCatalog::dropSource(const QString &folder)
{
    for (const auto &id : mTools.keys())
        if (mTools[id].folder == folder)
            unregisterTool(id);
    mErrors.remove(folder);
    auto source = mSources.take(folder);
    if (source.scan) {
        source.scan->disconnect(this);
        source.scan->kill();
        source.scan->deleteLater();
    }
    delete source.timer;
    QStringList paths{folder, toolsFolder(folder)};
    paths += pythonFiles(toolsFolder(folder));
    const auto watched = mWatcher->files() + mWatcher->directories();
    for (const auto &path : paths)
        if (watched.contains(path))
            mWatcher->removePath(path);
}

void ToolCatalog::watch(const QString &folder)
{
    // The tools folder and each file in it, or the workspace until it has a tools folder. A
    // file replaced by an atomic save loses its watch, so this runs before every scan.
    const auto tools = toolsFolder(folder);
    QStringList paths;
    if (QFileInfo(tools).isDir())
        paths << tools << pythonFiles(tools);
    else if (QFileInfo(folder).isDir())
        paths << folder;
    const auto watched = mWatcher->files() + mWatcher->directories();
    for (const auto &path : paths)
        if (!watched.contains(path))
            mWatcher->addPath(path);
}

void ToolCatalog::pathChanged(const QString &path)
{
    for (auto it = mSources.cbegin(); it != mSources.cend(); ++it) {
        const auto tools = toolsFolder(it.key());
        if (!it->package && (path == it.key() || path == tools || QFileInfo(path).path() == tools))
            it->timer->start();
    }
}

void ToolCatalog::scan(const QString &folder)
{
    auto it = mSources.find(folder);
    if (it == mSources.end())
        return;
    if (it->scan) {
        it->again = true;
        return;
    }
    if (!it->package)
        watch(folder);
    const auto files = it->package ? it->files : pythonFiles(toolsFolder(folder));
    if (files.isEmpty()) {
        apply(folder, {});
        return;
    }
    if (mScanner) {
        apply(folder, mScanner(files)["files"].toObject());
        return;
    }
    auto *process = new QProcess(this);
    it->scan = process;
    auto environment = QProcessEnvironment::systemEnvironment();
    for (const auto *name : {"PYTHONHOME", "PYTHONPATH", "PYTHONSTARTUP"})
        environment.remove(name);
    environment.insert("PYTHONDONTWRITEBYTECODE", "1");
    environment.insert("PYTHONNOUSERSITE", "1");
    process->setProcessEnvironment(environment);
    process->setProgram(mEnvironments->basePython());
    process->setArguments({"-I", "-B", "-m", "swmmvis._toolscan"});
    process->setWorkingDirectory(it->package ? QFileInfo(files.first()).path() : folder);
    const auto where = it->package ? tr("package %1").arg(it->title)
                                   : QDir::toNativeSeparators(toolsFolder(folder));
    const auto done = [this, folder, process, where](const QString &failure) {
        auto source = mSources.find(folder);
        process->deleteLater();
        if (source == mSources.end() || source->scan != process)
            return;
        source->scan = nullptr;
        if (failure.isEmpty()) {
            QJsonParseError parse{};
            const auto answer = QJsonDocument::fromJson(process->readAllStandardOutput(), &parse);
            if (parse.error == QJsonParseError::NoError)
                apply(folder, answer.object()["files"].toObject());
            else
                warn(tr("Python tools in %1 could not be read: %2").arg(where, parse.errorString()),
                     {}, 0);
        } else {
            warn(tr("Python tools in %1 could not be read: %2").arg(where, failure), {}, 0);
        }
        source = mSources.find(folder);
        if (source != mSources.end() && source->again) {
            source->again = false;
            scan(folder);
        }
    };
    connect(process, &QProcess::finished, this,
            [process, done](int code, QProcess::ExitStatus status) {
                done(status == QProcess::NormalExit && code == 0
                         ? QString()
                         : QString::fromUtf8(process->readAllStandardError()).trimmed());
            });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done(process->errorString());
    });
    process->start();
    process->write(QJsonDocument(QJsonObject{{"files", QJsonArray::fromStringList(files)}})
                       .toJson(QJsonDocument::Compact));
    process->closeWriteChannel();
}

void ToolCatalog::apply(const QString &folder, const QJsonObject &files)
{
    auto &source = mSources[folder];
    QVariantList errors;
    QMap<QString, QVariantMap> found;
    auto paths = files.keys();
    paths.sort();
    for (const auto &path : paths) {
        const auto file = files[path].toObject();
        for (const auto &value : file["errors"].toArray()) {
            auto error = value.toObject().toVariantMap();
            error["file"] = path;
            errors << error;
        }
        for (const auto &value : file["tools"].toArray()) {
            auto tool = value.toObject().toVariantMap();
            const auto id = "py." + source.slug + "." + tool["id"].toString();
            if (found.contains(id)) {
                errors << QVariantMap{
                    {"file", path},
                    {"line", tool["line"]},
                    {"function", tool["function"]},
                    {"message", tr("id %1 is already used in %2")
                                    .arg(tool["id"].toString(),
                                         QFileInfo(found[id]["file"].toString()).fileName())}};
                continue;
            }
            tool["localId"] = tool["id"];
            tool["id"] = id;
            tool["source"] = source.slug;
            tool["sourceTitle"] = source.title;
            tool["workspace"] = source.package ? QString() : folder;
            tool["file"] = path;
            if (source.package)
                tool["module"] = source.modules.value(path);
            found.insert(id, tool);
        }
    }
    // Output says each distinct error once.
    QStringList reported;
    for (const auto &value : errors) {
        const auto error = value.toMap();
        const auto key = error["file"].toString() + ":" + error["line"].toString() + ":" +
                         error["message"].toString();
        reported << key;
        if (source.reported.contains(key))
            continue;
        const auto function = error["function"].toString();
        warn(function.isEmpty() ? tr("%1:%2: no tools read from this file: %3")
                                      .arg(QDir::toNativeSeparators(error["file"].toString()))
                                      .arg(error["line"].toInt())
                                      .arg(error["message"].toString())
                                : tr("%1:%2: tool %3 is not registered: %4")
                                      .arg(QDir::toNativeSeparators(error["file"].toString()))
                                      .arg(error["line"].toInt())
                                      .arg(function, error["message"].toString()),
             error["file"].toString(), error["line"].toInt());
    }
    source.reported = reported;
    mErrors[folder] = errors;

    // Coupling and participant tools come from the folder's configuration: updateCouplings()
    // keeps them, not the scan. value(), not [], so no empty kind is added to a scanned tool,
    // which would then never equal its next reading.
    for (const auto &id : mTools.keys())
        if (mTools[id].folder == folder && mTools[id].tool.value("kind") != "coupling" &&
            mTools[id].tool.value("kind") != "participant" && !found.contains(id))
            unregisterTool(id);
    for (auto it = found.cbegin(); it != found.cend(); ++it) {
        const auto existing = mTools.find(it.key());
        if (existing == mTools.end()) {
            registerTool(folder, it.value());
        } else if (existing->tool == it.value()) {
            continue;
        } else if (existing->tool["tags"] != it.value()["tags"] ||
                   existing->tool["toolset"] != it.value()["toolset"]) {
            // The toolbox keeps a tool's tags and folders from its registration.
            unregisterTool(it.key());
            registerTool(folder, it.value());
        } else {
            existing->tool = it.value();
            existing->action->setText(it.value()["title"].toString());
            existing->action->setToolTip(it.value()["description"].toString());
            emit toolChanged(it.key());
        }
    }
    emit changed();
}

void ToolCatalog::registerTool(const QString &folder, const QVariantMap &tool)
{
    auto *toolbox = qobject_cast<IToolbox *>(mHost->lifetime());
    if (!toolbox) {
        if (!mToldNoToolbox)
            warn(tr("This SWMMVis has no Analysis Toolbox for Python tools."), {}, 0);
        mToldNoToolbox = true;
        return;
    }
    const auto id = tool["id"].toString();
    const auto file = tool["file"].toString();
    const int line = tool["line"].toInt();
    auto *action = new QAction(tool["title"].toString(), this);
    action->setToolTip(tool["description"].toString());
    if (!mHost->ui()->registerAction(id, action)) {
        delete action;
        warn(tr("%1:%2: tool %3 is not registered: its command could not be added.")
                 .arg(QDir::toNativeSeparators(file))
                 .arg(line)
                 .arg(tool["function"].toString()),
             file, line);
        return;
    }
    QList<ToolsetSpec> toolsets;
    if (tool["kind"] == "coupling")
        toolsets = {{"coupling", tr("Coupling")}};
    else if (tool["kind"] == "participant")
        toolsets = {{"participants", tr("Participants")}};
    else
        toolsets = {{mSources[folder].slug, mSources[folder].title}};
    for (const auto &name : tool["toolset"].toStringList()) {
        const auto key = slug(name);
        toolsets.append({key.isEmpty() ? QStringLiteral("toolset") : key, name});
    }
    const ToolSpec spec{id,
                        id,
                        tool["description"].toString(),
                        toolsets,
                        tool["tags"].toStringList(),
                        tr("Python tools")};
    QString error;
    const auto create = [this, id](ExtensionHost *) -> QWidget * {
        return mPanelFactory ? mPanelFactory(id) : nullptr;
    };
    if (!toolbox->registerTool(spec, this, create, &error)) {
        mHost->ui()->unregisterAction(id);
        delete action;
        warn(tr("%1:%2: tool %3 is not registered: %4")
                 .arg(QDir::toNativeSeparators(file))
                 .arg(line)
                 .arg(tool["function"].toString(), error),
             file, line);
        return;
    }
    mTools.insert(id, {folder, tool, action});
}

void ToolCatalog::unregisterTool(const QString &id)
{
    const auto entry = mTools.take(id);
    if (auto *toolbox = qobject_cast<IToolbox *>(mHost->lifetime()))
        toolbox->unregisterTool(id);
    mHost->ui()->unregisterAction(id);
    // At once, so a tool registered again under this id never meets the old action.
    delete entry.action;
}

void ToolCatalog::warn(const QString &text, const QString &file, int line)
{
    if (file.isEmpty())
        mHost->console()->append("warning", text);
    else
        mHost->console()->appendLocation("warning", text, file, line);
}
}
