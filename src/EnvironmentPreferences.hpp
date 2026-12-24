/**
 * @file EnvironmentPreferences.hpp
 * @brief Preferences ▸ Python: the environments, their status and the default; and
 * Preferences ▸ Python editor: what the editor does when it saves.
 * @details Preferences ▸ Python is a view on EnvironmentModel with commands that go to
 * EnvironmentController, top to bottom:
 * - the heading "Python environments" and what an environment is;
 * - the buttons: Create… (the accent button) and Clone… on the left, which make an environment;
 *   Check, Repair and Packages (Install…, Upgrade…, Uninstall…, List) on the right, which act at
 *   once on the selected environment; Remove…, set apart in the error color;
 * - the table, which takes the page's spare height: Name (with chips for the read-only base, the
 *   default and the environment Python runs in), Status (green, amber or red, as
 *   StateColor.hpp), Reason, Folder;
 * - while a job runs, a line that says what it does, with Show log (the job's channel in the
 *   Python Console) and Cancel (for package jobs and checks);
 * - Start Python in, a page edit: OK or Apply sets it, Reset to defaults chooses `default`;
 * - while Python runs, a note that a new choice takes effect after a restart;
 * - one line on where packages come from, and "Offline and proxy use…", which shows how pip
 *   runs: its output, its log, offline mode, the proxy and the protected packages.
 *
 * Preferences ▸ Python editor has Format on save and Lint on save: whether the editor formats and
 * checks a file with ruff when it saves it (plugin settings `formatOnSave` and `lintOnSave`), on
 * OK or Apply.
 *
 * Opening Preferences ▸ Python checks the environments not checked in this session. Object names
 * are `<prefix>.preferences.` and heading, environments, create, clone, check, repair, remove,
 * packages, progress, progress.text, progress.log, progress.cancel, default, default.note,
 * restart, packages.note and packages.details; on the editor
 * page format-on-save and lint-on-save.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/IUiHost.hpp>

#include <QPointer>
#include <QString>

class QCheckBox;
class QComboBox;

namespace OpenSWMM::Sdk
{
class ISettings;
}

namespace SwmmvisAutomation
{
class EnvironmentController;
class EnvironmentModel;

/** @brief Factory of the Preferences ▸ Python page; GUI thread. */
class EnvironmentPreferencesFactory final : public OpenSWMM::Sdk::IPreferencesPageFactory
{
public:
    /** @brief Create the factory. @param[in] model Environments. @param[in] controller Operations.
     * @param[in] objectPrefix `ext.<plugin id>`; the table is `<prefix>.preferences.environments`. */
    EnvironmentPreferencesFactory(EnvironmentModel *model, EnvironmentController *controller,
                                  QString objectPrefix);
    QString id() const override { return QStringLiteral("python"); }
    QString title() const override;
    QWidget *create(OpenSWMM::Sdk::ISettings *settings) override;
    void apply() override;
    void reset() override;

private:
    EnvironmentModel *mModel = nullptr;
    EnvironmentController *mController = nullptr;
    QString mPrefix;
    QPointer<QComboBox> mDefault; ///< The live page's default choice.
    OpenSWMM::Sdk::ISettings *mSettings = nullptr; ///< The live page's settings.
};

/** @brief Factory of the Preferences ▸ Python editor page; GUI thread. */
class EditorPreferencesFactory final : public OpenSWMM::Sdk::IPreferencesPageFactory
{
public:
    /** @brief Create the factory.
     * @param[in] objectPrefix `ext.<plugin id>`; the check boxes are
     * `<prefix>.preferences.format-on-save` and `<prefix>.preferences.lint-on-save`. */
    explicit EditorPreferencesFactory(QString objectPrefix);
    QString id() const override { return QStringLiteral("python-editor"); }
    QString title() const override;
    QWidget *create(OpenSWMM::Sdk::ISettings *settings) override;
    void apply() override;
    void reset() override;

private:
    QString mPrefix;
    QPointer<QCheckBox> mFormat;                   ///< The live page's format-on-save choice.
    QPointer<QCheckBox> mLint;                     ///< The live page's check-on-save choice.
    OpenSWMM::Sdk::ISettings *mSettings = nullptr; ///< The live page's settings.
};
}
