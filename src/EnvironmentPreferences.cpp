/**
 * @file EnvironmentPreferences.cpp
 * @brief Preferences ▸ Python; see EnvironmentPreferences.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EnvironmentPreferences.hpp"
#include "EnvironmentController.hpp"
#include "EnvironmentModel.hpp"

#include <sdk/ISettings.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableView>
#include <QVBoxLayout>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
QString text(const char *source)
{
    return QCoreApplication::translate("SwmmvisAutomation::EnvironmentPreferences", source);
}

/** @brief Ask for a new environment's name and folder (empty for the default folder). */
bool askNew(QWidget *parent, const QString &title, const EnvironmentModel *model, QString *name,
            QString *folder)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    auto *form = new QFormLayout(&dialog);
    auto *nameEdit = new QLineEdit;
    auto *folderEdit = new QLineEdit;
    auto *browse = new QPushButton(text("Choose…"));
    auto *folderRow = new QHBoxLayout;
    folderRow->addWidget(folderEdit, 1);
    folderRow->addWidget(browse);
    auto *problem = new QLabel;
    problem->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(text("Name:"), nameEdit);
    form->addRow(text("Folder:"), folderRow);
    form->addRow(problem);
    form->addRow(buttons);
    const auto validate = [=]() {
        QString why;
        const bool ok = model->isNewName(nameEdit->text(), &why);
        problem->setText(nameEdit->text().isEmpty() ? QString() : why);
        folderEdit->setPlaceholderText(
            QDir::toNativeSeparators(EnvironmentController::defaultFolder(
                nameEdit->text().isEmpty() ? text("<name>") : nameEdit->text())));
        buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
    };
    QObject::connect(nameEdit, &QLineEdit::textChanged, &dialog, validate);
    QObject::connect(browse, &QPushButton::clicked, &dialog, [&dialog, folderEdit]() {
        const auto chosen = QFileDialog::getExistingDirectory(
            &dialog, text("Folder for the environment (new or empty)"));
        if (!chosen.isEmpty())
            folderEdit->setText(QDir::toNativeSeparators(chosen));
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    if (dialog.exec() != QDialog::Accepted)
        return false;
    *name = nameEdit->text();
    *folder = QDir::fromNativeSeparators(folderEdit->text().trimmed());
    return true;
}

/** @brief Ask for one line of text; empty when canceled. */
QString askText(QWidget *parent, const QString &title, const QString &label)
{
    bool ok = false;
    const auto value =
        QInputDialog::getText(parent, title, label, QLineEdit::Normal, {}, &ok).trimmed();
    return ok ? value : QString();
}
}

EnvironmentPreferencesFactory::EnvironmentPreferencesFactory(EnvironmentModel *model,
                                                             EnvironmentController *controller,
                                                             QString objectPrefix)
    : mModel(model), mController(controller), mPrefix(std::move(objectPrefix))
{
}

QString EnvironmentPreferencesFactory::title() const
{
    return text("Python");
}

