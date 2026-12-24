/**
 * @file EnvironmentPreferences.cpp
 * @brief Preferences ▸ Python and ▸ Python editor; see EnvironmentPreferences.hpp.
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
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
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

/**
 * @brief Ask for a new environment's name and folder (empty for the default folder); confirm
 * names the action on the accepting button.
 */
bool askNew(QWidget *parent, const QString &title, const QString &confirm,
            const EnvironmentModel *model, QString *name, QString *folder)
{
#ifdef Q_OS_WIN
    const bool windows = true;
    // The system setting that lets a path pass 260 characters.
    const bool longPaths =
        QSettings(R"(HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Control\FileSystem)",
                  QSettings::NativeFormat)
            .value("LongPathsEnabled")
            .toInt() == 1;
#else
    const bool windows = false;
    const bool longPaths = true;
#endif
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
    // Windows only: the folder's length, and how to turn long paths on while they are off.
    auto *note = new QLabel;
    note->setWordWrap(true);
    note->setForegroundRole(QPalette::PlaceholderText);
    auto *longPathsOff = new QLabel(
        text("Long paths are turned off on this computer. <a href=\"#\">How to turn them on…</a>"));
    longPathsOff->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(confirm);
    form->addRow(text("Name"), nameEdit);
    form->addRow(text("Folder"), folderRow);
    form->addRow(QString(), note);
    form->addRow(QString(), longPathsOff);
    form->addRow(problem);
    form->addRow(buttons);
    form->setRowVisible(note, windows);
    form->setRowVisible(longPathsOff, windows && !longPaths);
    const auto validate = [=]() {
        QString why;
        const bool ok = model->isNewName(nameEdit->text(), &why);
        problem->setText(nameEdit->text().isEmpty() ? QString() : why);
        const auto usual = EnvironmentController::defaultFolder(
            nameEdit->text().isEmpty() ? text("<name>") : nameEdit->text());
        folderEdit->setPlaceholderText(QDir::toNativeSeparators(usual));
        const auto typed = folderEdit->text().trimmed();
        note->setText(EnvironmentModel::folderNote(windows, typed.isEmpty() ? usual : typed));
        buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
    };
    QObject::connect(nameEdit, &QLineEdit::textChanged, &dialog, validate);
    QObject::connect(folderEdit, &QLineEdit::textChanged, &dialog, validate);
    QObject::connect(longPathsOff, &QLabel::linkActivated, &dialog, [&dialog]() {
        QMessageBox::information(
            &dialog, text("Long paths on Windows"),
            text("Windows stops a file path at 260 characters unless long paths are turned on. "
                 "An administrator can turn them on in the Group Policy editor (Computer "
                 "Configuration > Administrative Templates > System > Filesystem > Enable Win32 "
                 "long paths), or in the Registry Editor by setting LongPathsEnabled to 1 under "
                 "HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\FileSystem. Then "
                 "start SWMMVis again."));
    });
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

/** @brief Draws the Name column: the name, then the row's tags (EnvironmentModel::TagsRole) as
 * chips: read-only, default, running. */
class NameDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        QStyledItemDelegate::paint(painter, option, index); // the cell and the name
        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        const QFontMetrics metrics(chipFont(item.font));
        const int height = metrics.height() + 2;
        int x = item.rect.left() + nameWidth(item);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setFont(chipFont(item.font));
        for (const auto &tag : index.data(EnvironmentModel::TagsRole).toStringList()) {
            const auto label = chipLabel(tag);
            const QRect chip(x, item.rect.center().y() - height / 2,
                             metrics.horizontalAdvance(label) + 2 * padding, height);
            if (chip.right() > item.rect.right())
                break; // The column is too narrow; the tooltip and the screen-reader text remain.
            const bool running = tag == QLatin1String("running");
            auto fill = running ? stateTint(item.palette, Tone::Good)
                                : item.palette.color(QPalette::AlternateBase);
            if (tag == QLatin1String("default")) {
                fill = item.palette.color(QPalette::Highlight);
                fill.setAlpha(60);
            }
            painter->setPen(Qt::NoPen);
            painter->setBrush(item.palette.color(QPalette::Base)); // opaque on a selected row
            painter->drawRoundedRect(chip, height / 2.0, height / 2.0);
            painter->setBrush(fill);
            painter->setPen(item.palette.color(QPalette::Mid));
            painter->drawRoundedRect(chip, height / 2.0, height / 2.0);
            painter->setPen(running ? stateColor(item.palette, Tone::Good)
                                    : item.palette.color(QPalette::Text));
            painter->drawText(chip, Qt::AlignCenter, label);
            x = chip.right() + gap;
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        auto size = QStyledItemDelegate::sizeHint(option, index);
        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        const QFontMetrics metrics(chipFont(item.font));
        for (const auto &tag : index.data(EnvironmentModel::TagsRole).toStringList())
            size.rwidth() += metrics.horizontalAdvance(chipLabel(tag)) + 2 * padding + gap;
        return size;
    }

private:
    static constexpr int padding = 6;
    static constexpr int gap = 4;
    static QFont chipFont(QFont font)
    {
        font.setPointSizeF(font.pointSizeF() * 0.85);
        return font;
    }
    static QString chipLabel(const QString &tag)
    {
        return tag == QLatin1String("read-only") ? text("read-only")
               : tag == QLatin1String("default") ? text("default")
                                                 : text("running");
    }
    /** @brief Where the name ends: the cell's text margin, the name and a gap. */
    static int nameWidth(const QStyleOptionViewItem &item)
    {
        const auto *style = item.widget ? item.widget->style() : QApplication::style();
        return style->pixelMetric(QStyle::PM_FocusFrameHMargin, &item, item.widget) + 1 +
               item.fontMetrics.horizontalAdvance(item.text) + 2 * gap;
    }
};

