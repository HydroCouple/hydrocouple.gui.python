/**
 * @file WorkspaceModel.cpp
 * @brief Workspaces, bindings and trust; see WorkspaceModel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "WorkspaceModel.hpp"
#include "EnvironmentModel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IProject.hpp>
#include <sdk/ISettings.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTimer>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
const char *const addedKey = "workspaces";
const char *const bindingsKey = "workspaceEnvironments";
const char *const trustKey = "trustedWorkspaces";
const char *const defaultFolder = "scripts";

/** @brief A folder's identity: its canonical path, or its clean absolute path while missing. */
QString identity(const QString &path)
{
    const QFileInfo info(path);
    const auto canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : canonical;
}
QJsonObject readJson(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject{};
}
}

WorkspaceModel::WorkspaceModel(ExtensionHost *host, EnvironmentModel *environments, QObject *parent)
    : QAbstractTableModel(parent), mHost(host), mEnvironments(environments)
{
    // A model is announced before it is open; the host activates it again once it is Ready.
    // Project data is read after the host's own work for the event.
    host->observe(this, [this](const QString &event, const QVariantMap &) {
        if (event == "instanceOpened" || event == "instanceActivated" || event == "instanceClosed")
            QTimer::singleShot(0, this, &WorkspaceModel::refresh);
    });
    connect(environments, &EnvironmentModel::changed, this, [this]() {
        if (!mEntries.isEmpty())
            emit dataChanged(index(0, Environment), index(rowCount() - 1, Environment));
    });
    refresh();
}

QString WorkspaceModel::slug(const QString &text)
{
    QString out;
    for (const QChar c : text.toLower()) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            out += c;
        else if (!out.isEmpty() && !out.endsWith('-'))
            out += '-';
    }
    while (out.endsWith('-'))
        out.chop(1);
    return out;
}

QString WorkspaceModel::userFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/python/workspace";
}

int WorkspaceModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(mEntries.size());
}

int WorkspaceModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant WorkspaceModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= mEntries.size())
        return {};
    const auto &entry = mEntries[index.row()];
    if (role == Qt::UserRole)
        return entry.folder;
    if (role == Qt::ToolTipRole)
        return QDir::toNativeSeparators(entry.folder);
    if (role != Qt::DisplayRole)
        return {};
    switch (index.column()) {
    case Name:
        return entry.name;
    case Kind:
        return entry.kind == "project" ? tr("Project")
               : entry.kind == "user"  ? tr("My scripts")
                                       : tr("Added");
    case Folder:
        return QDir::toNativeSeparators(entry.folder);
    case Environment:
        return entry.environment.isEmpty() && entry.declared.isEmpty()
                   ? tr("%1 (default)").arg(mEnvironments->defaultEnvironment())
                   : effectiveEnvironment(entry.folder);
    case Trust:
        return isTrusted(entry.folder) ? tr("Trusted") : tr("Not trusted");
    default:
        return {};
    }
}

QVariant WorkspaceModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case Name:
        return tr("Workspace");
    case Kind:
        return tr("Kind");
    case Folder:
        return tr("Folder");
    case Environment:
        return tr("Environment");
    case Trust:
        return tr("Trust");
    default:
        return {};
    }
}

QStringList WorkspaceModel::folders() const
{
    QStringList result;
    for (const auto &entry : mEntries)
        result << entry.folder;
    return result;
}

QString WorkspaceModel::kind(const QString &folder) const
{
    const int row = rowOf(folder);
    return row < 0 ? QString() : mEntries[row].kind;
}

QString WorkspaceModel::name(const QString &folder) const
{
    const int row = rowOf(folder);
    return row < 0 ? QString() : mEntries[row].name;
}

QString WorkspaceModel::environment(const QString &folder) const
{
    const int row = rowOf(folder);
    return row < 0 ? QString() : mEntries[row].environment;
}

QString WorkspaceModel::effectiveEnvironment(const QString &folder) const
{
    const int row = rowOf(folder);
    if (row >= 0 && !mEntries[row].environment.isEmpty())
        return mEntries[row].environment;
    if (row >= 0 && !mEntries[row].declared.isEmpty())
        return mEntries[row].declared;
    return mEnvironments->defaultEnvironment();
}

