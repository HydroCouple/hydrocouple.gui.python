/**
 * @file EnvironmentPreferences.hpp
 * @brief Preferences ▸ Python: the environments, their status and the default.
 * @details A view on EnvironmentModel with commands that go to EnvironmentController. The table
 * lists the base and every environment with its status and reason; buttons make, clone, check,
 * repair and remove environments and install, upgrade, uninstall or list packages. Those act at
 * once. The environment Python starts in is a page edit: OK or Apply sets it, Reset to defaults
 * chooses the base. Opening the page checks the environments not checked in this session.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/IUiHost.hpp>

#include <QPointer>
#include <QString>

class QComboBox;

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
};
}