QWidget *EnvironmentPreferencesFactory::create(ISettings *settings)
{
    mSettings = settings;
    auto *model = mModel;
    auto *controller = mController;
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *intro = new QLabel(
        text("Scripts run in the environment Python starts in. An environment is made from "
             "SWMMVis's Python and sees its packages; SWMMVis's own packages (openswmm, swmmvis, "
             "NumPy, pip) cannot be replaced in it."));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *table = new QTableView;
    table->setObjectName(mPrefix + ".preferences.environments");
    table->setModel(model);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setWordWrap(false);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(EnvironmentModel::Name,
                                                    QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    layout->addWidget(table, 1);

    auto *row = new QHBoxLayout;
    const auto button = [row](const QString &label, const QString &tip) {
        auto *widget = new QPushButton(label);
        widget->setToolTip(tip);
        row->addWidget(widget);
        return widget;
    };
    auto *make = button(text("New…"), text("Make an environment from SWMMVis's Python"));
    auto *clone =
        button(text("Clone…"), text("Make an environment with the selected one's packages"));
    auto *packages = button(text("Packages"), text("Install, upgrade, uninstall or list packages"));
    auto *menu = new QMenu(packages);
    packages->setMenu(menu);
    auto *install = menu->addAction(text("Install…"));
    auto *upgrade = menu->addAction(text("Upgrade…"));
    auto *uninstall = menu->addAction(text("Uninstall…"));
    auto *list = menu->addAction(text("List"));
    auto *check = button(text("Check"), text("Check the selected environment's status"));
    auto *repair = button(text("Repair"),
                          text("Make the selected environment use this SWMMVis's Python again"));
    auto *remove = button(text("Remove…"), text("Delete the selected environment's folder"));
    row->addStretch();
    layout->addLayout(row);

    auto *form = new QFormLayout;
    auto *choice = new QComboBox;
    choice->setObjectName(mPrefix + ".preferences.default");
    form->addRow(text("Start Python in:"), choice);
    auto *format = new QCheckBox(text("Format a file with ruff when the editor saves it"));
    format->setObjectName(mPrefix + ".preferences.format-on-save");
    format->setChecked(settings->value("formatOnSave", true).toBool());
    auto *lint = new QCheckBox(text("Check a file with ruff when the editor saves it"));
    lint->setObjectName(mPrefix + ".preferences.lint-on-save");
    lint->setChecked(settings->value("lintOnSave", true).toBool());
    form->addRow(text("Editor:"), format);
    form->addRow(QString(), lint);
    mFormat = format;
    mLint = lint;
    layout->addLayout(form);
    for (const auto *note :
         {"Python starts once per session; once it has started, another choice takes effect when "
          "SWMMVis starts again.",
          "Each operation's output is in the Python Console, in the channel named after the "
          "environment.",
          "pip downloads from the Python Package Index unless SWMMVis works offline; offline, it "
          "installs only from SWMMVis's own wheels and from files you choose. pip uses the proxy "
          "SWMMVis uses; proxy passwords are not passed on."}) {
        auto *label = new QLabel(text(note));
        label->setWordWrap(true);
        layout->addWidget(label);
    }

    const auto fill = [model, choice](const QString &keep) {
        const QSignalBlocker block(choice);
        choice->clear();
        choice->addItem(text("SWMMVis's own Python"), EnvironmentModel::base());
        for (const auto &name : model->names())
            choice->addItem(name, name);
        const int at = choice->findData(keep);
        choice->setCurrentIndex(at < 0 ? 0 : at);
    };
    fill(model->defaultEnvironment());
    const auto refill = [fill, choice]() { fill(choice->currentData().toString()); };
    QObject::connect(model, &QAbstractItemModel::rowsInserted, choice, refill);
    QObject::connect(model, &QAbstractItemModel::rowsRemoved, choice, refill);
    mDefault = choice;

    const auto selected = [table, model]() {
        const auto rows = table->selectionModel()->selectedRows();
        return rows.isEmpty() ? QString() : model->nameAt(rows.first().row());
    };
    const auto update = [=]() {
        const bool idle = !controller->busy();
        const auto name = selected();
        const bool environment = !name.isEmpty() && name != EnvironmentModel::base();
        make->setEnabled(idle);
        for (auto *widget : {clone, packages, check, repair, remove})
            widget->setEnabled(idle && environment);
    };
    QObject::connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, page, update);
    QObject::connect(controller, &EnvironmentController::changed, page, update);
    update();

    QObject::connect(make, &QPushButton::clicked, page, [=]() {
        QString name, folder;
        if (askNew(page, text("New Python Environment"), model, &name, &folder))
            controller->create(name, folder);
    });
    QObject::connect(clone, &QPushButton::clicked, page, [=]() {
        const auto source = selected();
        QString name, folder;
        if (askNew(page, text("Clone %1").arg(source), model, &name, &folder))
            controller->clone(source, name, folder);
    });
    QObject::connect(install, &QAction::triggered, page, [=]() {
        const auto name = selected();
        const auto value = askText(page, text("Install into %1").arg(name),
                                   text("Package, requirement (name==version) or wheel file:"));
        if (!value.isEmpty())
            controller->install(name, value);
    });
    QObject::connect(upgrade, &QAction::triggered, page, [=]() {
        const auto name = selected();
        const auto value =
            askText(page, text("Upgrade in %1").arg(name), text("Package to upgrade:"));
        if (!value.isEmpty())
            controller->upgrade(name, value);
    });
    QObject::connect(uninstall, &QAction::triggered, page, [=]() {
        const auto name = selected();
        const auto value =
            askText(page, text("Uninstall from %1").arg(name), text("Package to uninstall:"));
        if (!value.isEmpty())
            controller->uninstall(name, value);
    });
    QObject::connect(list, &QAction::triggered, page,
                     [=]() { controller->listPackages(selected()); });
    QObject::connect(check, &QPushButton::clicked, page,
                     [=]() { controller->refresh(selected()); });
    QObject::connect(repair, &QPushButton::clicked, page,
                     [=]() { controller->repair(selected()); });
    QObject::connect(remove, &QPushButton::clicked, page, [=]() {
        const auto name = selected();
        if (QMessageBox::question(page, text("Remove %1").arg(name),
                                  text("Delete the environment %1 and everything in its folder "
                                       "%2?")
                                      .arg(name, QDir::toNativeSeparators(model->path(name)))) ==
            QMessageBox::Yes)
            controller->remove(name);
    });
    controller->refreshUnchecked();
    return page;
}

void EnvironmentPreferencesFactory::apply()
{
    if (mDefault)
        mModel->setDefaultEnvironment(mDefault->currentData().toString());
    if (mFormat && mLint && mSettings) {
        mSettings->setValue("formatOnSave", mFormat->isChecked());
        mSettings->setValue("lintOnSave", mLint->isChecked());
    }
}

void EnvironmentPreferencesFactory::reset()
{
    if (mDefault)
        mDefault->setCurrentIndex(0);
    for (auto *box : {mFormat.data(), mLint.data()})
        if (box)
            box->setChecked(true);
}
}