/** @brief A button whose text is in the error color of the theme: for an action that deletes. */
class DangerButton final : public QPushButton
{
public:
    explicit DangerButton(const QString &label) : QPushButton(label) { recolor(); }

protected:
    void changeEvent(QEvent *event) override
    {
        QPushButton::changeEvent(event);
        if (event->type() == QEvent::PaletteChange && !mRecoloring)
            recolor();
    }

private:
    void recolor()
    {
        mRecoloring = true;
        setStyleSheet(QStringLiteral("QPushButton:enabled { color: %1; }")
                          .arg(stateColor(palette(), Tone::Bad).name()));
        mRecoloring = false;
    }
    bool mRecoloring = false; ///< setStyleSheet() can send a PaletteChange of its own.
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
    auto *intro = new QLabel(text("Each environment is made from the Python that ships with "
                                  "SWMMVis and adds its own packages."));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    // Above the table: on the left what makes an environment, on the right what acts on the
    // selected one, with Remove… set apart.
    auto *row = new QHBoxLayout;
    const auto button = [row, name](const char *part, QPushButton *widget, const QString &tip) {
        widget->setObjectName(name(part));
        widget->setToolTip(tip);
        row->addWidget(widget);
        return widget;
    };
    auto *make = button("create", new QPushButton(text("Create…")),
                        text("Make an environment from SWMMVis's Python"));
    make->setProperty("chromePrimary", true); // the application's accent button
    auto *clone = button("clone", new QPushButton(text("Clone…")),
                         text("Make an environment with the selected one's packages"));
    const int space = row->spacing() < 0 ? 8 : row->spacing();
    row->addSpacing(2 * space);
    row->addStretch();
    auto *check = button("check", new QPushButton(text("Check")),
                         text("Check the selected environment's status"));
    auto *repair = button("repair", new QPushButton(text("Repair")),
                          text("Make the selected environment use this SWMMVis's Python again"));
    auto *packages = button("packages", new QPushButton(text("Packages")),
                            text("Install, upgrade, uninstall or list packages"));
    auto *menu = new QMenu(packages);
    packages->setMenu(menu);
    auto *install = menu->addAction(text("Install…"));
    auto *upgrade = menu->addAction(text("Upgrade…"));
    auto *uninstall = menu->addAction(text("Uninstall…"));
    auto *list = menu->addAction(text("List"));
    row->addSpacing(2 * space);
    auto *remove = button("remove", new DangerButton(text("Remove…")),
                          text("Delete the selected environment's folder"));
    layout->addLayout(row);

    auto *table = new QTableView;
    table->setObjectName(name("environments"));
    table->setModel(model);
    table->setItemDelegateForColumn(EnvironmentModel::Name, new NameDelegate(table));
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
    layout->addWidget(table, 1); // the table takes the page's spare height

    // What the running job does, with its log and a way to stop it; hidden while nothing runs.
    auto *progress = new QWidget;
    progress->setObjectName(name("progress"));
    auto *progressRow = new QHBoxLayout(progress);
    progressRow->setContentsMargins(0, 0, 0, 0);
    auto *progressText = new QLabel;
    progressText->setObjectName(name("progress.text"));
    auto *showLog = new QPushButton(text("Show log"));
    showLog->setObjectName(name("progress.log"));
    showLog->setFlat(true);
    showLog->setToolTip(text("Show this job's output in the Python Console"));
    auto *cancel = new QPushButton(text("Cancel"));
    cancel->setObjectName(name("progress.cancel"));
    progressRow->addWidget(progressText, 1);
    progressRow->addWidget(showLog);
    progressRow->addWidget(cancel);
    layout->addWidget(progress);
    const auto showProgress = [controller, progress, progressText, cancel]() {
        progress->setVisible(controller->busy());
        progressText->setText(controller->activity());
        cancel->setEnabled(controller->cancelable());
        cancel->setToolTip(controller->cancelable() ? text("Stop this job")
                                                    : text("This job cannot be stopped part-way"));
    };
    QObject::connect(controller, &EnvironmentController::changed, progress, showProgress);
    QObject::connect(showLog, &QPushButton::clicked, controller, &EnvironmentController::showLog);
    QObject::connect(cancel, &QPushButton::clicked, controller, &EnvironmentController::cancel);
    showProgress();

