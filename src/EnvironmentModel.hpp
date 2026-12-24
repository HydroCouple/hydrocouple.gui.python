/**
 * @file EnvironmentModel.hpp
 * @brief The Python environments SWMMVis knows, their status, the default and the one in use.
 * @details One model for every view of environments (Preferences ▸ Python now, the Workspace dock
 * later). Row 0 is the base, SWMMVis's own Python, named `base`: the read-only template
 * environments are made from. Python never runs in it, so that nothing writes into it. The other
 * rows are the environments in the plugin setting `environments` (name to folder). The plugin
 * setting `defaultEnvironment` names the environment Python starts in; absent, `base` or unknown
 * means `default`, the environment SWMMVis makes from the base the first time Python is needed
 * (prepare()). Python starts once per session, so after it has started, choosing another default
 * sets restartRequired and emits restartNeeded(). Statuses come from EnvironmentController; until
 * an environment is checked its status is "Not checked".
 *
 * The table's columns are Name, Status, Reason and Folder. Row 0's name is `base`, its status
 * Ready and its reason "Shipped with SWMMVis". What a row is (the read-only base, the default, the
 * one Python runs in) is in the Name column's TagsRole, not in its text.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QAbstractTableModel>
#include <QString>
#include <QStringList>

#include <functional>

namespace OpenSWMM::Sdk
{
class ISettings;
}

namespace SwmmvisAutomation
{
/** @brief Environments and their status; GUI thread. */
class EnvironmentModel final : public QAbstractTableModel
{
    Q_OBJECT
    /** @brief The environment Python starts in: a registered name or `default`; never `base`. */
    Q_PROPERTY(QString defaultEnvironment READ defaultEnvironment NOTIFY changed)
    /** @brief The environment Python runs in; empty before Python starts. */
    Q_PROPERTY(QString activeEnvironment READ activeEnvironment NOTIFY changed)
    /** @brief True when the default changed after Python started. */
    Q_PROPERTY(bool restartRequired READ restartRequired NOTIFY changed)
    /** @brief Why a restart is required; empty otherwise. */
    Q_PROPERTY(QString restartReason READ restartReason NOTIFY changed)
public:
    /** @brief Table columns. */
    enum Column { Name, Status, Reason, Folder, ColumnCount };
    /** @brief Roles beyond Qt's. TagsRole, on the Name column: what the row is, as a list of
     * `read-only` (the base), `default` (the one Python starts in) and `running` (the one
     * Python runs in), in that order. The view draws them as chips. */
    enum Role { TagsRole = Qt::UserRole + 1 };
    /** @brief Create the model from the plugin settings.
     * @param[in] settings Borrowed plugin settings, valid for the model's life.
     * @param[in] pythonHome The base's Python home (RuntimeLayout::pythonHome).
     * @param[in] parent Owner. */
    EnvironmentModel(OpenSWMM::Sdk::ISettings *settings, QString pythonHome,
                     QObject *parent = nullptr);
    /** @brief The base's reserved name. */
    static QString base() { return QStringLiteral("base"); }
    /** @brief The environment SWMMVis makes from the base the first time Python is needed and
     * no other environment is chosen or usable: `default`. */
    static QString madeOnFirstUse() { return QStringLiteral("default"); }
    /** @brief The folder new environments go under. On Windows `<localAppData>/SWMMVis/envs`:
     * a path there stops at 260 characters unless long paths are turned on, and the application
     * data folder alone takes about 50 more of them. Elsewhere, and on Windows without
     * LOCALAPPDATA, `<appData>/python/envs`.
     * @param[in] windows Whether this is Windows.
     * @param[in] localAppData LOCALAPPDATA with forward slashes; may be empty.
     * @param[in] appData The application data folder. */
    static QString defaultRoot(bool windows, const QString &localAppData, const QString &appData);
    /**
     * @brief What the Create dialog says under an environment's folder: on Windows its length
     * and why to keep it short (a path there stops at 260 characters unless long paths are
     * turned on); empty elsewhere.
     * @param[in] windows Whether this is Windows.
     * @param[in] folder The environment's folder. */
    static QString folderNote(bool windows, const QString &folder);
    /** @brief The `python` inside an environment folder. */
    static QString pythonIn(const QString &folder);
    /** @brief The `python` of a base runtime whose folder is pythonHome. */
    static QString basePythonIn(const QString &pythonHome);
    /** @brief The base's `python`. */
    QString basePython() const;
    /** @brief The base runtime's folder (its `sys.prefix`). */
    QString pythonHome() const { return mPythonHome; }
    /** @brief Whether name can name a new environment. @param[out] why The reason if not. */
    bool isNewName(const QString &name, QString *why) const;
    /** @brief Whether Python can start in a registered environment: its folder is an environment
     * made from this base and has a `python`. A cheap check of files; it runs nothing. False for
     * the base, where Python never runs.
     * @param[out] why The reason if not. */
    bool canStartIn(const QString &name, QString *why) const;
    /** @brief The environment Python starts in: the project's, else the default; `default` when
     * that one cannot be used. Never the base.
     * @param[in] project The open project's environment; empty for none.
     * @param[out] warning Why the project's or the default environment is passed over; empty
     * when it is not.
     * @return A name; `default` may not be made yet (prepare() makes it). */
    QString startEnvironment(const QString &project, QString *warning) const;
    /** @brief How `default` is made: a function that makes it from the base and registers it
     * (EnvironmentController sets it). @param[in] maker Returns false with the reason. */
    void setMaker(std::function<bool(QString *why)> maker) { mMaker = std::move(maker); }
    /** @brief Make name ready to run Python in: `default` is made first if it cannot be used;
     * any other environment is only checked. GUI thread; making `default` blocks briefly.
     * @param[out] why The reason when Python cannot run in it.
     * @return True when canStartIn(name). */
    bool prepare(const QString &name, QString *why);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    /** @brief Registered environment names, without the base. */
    Q_INVOKABLE QStringList names() const;
    /** @brief An environment's folder; the base's Python home for `base`; empty if unknown. */
    Q_INVOKABLE QString path(const QString &name) const;
    /** @brief Ready, Needs sync, Incompatible, Broken, Not checked; Ready for the base. */
    Q_INVOKABLE QString status(const QString &name) const;
    /** @brief Why the status is not Ready. */
    Q_INVOKABLE QStringList reasons(const QString &name) const;
    /** @brief Make name (registered, or `default` before it is made) the environment Python
     * starts in. @return False for the base and for unknown names. */
    Q_INVOKABLE bool setDefaultEnvironment(const QString &name);
    /** @brief Names with status "Not checked". */
    QStringList unchecked() const;
    /** @brief The name in a row: `base` in row 0. */
    QString nameAt(int row) const;