bool WorkspaceModel::setEnvironment(const QString &folder, const QString &name)
{
    const int row = rowOf(folder);
    // A registered environment, or `default` before it is made; never the base.
    if (row < 0 || (!name.isEmpty() && name != EnvironmentModel::madeOnFirstUse() &&
                    !mEnvironments->names().contains(name)))
        return false;
    auto &entry = mEntries[row];
    if (entry.kind == "project") {
        IProject *project = nullptr;
        for (auto *candidate : mHost->projects())
            if (candidate->id() == entry.project)
                project = candidate;
        if (!project)
            return false;
        auto data = project->extensionData();
        data["folder"] = QDir(project->directory()).relativeFilePath(entry.folder);
        if (name.isEmpty())
            data.remove("environment");
        else
            data["environment"] = name;
        project->setExtensionData(data);
    } else {
        auto bindings = mHost->settings()->value(bindingsKey).toMap();
        if (name.isEmpty())
            bindings.remove(identity(entry.folder));
        else
            bindings[identity(entry.folder)] = name;
        mHost->settings()->setValue(bindingsKey, bindings);
    }
    entry.environment = name;
    announce(row);
    return true;
}

bool WorkspaceModel::isTrusted(const QString &folder) const
{
    return kind(folder) == "user" || trusted().contains(identity(folder));
}

void WorkspaceModel::trust(const QString &folder)
{
    const int row = rowOf(folder);
    auto list = trusted();
    if (row < 0 || list.contains(identity(folder)))
        return;
    list << identity(folder);
    mHost->settings()->setValue(trustKey, list);
    announce(row);
}

void WorkspaceModel::distrust(const QString &folder)
{
    auto list = trusted();
    if (!list.removeAll(identity(folder)))
        return;
    mHost->settings()->setValue(trustKey, list);
    const int row = rowOf(folder);
    if (row >= 0)
        announce(row);
}

QString WorkspaceModel::workspaceOf(const QString &path) const
{
    const auto target = identity(path);
    QString best;
    qsizetype length = 0;
    for (const auto &entry : mEntries) {
        const auto folder = identity(entry.folder);
        if ((target == folder || target.startsWith(folder + '/')) && folder.size() > length) {
            best = entry.folder;
            length = folder.size();
        }
    }
    return best;
}

QVariantList WorkspaceModel::runConfigurations(const QString &folder) const
{
    const int row = rowOf(folder);
    return row < 0 ? QVariantList() : mEntries[row].runs;
}

bool WorkspaceModel::addFolder(const QString &folder)
{
    if (!QFileInfo(folder).isDir() || rowOf(folder) >= 0)
        return false;
    auto added = mHost->settings()->value(addedKey).toStringList();
    added << identity(folder);
    mHost->settings()->setValue(addedKey, added);
    refresh();
    return true;
}

bool WorkspaceModel::removeFolder(const QString &folder)
{
    if (kind(folder) != "added")
        return false;
    auto added = mHost->settings()->value(addedKey).toStringList();
    added.removeAll(identity(folder));
    mHost->settings()->setValue(addedKey, added);
    auto bindings = mHost->settings()->value(bindingsKey).toMap();
    bindings.remove(identity(folder));
    mHost->settings()->setValue(bindingsKey, bindings);
    distrust(folder);
    refresh();
    return true;
}

