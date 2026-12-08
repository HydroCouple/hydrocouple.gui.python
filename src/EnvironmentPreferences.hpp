/**
 * @file EnvironmentPreferences.hpp
 * @brief Preferences ▸ Python: the environments, their status and the default.
 * @details A view on EnvironmentModel with commands that go to EnvironmentController, laid out
 * as the design's Preferences ▸ Python, top to bottom:
 * - the heading "Python environments" and what an environment is;
 * - the table: Name, Status (green, amber or red, as StateColor.hpp), Reason, Folder;
 * - Create…, Clone…, Check, Repair, Remove… and, apart, Packages (Install…, Upgrade…,
 *   Uninstall…, List), which act at once on the selected environment;
 * - Start Python in, a page edit: OK or Apply sets it, Reset to defaults chooses the base;
 * - while Python runs, a note that a new choice takes effect after a restart;
 * - the Editor group: Format on save and Lint on save, whether the editor formats and checks a
 *   file with ruff when it saves it (plugin settings `formatOnSave` and `lintOnSave`), also on OK
 *   or Apply;
 * - how pip runs: its output, its log, offline mode and the proxy.
 *
 * Opening the page checks the environments not checked in this session. Object names are
 * `<prefix>.preferences.` and heading, environments, create, clone, check, repair, remove,
 * packages, default, default.note, restart, editor, format-on-save, lint-on-save and
 * packages.note.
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
    QPointer<QCheckBox> mFormat;  ///< The live page's format-on-save choice.
    QPointer<QCheckBox> mLint;    ///< The live page's check-on-save choice.
    OpenSWMM::Sdk::ISettings *mSettings = nullptr; ///< The live page's settings.
};
}