    auto *start = new QHBoxLayout;
    auto *startLabel = new QLabel(text("Start Python in"));
    auto startFont = startLabel->font();
    startFont.setBold(true);
    startLabel->setFont(startFont);
    auto *choice = new QComboBox;
    choice->setObjectName(name("default"));
    startLabel->setBuddy(choice);
    auto *applied = new QLabel(text("Used unless a project's workspace picks its own. Applied by "
                                    "OK or Apply."));
    applied->setObjectName(name("default.note"));
    applied->setWordWrap(true);
    start->addWidget(startLabel);
    start->addWidget(choice);
    start->addWidget(applied, 1);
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

    auto *noteRow = new QHBoxLayout;
    auto *note = new QLabel(text("Packages come from the Python Package Index through pip."));
    note->setObjectName(name("packages.note"));
    note->setTextFormat(Qt::PlainText);
    auto *details = new QPushButton(text("Offline and proxy use…"));
    details->setObjectName(name("packages.details"));
    details->setFlat(true);
    noteRow->addWidget(note);
    noteRow->addWidget(details);
    noteRow->addStretch();
    layout->addLayout(noteRow);
    QObject::connect(details, &QPushButton::clicked, page, [page]() {
        QMessageBox::information(
            page, text("Offline and proxy use"),
            text("Package operations run pip in the selected environment. Output goes to the "
                 "Python Console (channel env:<name>) and a log in the environment's folder.\n\n"
                 "Offline mode and the proxy follow the application's network settings: offline, "
                 "pip installs only from SWMMVis's own wheels and files you choose; proxy "
                 "passwords are not passed on.\n\n"
                 "SWMMVis's own packages (the engine bindings, swmmvis, NumPy and pip) are "
                 "protected and cannot be replaced."));
    });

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
        if (askNew(page, text("Create environment"), text("Create"), model, &name, &folder))
            controller->create(name, folder);
    });
    QObject::connect(clone, &QPushButton::clicked, page, [=]() {
        const auto source = selected();
        QString name, folder;
        if (askNew(page, text("Clone %1").arg(source), text("Clone"), model, &name, &folder))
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
}

void EnvironmentPreferencesFactory::reset()
{
    if (mDefault)
        mDefault->setCurrentIndex(0);
}

EditorPreferencesFactory::EditorPreferencesFactory(QString objectPrefix)
    : mPrefix(std::move(objectPrefix))
{
}

QString EditorPreferencesFactory::title() const
{
    return text("Python editor");
}

QWidget *EditorPreferencesFactory::create(ISettings *settings)
{
    mSettings = settings;
    auto *page = new QWidget; // the application names the page itself
    auto *layout = new QVBoxLayout(page);
    auto *heading = new QLabel(text("Python editor"));
    auto headingFont = heading->font();
    headingFont.setBold(true);
    headingFont.setPointSizeF(headingFont.pointSizeF() * 1.2);
    heading->setFont(headingFont);
    layout->addWidget(heading);
    auto *format = new QCheckBox(text("Format on save"));
    format->setObjectName(mPrefix + ".preferences.format-on-save");
    format->setToolTip(text("Format a file with ruff when the editor saves it"));
    format->setChecked(settings->value("formatOnSave", true).toBool());
    auto *lint = new QCheckBox(text("Lint on save"));
    lint->setObjectName(mPrefix + ".preferences.lint-on-save");
    lint->setToolTip(text("Check a file with ruff when the editor saves it"));
    lint->setChecked(settings->value("lintOnSave", true).toBool());
    layout->addWidget(format);
    layout->addWidget(lint);
    layout->addStretch(1);
    mFormat = format;
    mLint = lint;
    return page;
}

void EditorPreferencesFactory::apply()
{
    if (mFormat && mLint && mSettings) {
        mSettings->setValue("formatOnSave", mFormat->isChecked());
        mSettings->setValue("lintOnSave", mLint->isChecked());
    }
}

void EditorPreferencesFactory::reset()
{
    for (auto *box : {mFormat.data(), mLint.data()})
        if (box)
            box->setChecked(true);
}
}