void WorkspaceModel::refresh()
{
    const auto bindings = mHost->settings()->value(bindingsKey).toMap();
    QList<Entry> entries;
    QStringList seen;
    const auto add = [&](Entry entry) {
        entry.folder = QDir::cleanPath(entry.folder);
        if (seen.contains(identity(entry.folder)))
            return;
        seen << identity(entry.folder);
        const auto json = readJson(entry.folder + "/swmmvis-workspace.json");
        if (!json["name"].toString().isEmpty())
            entry.name = json["name"].toString();
        entry.declared = json["environment"].toString();
        if (entry.kind != "project")
            entry.environment = bindings.value(identity(entry.folder)).toString();
        const QDir base(entry.folder);
        for (const auto &value : json["runs"].toArray()) {
            const auto run = value.toObject();
            if (run["kind"].toString() == "coupling") {
                // Models by role, an exchange interval and the driver's parameters.
                const auto driver = run["driver"].toString();
                if (driver.isEmpty())
                    continue;
                const auto name = run["name"].toString(QFileInfo(driver).completeBaseName());
                QVariantMap models;
                const auto roles = run["models"].toObject();
                for (auto it = roles.begin(); it != roles.end(); ++it)
                    models[it.key()] =
                        QDir::cleanPath(base.absoluteFilePath(it.value().toString()));
                const auto workspaceSlug =
                    entry.kind == "user" ? QStringLiteral("user") : slug(entry.name);
                entry.runs.append(
                    QVariantMap{{"name", name},
                                {"kind", "coupling"},
                                {"script", QDir::cleanPath(base.absoluteFilePath(driver))},
                                {"mode", run["mode"].toString("isolated")},
                                {"arguments", QStringList()},
                                {"models", models},
                                {"interval", run["interval"].toDouble(300)},
                                {"parameters", run["parameters"].toObject().toVariantMap()},
                                {"workspace", entry.folder},
                                {"tool", "py.coupling." + workspaceSlug + "." + slug(name)}});
                continue;
            }
            if (run["kind"].toString() == "participant") {
                // A driver whose participant(config) takes part in the active model's runs.
                const auto driver = run["driver"].toString();
                if (driver.isEmpty())
                    continue;
                const auto name = run["name"].toString(QFileInfo(driver).completeBaseName());
                const auto workspaceSlug =
                    entry.kind == "user" ? QStringLiteral("user") : slug(entry.name);
                entry.runs.append(
                    QVariantMap{{"name", name},
                                {"kind", "participant"},
                                {"script", QDir::cleanPath(base.absoluteFilePath(driver))},
                                {"mode", "interactive"},
                                {"arguments", QStringList()},
                                {"interval", run["interval"].toDouble(0)},
                                {"parameters", run["parameters"].toObject().toVariantMap()},
                                {"workspace", entry.folder},
                                {"tool", "py.participant." + workspaceSlug + "." + slug(name)}});
                continue;
            }
            const auto script = run["script"].toString();
            if (script.isEmpty())
                continue;
            entry.runs.append(
                QVariantMap{{"name", run["name"].toString(QFileInfo(script).fileName())},
                            {"kind", "script"},
                            {"script", QDir::cleanPath(base.absoluteFilePath(script))},
                            {"mode", run["mode"].toString("job")},
                            {"arguments", run["arguments"].toVariant().toStringList()}});
        }
        entries << entry;
    };
    for (auto *project : mHost->projects()) {
        const auto data = project->extensionData();
        Entry entry;
        entry.kind = "project";
        entry.folder =
            QDir(project->directory()).absoluteFilePath(data["folder"].toString(defaultFolder));
        entry.name = tr("%1 scripts").arg(QFileInfo(project->path()).completeBaseName());
        entry.environment = data["environment"].toString();
        entry.project = project->id();
        add(entry);
    }
    add({userFolder(), "user", tr("My scripts")});
    for (const auto &folder : mHost->settings()->value(addedKey).toStringList())
        add({folder, "added", QFileInfo(folder).fileName()});
    beginResetModel();
    mEntries = entries;
    endResetModel();
    emit changed();
}

QUuid WorkspaceModel::projectOf(const QString &folder) const
{
    const int row = rowOf(folder);
    return row < 0 ? QUuid() : mEntries[row].project;
}

QString WorkspaceModel::projectEnvironment() const
{
    for (const auto &entry : mEntries)
        if (entry.kind == "project")
            return entry.environment.isEmpty() ? entry.declared : entry.environment;
    return {};
}

bool WorkspaceModel::checkRun(const QString &script, QString *environment, QString *why) const
{
    const auto folder = workspaceOf(script);
    environment->clear();
    if (folder.isEmpty())
        return true;
    if (!isTrusted(folder)) {
        const int row = rowOf(folder);
        *why = tr("%1 did not run: it is in the workspace %2 (%3), which is not trusted. Trust the "
                  "workspace in the Workspace dock to run its scripts.")
                   .arg(QFileInfo(script).fileName(), mEntries[row].name,
                        QDir::toNativeSeparators(folder));
        return false;
    }
    *environment = effectiveEnvironment(folder);
    return true;
}