    QString defaultEnvironment() const { return mDefault; }
    QString activeEnvironment() const { return mActive; }
    bool restartRequired() const { return !mRestartReason.isEmpty(); }
    QString restartReason() const { return mRestartReason; }

    /** @brief Register a new environment. @return False if the name is taken. */
    bool add(const QString &name, const QString &folder);
    /** @brief Forget an environment; the default goes back to `default` if it was the default. */
    void remove(const QString &name);
    /** @brief Record a checked status. */
    void setStatus(const QString &name, const QString &status, const QStringList &reasons);
    /** @brief Record the environment Python started in. */
    void setActiveEnvironment(const QString &name);

signals:
    /** @brief A property changed. */
    void changed();
    /** @brief The default changed after Python started; reason says what to do. */
    void restartNeeded(const QString &reason);

private:
    struct Entry {
        QString name;
        QString folder;
        QString status;
        QStringList reasons;
    };
    int rowOf(const QString &name) const;
    void store() const;
    void updateRestart(bool announce);

    OpenSWMM::Sdk::ISettings *mSettings = nullptr;
    QString mPythonHome;
    QList<Entry> mEntries; ///< Row order; row 0 is the base.
    QString mDefault;
    QString mActive;
    QString mDefaultAtStart; ///< The default when Python started; a project may name another.
    QString mRestartReason;
    std::function<bool(QString *why)> mMaker;
};
}
