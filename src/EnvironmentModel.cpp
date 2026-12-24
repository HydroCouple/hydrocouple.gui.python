/**
 * @file EnvironmentModel.cpp
 * @brief Environments and their status; see EnvironmentModel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EnvironmentModel.hpp"

#include <sdk/ISettings.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace SwmmvisAutomation
{
namespace
{
const QString notChecked = QStringLiteral("Not checked");
}

EnvironmentModel::EnvironmentModel(OpenSWMM::Sdk::ISettings *settings, QString pythonHome,
                                   QObject *parent)
    : QAbstractTableModel(parent), mSettings(settings), mPythonHome(std::move(pythonHome))
{
    mEntries.append({base(), mPythonHome, QStringLiteral("Ready"), {}});
    const auto registry = mSettings->value("environments").toMap();
    for (auto it = registry.cbegin(); it != registry.cend(); ++it)
        mEntries.append({it.key(), it.value().toString(), notChecked, {}});
    // Never the base (row 0): absent, `base` or unknown means `default`.
    mDefault = mSettings->value("defaultEnvironment", madeOnFirstUse()).toString();
    if (mDefault != madeOnFirstUse() && rowOf(mDefault) <= 0)
        mDefault = madeOnFirstUse();
}

QString EnvironmentModel::pythonIn(const QString &folder)
{
#if defined(_WIN32)
    return folder + "/Scripts/python.exe";
#else
    return folder + "/bin/python3";
#endif
}

QString EnvironmentModel::defaultRoot(bool windows, const QString &localAppData,
                                      const QString &appData)
{
    if (windows && !localAppData.isEmpty())
        return localAppData + "/SWMMVis/envs";
    return appData + "/python/envs";
}

QString EnvironmentModel::folderNote(bool windows, const QString &folder)
{
    if (!windows)
        return {};
    return tr("%1 characters. On Windows, keep this folder short: some packages have long file "
              "paths, and Windows stops at 260 characters unless long paths are turned on.")
        .arg(QDir::toNativeSeparators(folder).size());
}

QString EnvironmentModel::basePythonIn(const QString &pythonHome)
{
#if defined(_WIN32)
    return pythonHome + "/python.exe";
#else
    return pythonHome + "/bin/python3";
#endif
}

QString EnvironmentModel::basePython() const
{
    return basePythonIn(mPythonHome);
}

bool EnvironmentModel::isNewName(const QString &name, QString *why) const
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$"));
    QString reason;
    if (!pattern.match(name).hasMatch())
        reason = tr("An environment name has letters, digits, '.', '_' and '-' only, and starts "
                    "with a letter or digit.");
    else if (name.compare(base(), Qt::CaseInsensitive) == 0)
        reason = tr("'%1' names SWMMVis's own Python.").arg(base());
    for (const auto &entry : mEntries)
        if (reason.isEmpty() && entry.name.compare(name, Qt::CaseInsensitive) == 0)
            reason = tr("An environment named %1 exists.").arg(entry.name);
    if (why)
        *why = reason;
    return reason.isEmpty();
}

bool EnvironmentModel::canStartIn(const QString &name, QString *why) const
{
    if (why)
        why->clear();
    const auto folder = path(name);
    QString reason;
    QFile config(folder + "/pyvenv.cfg");
    if (name == base())
        reason = tr("SWMMVis's own Python is the read-only template environments are made from; "
                    "Python never runs in it");
    else if (folder.isEmpty())
        reason = tr("%1 is not a registered environment").arg(name);
    else if (!config.open(QIODevice::ReadOnly | QIODevice::Text))
        reason = tr("%1 has no pyvenv.cfg").arg(QDir::toNativeSeparators(folder));
    if (reason.isEmpty()) {
        QString home;
        for (const auto &line : QString::fromUtf8(config.readAll()).split('\n')) {
            const auto equals = line.indexOf('=');
            if (equals > 0 && line.left(equals).trimmed() == QLatin1String("home"))
                home = line.mid(equals + 1).trimmed();
        }
        const auto expected = QFileInfo(basePython()).canonicalPath();
        if (home.isEmpty() || QFileInfo(home).canonicalFilePath() != expected)
            reason = tr("it was made from %1, not from this SWMMVis's Python (%2); repair it")
                         .arg(QDir::toNativeSeparators(home), QDir::toNativeSeparators(expected));
        else if (!QFileInfo::exists(pythonIn(folder)))
            reason = tr("%1 is missing").arg(QDir::toNativeSeparators(pythonIn(folder)));
        // A link (not a copy or a Windows launcher) left on another Python: Repair before the
        // fix to it rewrote pyvenv.cfg alone, so the environment kept running that Python.
        else if (const QFileInfo python(pythonIn(folder));
                 python.isSymLink() &&
                 python.canonicalFilePath() != QFileInfo(basePython()).canonicalFilePath())
            reason =
                tr("it runs the Python of %1, not this SWMMVis's (%2); repair it")
                    .arg(QDir::toNativeSeparators(QFileInfo(python.canonicalFilePath()).path()),
                         QDir::toNativeSeparators(expected));
    }
    if (why)
        *why = reason;
    return reason.isEmpty();
}

int EnvironmentModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(mEntries.size());
}

int EnvironmentModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant EnvironmentModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= mEntries.size())
        return {};
    const auto &entry = mEntries[index.row()];
    if (role == Qt::ToolTipRole && index.row() == 0 && index.column() != Folder)
        return tr("Shipped with SWMMVis, read-only; environments are made from it");
    if (role == Qt::ToolTipRole)
        return index.column() == Folder || entry.reasons.isEmpty()
                   ? QDir::toNativeSeparators(entry.folder)
                   : entry.reasons.join('\n');
    if (index.column() == Name && (role == TagsRole || role == Qt::AccessibleTextRole)) {
        QStringList tags;
        if (index.row() == 0)
            tags << QStringLiteral("read-only");
        if (entry.name == mDefault)
            tags << QStringLiteral("default");
        if (entry.name == mActive)
            tags << QStringLiteral("running");
        if (role == TagsRole)
            return tags;
        return tags.isEmpty() ? entry.name
                              : QStringLiteral("%1 (%2)").arg(entry.name, tags.join(", "));
    }
    if (role != Qt::DisplayRole)
        return {};
    switch (index.column()) {
    case Name:
        return entry.name;
    case Status:
        return entry.status;
    case Reason:
        return index.row() == 0 && entry.reasons.isEmpty() ? tr("Shipped with SWMMVis")
                                                           : entry.reasons.join(tr("; "));
    case Folder:
        return QDir::toNativeSeparators(entry.folder);
    default:
        return {};
    }
}

QVariant EnvironmentModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case Name:
        return tr("Name");
    case Status:
        return tr("Status");
    case Reason:
        return tr("Reason");
    case Folder:
        return tr("Folder");
    default:
        return {};
    }
}

QStringList EnvironmentModel::names() const
{
    QStringList result;
    for (qsizetype row = 1; row < mEntries.size(); ++row)
        result << mEntries[row].name;
    return result;
}

QString EnvironmentModel::path(const QString &name) const
{
    const int row = rowOf(name);
    return row < 0 ? QString() : mEntries[row].folder;
}

QString EnvironmentModel::status(const QString &name) const
{
    const int row = rowOf(name);
    return row < 0 ? QString() : mEntries[row].status;
}

QStringList EnvironmentModel::reasons(const QString &name) const
{
    const int row = rowOf(name);
    return row < 0 ? QStringList() : mEntries[row].reasons;
}

QString EnvironmentModel::startEnvironment(const QString &project, QString *warning) const
{
    const auto chosen = project.isEmpty() ? mDefault : project;
    QString why;
    if (warning)
        warning->clear();
    if (chosen == madeOnFirstUse() || canStartIn(chosen, &why))
        return chosen;
    if (warning)
        *warning = (project.isEmpty() ? tr("the default environment %1 cannot be used: %2")
                                      : tr("the project's environment %1 cannot be used: %2"))
                       .arg(chosen, why);
    return madeOnFirstUse();
}

bool EnvironmentModel::prepare(const QString &name, QString *why)
{
    if (canStartIn(name, why))
        return true;
    if (name != madeOnFirstUse())
        return false;
    if (!mMaker) {
        if (why)
            *why = tr("SWMMVis cannot make the environment %1 here").arg(name);
        return false;
    }
    QString reason;
    if (!mMaker(&reason)) {
        if (why)
            *why = reason;
        return false;
    }
    return canStartIn(name, why);
}

bool EnvironmentModel::setDefaultEnvironment(const QString &name)
{
    if (name == base() || (name != madeOnFirstUse() && rowOf(name) < 0))
        return false;
    if (name != mDefault) {
        mDefault = name;
        store();
        emit dataChanged(index(0, Name), index(rowCount() - 1, Name));
        emit changed();
    }
    updateRestart(true);
    return true;
}

QStringList EnvironmentModel::unchecked() const
{
    QStringList result;
    for (const auto &entry : mEntries)
        if (entry.status == notChecked)
            result << entry.name;
    return result;
}

QString EnvironmentModel::nameAt(int row) const
{
    return row >= 0 && row < mEntries.size() ? mEntries[row].name : QString();
}

bool EnvironmentModel::add(const QString &name, const QString &folder)
{
    if (!isNewName(name, nullptr))
        return false;
    beginInsertRows({}, rowCount(), rowCount());
    mEntries.append({name, folder, notChecked, {}});
    endInsertRows();
    store();
    emit changed();
    return true;
}

void EnvironmentModel::remove(const QString &name)
{
    const int row = rowOf(name);
    if (row <= 0)
        return;
    beginRemoveRows({}, row, row);
    mEntries.removeAt(row);
    endRemoveRows();
    if (mDefault == name) {
        mDefault = madeOnFirstUse();
        emit dataChanged(index(0, Name), index(rowCount() - 1, Name));
    }
    store();
    emit changed();
    updateRestart(false);
}

void EnvironmentModel::setStatus(const QString &name, const QString &status,
                                 const QStringList &reasons)
{
    const int row = rowOf(name);
    if (row <= 0)
        return;
    mEntries[row].status = status;
    mEntries[row].reasons = reasons;
    emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
    emit changed();
}

void EnvironmentModel::setActiveEnvironment(const QString &name)
{
    if (name == mActive)
        return;
    if (mActive.isEmpty())
        mDefaultAtStart = mDefault;
    mActive = name;
    emit dataChanged(index(0, Name), index(rowCount() - 1, Name));
    emit changed();
}

int EnvironmentModel::rowOf(const QString &name) const
{
    for (qsizetype row = 0; row < mEntries.size(); ++row)
        if (mEntries[row].name == name)
            return int(row);
    return -1;
}

void EnvironmentModel::store() const
{
    QVariantMap registry;
    for (qsizetype row = 1; row < mEntries.size(); ++row)
        registry.insert(mEntries[row].name, mEntries[row].folder);
    mSettings->setValue("environments", registry);
    mSettings->setValue("defaultEnvironment", mDefault);
}

void EnvironmentModel::updateRestart(bool announce)
{
    const auto describe = [](const QString &name) { return tr("the environment %1").arg(name); };
    const auto reason =
        !mActive.isEmpty() && mDefault != mDefaultAtStart
            ? tr("SWMMVis must restart to start Python in %1: Python already runs in %2, and it "
                 "starts once per session.")
                  .arg(describe(mDefault), describe(mActive))
            : QString();
    if (reason == mRestartReason)
        return;
    mRestartReason = reason;
    emit changed();
    if (announce && !reason.isEmpty())
        emit restartNeeded(reason);
}
}