namespace
{
/** @brief Why name cannot name an entry of a folder; empty when it can. */
QString badName(const QString &name)
{
    if (name.isEmpty() || name == "." || name == "..")
        return WorkspaceModel::tr("\"%1\" is not a name.").arg(name);
    if (name.contains('/') || name.contains('\\'))
        return WorkspaceModel::tr("A name cannot contain / or \\: %1").arg(name);
    return {};
}
bool refuse(QString *why, const QString &reason)
{
    if (why)
        *why = reason;
    return false;
}
}

bool WorkspaceModel::inWorkspace(const QString &path, bool within, QString *why) const
{
    const auto workspace = workspaceOf(path);
    if (workspace.isEmpty())
        return refuse(why, tr("%1 is not in a workspace.").arg(QDir::toNativeSeparators(path)));
    if (within && identity(workspace) == identity(path))
        return refuse(why, tr("%1 is a workspace; remove it from the list instead.")
                               .arg(QDir::toNativeSeparators(path)));
    return true;
}

QString WorkspaceModel::newFile(const QString &folder, const QString &name, QString *why)
{
    if (const auto bad = badName(name); !bad.isEmpty()) {
        refuse(why, bad);
        return {};
    }
    if (!inWorkspace(folder, false, why))
        return {};
    const auto path = QDir(folder).filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        refuse(why, QFileInfo::exists(path)
                        ? tr("%1 already exists.").arg(QDir::toNativeSeparators(path))
                        : tr("%1 cannot be created: %2")
                              .arg(QDir::toNativeSeparators(path), file.errorString()));
        return {};
    }
    return path;
}

QString WorkspaceModel::newFolder(const QString &folder, const QString &name, QString *why)
{
    if (const auto bad = badName(name); !bad.isEmpty()) {
        refuse(why, bad);
        return {};
    }
    if (!inWorkspace(folder, false, why))
        return {};
    const auto path = QDir(folder).filePath(name);
    if (QFileInfo::exists(path) || !QDir(folder).mkdir(name)) {
        refuse(why, QFileInfo::exists(path)
                        ? tr("%1 already exists.").arg(QDir::toNativeSeparators(path))
                        : tr("%1 cannot be created.").arg(QDir::toNativeSeparators(path)));
        return {};
    }
    return path;
}

QString WorkspaceModel::rename(const QString &path, const QString &name, QString *why)
{
    if (const auto bad = badName(name); !bad.isEmpty()) {
        refuse(why, bad);
        return {};
    }
    if (!inWorkspace(path, true, why))
        return {};
    const auto target = QFileInfo(path).dir().filePath(name);
    if (QFileInfo::exists(target) || !QDir().rename(path, target)) {
        refuse(why, QFileInfo::exists(target)
                        ? tr("%1 already exists.").arg(QDir::toNativeSeparators(target))
                        : tr("%1 cannot be renamed.").arg(QDir::toNativeSeparators(path)));
        return {};
    }
    return target;
}

bool WorkspaceModel::moveToTrash(const QString &path, QString *trashed, QString *why)
{
    if (!inWorkspace(path, true, why))
        return false;
    QString kept;
    if (!QFile::moveToTrash(path, &kept))
        return refuse(why,
                      tr("%1 cannot be moved to the trash.").arg(QDir::toNativeSeparators(path)));
    if (trashed)
        *trashed = kept;
    return true;
}

int WorkspaceModel::rowOf(const QString &folder) const
{
    const auto target = identity(folder);
    for (qsizetype row = 0; row < mEntries.size(); ++row)
        if (identity(mEntries[row].folder) == target)
            return int(row);
    return -1;
}

QStringList WorkspaceModel::trusted() const
{
    return mHost->settings()->value(trustKey).toStringList();
}

void WorkspaceModel::announce(int row)
{
    emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
    emit changed();
}
}
