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
#include "StateColor.hpp"

#include <sdk/ISettings.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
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
#include <QStyledItemDelegate>
#include <QTableView>
#include <QVBoxLayout>

#include <algorithm>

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

/** @brief Colors the Status column by its tone (StateColor.hpp), in the view's palette. */
class StatusDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->palette.setColor(QPalette::Text,
                                 stateColor(option->palette, statusTone(index.data().toString())));
        option->font.setBold(true);
    }
};

/** @brief A note on an amber tint that follows the theme. */
class CautionNote final : public QFrame
{
public:
    explicit CautionNote(const QString &note)
    {
        setFrameShape(QFrame::StyledPanel);
        setAutoFillBackground(true);
        auto *label = new QLabel(note);
        label->setWordWrap(true);
        (new QHBoxLayout(this))->addWidget(label);
        recolor();
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QFrame::changeEvent(event);
        if (event->type() == QEvent::PaletteChange && !mRecoloring)
            recolor();
    }

private:
    void recolor()
    {
        mRecoloring = true;
        auto colors = palette();
        colors.setColor(QPalette::Window, stateTint(colors, Tone::Caution));
        setPalette(colors);
        mRecoloring = false;
    }
    bool mRecoloring = false; ///< setPalette() sends a PaletteChange of its own.
};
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
    const auto name = [this](const char *part) { return mPrefix + ".preferences." + part; };
    auto *heading = new QLabel(text("Python environments"));
    heading->setObjectName(name("heading"));
    auto headingFont = heading->font();
    headingFont.setBold(true);
    headingFont.setPointSizeF(headingFont.pointSizeF() * 1.2);
    heading->setFont(headingFont);
    layout->addWidget(heading);
    auto *intro = new QLabel(text("Environments are created from the Python that ships with "
                                  "SWMMVis. Its own packages (the engine bindings, swmmvis, NumPy "
                                  "and pip) are protected and cannot be replaced."));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *table = new QTableView;
    table->setObjectName(name("environments"));
    table->setModel(model);
    table->setItemDelegateForColumn(EnvironmentModel::Status, new StatusDelegate(table));
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setWordWrap(false);
    table->setTextElideMode(Qt::ElideMiddle);
    table->verticalHeader()->hide();
    // The application keeps a dialog's columns user-sized and remembers them, so these are only
    // the first widths: Name, Status and Reason fit their text (Reason up to 40 characters),
    // Folder gets 30, and what does not fit is elided (in full in the tooltip). The header's default minimum is the
    // font's widest glyph (276 px with the macOS system font), too wide for these columns.
    auto *header = table->horizontalHeader();
    const int character = header->fontMetrics().averageCharWidth();
    header->setMinimumSectionSize(character * 6);
    for (const int column :
         {EnvironmentModel::Name, EnvironmentModel::Status, EnvironmentModel::Reason})
        table->resizeColumnToContents(column);
    header->resizeSection(EnvironmentModel::Reason,
                          std::min(header->sectionSize(EnvironmentModel::Reason), character * 40));
    header->resizeSection(EnvironmentModel::Folder, character * 30);
    layout->addWidget(table);

    auto *row = new QHBoxLayout;
    const auto button = [row, name](const char *part, const QString &label, const QString &tip) {
        auto *widget = new QPushButton(label);
        widget->setObjectName(name(part));
        widget->setToolTip(tip);
        row->addWidget(widget);
        return widget;
    };
    auto *make =
        button("create", text("Create…"), text("Make an environment from SWMMVis's Python"));
    auto *clone = button("clone", text("Clone…"),
                         text("Make an environment with the selected one's packages"));
    auto *check = button("check", text("Check"), text("Check the selected environment's status"));
    auto *repair = button("repair", text("Repair"),
                          text("Make the selected environment use this SWMMVis's Python again"));
    auto *remove =
        button("remove", text("Remove…"), text("Delete the selected environment's folder"));
    row->addStretch();
    auto *packages =
        button("packages", text("Packages"), text("Install, upgrade, uninstall or list packages"));
    auto *menu = new QMenu(packages);
    packages->setMenu(menu);
    auto *install = menu->addAction(text("Install…"));
    auto *upgrade = menu->addAction(text("Upgrade…"));
    auto *uninstall = menu->addAction(text("Uninstall…"));
    auto *list = menu->addAction(text("List"));
    layout->addLayout(row);

    auto *start = new QHBoxLayout;
    auto *startLabel = new QLabel(text("Start Python in"));
    auto startFont = startLabel->font();
    startFont.setBold(true);
    startLabel->setFont(startFont);
    auto *choice = new QComboBox;
    choice->setObjectName(name("default"));
    startLabel->setBuddy(choice);
    auto *applied = new QLabel(text("Applied by OK or Apply."));
    applied->setObjectName(name("default.note"));
    start->addWidget(startLabel);
    start->addWidget(choice);
    start->addWidget(applied);
    start->addStretch();
    layout->addLayout(start);
    auto *restart = new CautionNote(text("Python has already started in this session. A new "
                                         "choice takes effect after you restart SWMMVis."));
    restart->setObjectName(name("restart"));
    layout->addWidget(restart);
    const auto showRestart = [model, restart]() {
        restart->setVisible(!model->activeEnvironment().isEmpty());
    };
    QObject::connect(model, &EnvironmentModel::changed, restart, showRestart);
    showRestart();

    auto *editor = new QGroupBox(text("Editor"));
    editor->setObjectName(name("editor"));
    auto *editorRow = new QHBoxLayout(editor);
    auto *format = new QCheckBox(text("Format on save"));
    format->setObjectName(name("format-on-save"));
    format->setToolTip(text("Format a file with ruff when the editor saves it"));
    format->setChecked(settings->value("formatOnSave", true).toBool());
    auto *lint = new QCheckBox(text("Lint on save"));
    lint->setObjectName(name("lint-on-save"));
    lint->setToolTip(text("Check a file with ruff when the editor saves it"));
    lint->setChecked(settings->value("lintOnSave", true).toBool());
    editorRow->addWidget(format);
    editorRow->addWidget(lint);
    editorRow->addStretch();
    mFormat = format;
    mLint = lint;
    layout->addWidget(editor);
    auto *note = new QLabel(
        text("Package operations run pip in the selected environment. Output goes to the Python "
             "Console (channel env:<name>) and a log in the environment's folder. Offline mode and "
             "the proxy follow the application's network settings: offline, pip installs only "
             "from SWMMVis's own wheels and files you choose; proxy passwords are not passed "
             "on."));
    note->setObjectName(name("packages.note"));
    note->setTextFormat(Qt::PlainText);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);

    const auto fill = [model, choice](const QString &keep) {
        const QSignalBlocker block(choice);
        choice->clear();
        // Never the base. `default` is offered first, made or not: SWMMVis makes it on first use.
        const auto made = EnvironmentModel::madeOnFirstUse();
        choice->addItem(made, made);
        choice->setItemData(0,
                            text("SWMMVis makes it from its own Python the first time Python is "
                                 "needed."),
                            Qt::ToolTipRole);
        for (const auto &name : model->names())
            if (name != made)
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
