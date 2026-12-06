/**
 * @file ToolPanel.cpp
 * @brief A Python tool's form and its Run, Cancel and Edit Source; see ToolPanel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "ToolPanel.hpp"
#include "EditorController.hpp"
#include "Participants.hpp"
#include "RunController.hpp"
#include "ToolCatalog.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IProject.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimeZone>
#include <QToolButton>
#include <QVBoxLayout>

#include <climits>
#include <functional>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
/** @brief The categories of IModelInstance::selection() kinds 1 to 4. */
const char *const categories[] = {nullptr, "node", "link", "subcatchment", "gage"};

QString isoTime(const QDateTime &time)
{
    return time.toUTC().toString("yyyy-MM-ddTHH:mm:ss");
}
/** @brief An ISO date-time without an offset, read as UTC wall clock. */
QDateTime utcTime(const QString &text)
{
    auto time = QDateTime::fromString(text, Qt::ISODate);
    time.setTimeZone(QTimeZone::UTC);
    return time;
}
/** @brief Two widgets on one form row. */
QWidget *pair(QWidget *first, QWidget *second)
{
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(first, 1);
    layout->addWidget(second);
    return row;
}
QStringList names(const QJsonValue &value)
{
    QStringList list;
    for (const auto &item : value.toArray())
        list << item.toString();
    return list;
}
}

void ToolParameterModel::setParameters(const QVariantList &parameters)
{
    QJsonObject values;
    for (const auto &item : parameters) {
        const auto parameter = item.toMap();
        const auto name = parameter["name"].toString();
        const auto type = parameter["type"].toString();
        bool kept = false;
        for (const auto &old : std::as_const(mParameters)) {
            const auto previous = old.toMap();
            if (previous["name"] == name && previous["type"] == type && mValues.contains(name)) {
                values[name] = mValues[name];
                kept = true;
            }
        }
        if (kept)
            continue;
        if (type == "DateTimeRange") {
            auto start = utcTime(parameter["start"].toString());
            if (!start.isValid())
                start = QDateTime(QDate::currentDate(), QTime(0, 0), QTimeZone::UTC);
            auto end = utcTime(parameter["end"].toString());
            if (!end.isValid())
                end = start.addDays(1);
            values[name] = QJsonArray{isoTime(start), isoTime(end)};
        } else if (parameter.contains("default") && !parameter["default"].isNull()) {
            values[name] = QJsonValue::fromVariant(parameter["default"]);
        }
    }
    mParameters = parameters;
    mValues = values;
    emit parametersChanged();
}

void ToolParameterModel::setValue(const QString &name, const QJsonValue &value)
{
    mValues[name] = value;
}

ToolPanel::ToolPanel(const QString &id, ToolCatalog *catalog, RunController *runs,
                     EditorController *editor, ExtensionHost *host, const QString &prefix,
                     QWidget *parent)
    : QWidget(parent), mId(id), mCatalog(catalog), mRuns(runs), mEditor(editor), mHost(host),
      mPrefix(prefix), mModel(new ToolParameterModel(this))
{
    setObjectName(prefix + ".tool.panel." + id);
    auto *layout = new QVBoxLayout(this);
    mDescription = new QLabel(this);
    mDescription->setObjectName(name("description"));
    mDescription->setTextFormat(Qt::PlainText);
    mDescription->setWordWrap(true);
    layout->addWidget(mDescription);
    // The host's dock scrolls a long form.
    mForm = new QWidget(this);
    mLayout = new QFormLayout(mForm);
    mLayout->setContentsMargins(0, 0, 0, 0);
    mLayout->setRowWrapPolicy(QFormLayout::WrapAllRows);
    layout->addWidget(mForm);
    mIsolated = new QCheckBox(tr("Run isolated (separate process)"), this);
    mIsolated->setObjectName(name("isolated"));
    mIsolated->setToolTip(tr("Run the tool in a child process with its environment's Python: it "
                             "cannot block or end SWMMVis, and it works on a copy of the model"));
    layout->addWidget(mIsolated);
    auto *buttons = new QHBoxLayout;
    mRun = new QPushButton(tr("Run"), this);
    mRun->setObjectName(name("run"));
    mCancel = new QPushButton(tr("Cancel"), this);
    mCancel->setObjectName(name("cancel"));
    auto *source = new QPushButton(tr("Edit Source"), this);
    source->setObjectName(name("edit-source"));
    source->setToolTip(tr("Open the tool's file in an editor tab"));
    buttons->addWidget(mRun);
    buttons->addWidget(mCancel);
    buttons->addStretch(1);
    buttons->addWidget(source);
    layout->addLayout(buttons);
    mStatus = new QLabel(this);
    mStatus->setObjectName(name("status"));
    mStatus->setTextFormat(Qt::PlainText);
    mStatus->setWordWrap(true);
    mStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(mStatus);
    // Kept at its natural height: the host puts the tool's latest run (Results and Messages)
    // right below it, and the dock's spare height below that.
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

    connect(mRun, &QPushButton::clicked, this, &ToolPanel::run);
    connect(mCancel, &QPushButton::clicked, this, [this]() {
        if (mRuns)
            mRuns->cancelTool();
    });
    connect(source, &QPushButton::clicked, this, [this]() {
        const auto tool = mCatalog ? mCatalog->tool(mId) : QVariantMap();
        if (mEditor && !tool.isEmpty())
            mEditor->open(tool["file"].toString(), tool["line"].toInt());
    });
    connect(mModel, &ToolParameterModel::parametersChanged, this, &ToolPanel::rebuild);
    const auto load = [this]() {
        const auto tool = mCatalog->tool(mId);
        mDescription->setText(tool["description"].toString());
        mDescription->setVisible(!mDescription->text().isEmpty());
        // Coupling and participant configurations have their own mode; a tool's box starts as
        // the tool asks and follows a change of what it asks.
        const auto kind = tool["kind"].toString();
        mIsolated->setVisible(kind != "coupling" && kind != "participant");
        const bool asks = tool["isolated"].toBool();
        if (mAsksIsolated != asks)
            mIsolated->setChecked(asks);
        mAsksIsolated = asks;
        mModel->setParameters(tool["parameters"].toList());
    };
    connect(catalog, &ToolCatalog::toolChanged, this, [this, load](const QString &changed) {
        if (changed == mId && mCatalog)
            load();
    });
    connect(runs, &RunController::changed, this, &ToolPanel::updateButtons);
    load();
    updateButtons();
}

void ToolPanel::rebuild()
{
    while (mLayout->rowCount() > 0)
        mLayout->removeRow(0);
    for (const auto &item : mModel->parameters()) {
        const auto parameter = item.toMap();
        auto *widget = field(parameter);
        auto help = parameter["help"].toString();
        widget->setToolTip(help);
        mLayout->addRow(parameter["label"].toString(), widget);
        if (parameter["type"].toString() == "Objects")
            help = (help + ' ' + tr("Filled from the map selection.")).trimmed();
        if (help.isEmpty())
            continue;
        auto *note = new QLabel(help);
        note->setObjectName(name("param." + parameter["name"].toString() + ".help"));
        note->setTextFormat(Qt::PlainText);
        note->setWordWrap(true);
        auto font = note->font();
        font.setPointSizeF(font.pointSizeF() * 0.9);
        note->setFont(font);
        mLayout->addRow(note);
    }
}

QWidget *ToolPanel::field(const QVariantMap &parameter)
{
    const auto key = parameter["name"].toString();
    const auto type = parameter["type"].toString();
    const auto label = parameter["label"].toString();
    const auto fieldName = name("param." + key);
    const auto current = mModel->value(key);
    const auto set = [model = mModel, key](const QJsonValue &value) {
        model->setValue(key, value);
    };
    const auto browse = [this, fieldName](const std::function<void()> &choose) {
        auto *button = new QToolButton;
        button->setText(tr("Browse…"));
        button->setObjectName(fieldName + ".browse");
        connect(button, &QToolButton::clicked, this, choose);
        return button;
    };

    if (type == "Session") {
        auto *combo = new QComboBox;
        combo->setObjectName(fieldName);
        for (auto *candidate : mHost->instances())
            if (candidate->isOpen())
                combo->addItem(candidate->title(), candidate->id().toString(QUuid::WithoutBraces));
        auto id = current.toString();
        if (id.isEmpty() && mHost->activeInstance())
            id = mHost->activeInstance()->id().toString(QUuid::WithoutBraces);
        combo->setCurrentIndex(std::max(0, combo->findData(id)));
        set(combo->currentData().toString());
        connect(combo, &QComboBox::currentIndexChanged, combo,
                [combo, set]() { set(combo->currentData().toString()); });
        return combo;
    }
    if (type == "Objects") {
        const auto category = parameter["category"].toString();
        auto *edit = new QLineEdit;
        edit->setObjectName(fieldName);
        edit->setPlaceholderText(tr("Names of %1s, separated by commas").arg(category));
        const auto selected = [this, category]() {
            QStringList list;
            if (auto *model = instance())
                for (const auto &entry : model->selection()) {
                    const int kind = entry["type"].toInt();
                    if (kind >= 1 && kind <= 4 && category == categories[kind])
                        list << entry["name"].toString();
                }
            return list;
        };
        const auto show = [edit, set](const QStringList &list) {
            edit->setText(list.join(", "));
            set(QJsonArray::fromStringList(list));
        };
        show(current.isArray() ? names(current) : selected());
        connect(edit, &QLineEdit::textEdited, edit, [set](const QString &text) {
            QStringList list;
            for (const auto &part : text.split(','))
                if (!part.trimmed().isEmpty())
                    list << part.trimmed();
            set(QJsonArray::fromStringList(list));
        });
        auto *use = new QToolButton;
        use->setText(tr("Use Selection"));
        use->setObjectName(fieldName + ".use-selection");
        use->setToolTip(tr("Fill in the selected %1s").arg(category));
        connect(use, &QToolButton::clicked, edit, [show, selected]() { show(selected()); });
        return pair(edit, use);
    }
    if (type == "Layer") {
        auto *combo = new QComboBox;
        combo->setObjectName(fieldName);
        auto *model = instance();
        if (model && model->project())
            for (const auto &layer : model->project()->layers())
                combo->addItem(layer["title"].toString(), layer["id"].toString());
        const auto id = current.toObject()["id"].toString();
        if (!id.isEmpty() && combo->findData(id) >= 0)
            combo->setCurrentIndex(combo->findData(id));
        const auto update = [combo, set]() {
            set(combo->currentIndex() < 0
                    ? QJsonValue()
                    : QJsonValue(QJsonObject{{"id", combo->currentData().toString()},
                                             {"title", combo->currentText()}}));
        };
        update();
        connect(combo, &QComboBox::currentIndexChanged, combo, update);
        return combo;
    }
    if (type == "Results1D" || type == "Results2D") {
        auto *combo = new QComboBox;
        combo->setObjectName(fieldName);
        combo->setEditable(true);
        const QString kind = type == "Results1D" ? "1d" : "2d";
        if (auto *model = instance())
            for (const auto &result : model->results())
                if (result["kind"].toString() == kind)
                    combo->addItem(result["resultsPath"].toString());
        combo->setCurrentText(current.isString()
                                  ? current.toString()
                                  : (combo->count() ? combo->itemText(0) : QString()));
        set(combo->currentText());
        connect(combo, &QComboBox::currentTextChanged, combo,
                [set](const QString &text) { set(text); });
        const auto filter = kind == "1d" ? tr("SWMM results (*.out)") : tr("All files (*)");
        return pair(combo, browse([this, combo, label, filter]() {
                        const auto path =
                            QFileDialog::getOpenFileName(this, label, combo->currentText(), filter);
                        if (!path.isEmpty())
                            combo->setCurrentText(path);
                    }));
    }
    if (type == "FileIn" || type == "FileOut" || type == "FolderIn" || type == "FolderOut") {
        auto *edit = new QLineEdit(current.toString());
        edit->setObjectName(fieldName);
        set(edit->text());
        connect(edit, &QLineEdit::textChanged, edit, [set](const QString &text) { set(text); });
        const auto filter = parameter["filter"].toString();
        return pair(edit, browse([this, edit, label, type, filter]() {
                        const auto path =
                            type == "FileIn"
                                ? QFileDialog::getOpenFileName(this, label, edit->text(), filter)
                            : type == "FileOut"
                                ? QFileDialog::getSaveFileName(this, label, edit->text(), filter)
                                : QFileDialog::getExistingDirectory(this, label, edit->text());
                        if (!path.isEmpty())
                            edit->setText(path);
                    }));
    }
    if (type == "Float") {
        auto *spin = new QDoubleSpinBox;
        spin->setObjectName(fieldName);
        spin->setDecimals(parameter["decimals"].toInt());
        spin->setRange(parameter["minimum"].isNull() ? -1e12 : parameter["minimum"].toDouble(),
                       parameter["maximum"].isNull() ? 1e12 : parameter["maximum"].toDouble());
        if (const auto unit = parameter["unit"].toString(); !unit.isEmpty())
            spin->setSuffix(" " + unit);
        spin->setValue(current.toDouble(parameter["default"].toDouble()));
        set(spin->value());
        connect(spin, &QDoubleSpinBox::valueChanged, spin, [set](double value) { set(value); });
        return spin;
    }
    if (type == "Integer") {
        auto *spin = new QSpinBox;
        spin->setObjectName(fieldName);
        spin->setRange(parameter["minimum"].isNull() ? INT_MIN : parameter["minimum"].toInt(),
                       parameter["maximum"].isNull() ? INT_MAX : parameter["maximum"].toInt());
        spin->setValue(current.toInt(parameter["default"].toInt()));
        set(spin->value());
        connect(spin, &QSpinBox::valueChanged, spin, [set](int value) { set(value); });
        return spin;
    }
    if (type == "Boolean") {
        auto *check = new QCheckBox;
        check->setObjectName(fieldName);
        check->setChecked(current.toBool(parameter["default"].toBool()));
        set(check->isChecked());
        connect(check, &QCheckBox::toggled, check, [set](bool on) { set(on); });
        return check;
    }
    if (type == "Choice") {
        auto *combo = new QComboBox;
        combo->setObjectName(fieldName);
        combo->addItems(parameter["options"].toStringList());
        combo->setCurrentText(current.toString(parameter["default"].toString()));
        set(combo->currentText());
        connect(combo, &QComboBox::currentTextChanged, combo,
                [set](const QString &text) { set(text); });
        return combo;
    }
    if (type == "DateTimeRange") {
        const auto times = current.toArray();
        const auto edit = [&](const QString &part, const QJsonValue &value) {
            auto *time = new QDateTimeEdit;
            time->setObjectName(fieldName + "." + part);
            time->setTimeZone(QTimeZone::UTC);
            time->setDisplayFormat("yyyy-MM-dd HH:mm");
            time->setCalendarPopup(true);
            time->setDateTime(utcTime(value.toString()));
            return time;
        };
        auto *start = edit("start", times.at(0));
        auto *end = edit("end", times.at(1));
        const auto update = [start, end, set]() {
            set(QJsonArray{isoTime(start->dateTime()), isoTime(end->dateTime())});
        };
        connect(start, &QDateTimeEdit::dateTimeChanged, start, update);
        connect(end, &QDateTimeEdit::dateTimeChanged, end, update);
        auto *row = new QWidget;
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(start, 1);
        layout->addWidget(new QLabel(tr("to")));
        layout->addWidget(end, 1);
        return row;
    }
    // Text and TimeSeriesName.
    auto *edit = new QLineEdit(current.toString(parameter["default"].toString()));
    edit->setObjectName(fieldName);
    set(edit->text());
    connect(edit, &QLineEdit::textChanged, edit, [set](const QString &text) { set(text); });
    return edit;
}

IModelInstance *ToolPanel::instance() const
{
    // The model of the first Session parameter, else the active one.
    for (const auto &item : mModel->parameters()) {
        const auto parameter = item.toMap();
        if (parameter["type"].toString() != "Session")
            continue;
        const auto id = mModel->value(parameter["name"].toString()).toString();
        for (auto *candidate : mHost->instances())
            if (candidate->isOpen() && candidate->id().toString(QUuid::WithoutBraces) == id)
                return candidate;
        break;
    }
    return mHost->activeInstance();
}

QString ToolPanel::problem() const
{
    auto *model = instance();
    for (const auto &item : mModel->parameters()) {
        const auto parameter = item.toMap();
        const auto type = parameter["type"].toString();
        const auto label = parameter["label"].toString();
        const auto value = mModel->value(parameter["name"].toString());
        if (type == "Session" && !model)
            return tr("Open a model for %1.").arg(label);
        if (type == "Objects") {
            const auto category = parameter["category"].toString();
            const auto list = names(value);
            if (list.isEmpty())
                return tr("Enter at least one %1 for %2.").arg(category, label);
            if (!parameter["multiple"].toBool() && list.size() > 1)
                return tr("Enter one %1 for %2.").arg(category, label);
            QStringList unknown;
            for (const auto &object : list)
                if (!model || model->attributes(category, object).isEmpty())
                    unknown << object;
            if (!unknown.isEmpty())
                return tr("Not in the model, for %1: %2.").arg(label, unknown.join(", "));
        }
        if (type == "Layer" && value.toObject()["id"].toString().isEmpty())
            return tr("Choose a layer for %1.").arg(label);
        if ((type == "Results1D" || type == "Results2D" || type == "FileIn") &&
            !QFileInfo(value.toString()).isFile())
            return tr("Choose an existing file for %1.").arg(label);
        if (type == "FolderIn" && !QFileInfo(value.toString()).isDir())
            return tr("Choose an existing folder for %1.").arg(label);
        if ((type == "FileOut" || type == "FolderOut") && value.toString().trimmed().isEmpty())
            return tr("Enter where %1 is written.").arg(label);
    }
    return {};
}

void ToolPanel::run()
{
    if (!mCatalog || !mRuns)
        return;
    const auto tool = mCatalog->tool(mId);
    if (tool.isEmpty()) {
        mStatus->setText(tr("This tool is no longer in its file."));
        return;
    }
    if (const auto why = problem(); !why.isEmpty()) {
        mStatus->setText(why);
        return;
    }
    if (tool["kind"] == "participant") {
        // Attach to the active model, or detach.
        const auto configuration = tool["configuration"].toMap();
        const auto toolId = configuration["tool"].toString();
        const auto model = mParticipants ? mParticipants->attachedModel(toolId) : QString();
        QString why = tr("Run participants are unavailable.");
        if (!model.isEmpty()) {
            mParticipants->detachConfiguration(toolId);
            mStatus->setText(tr("Detached from %1.").arg(model));
        } else if (mParticipants && mParticipants->attachConfiguration(configuration, &why)) {
            mStatus->setText(tr("Attached to %1: it takes part in each run you start. History "
                                "has a record of each run.")
                                 .arg(mParticipants->attachedModel(toolId)));
        } else {
            mStatus->setText(why);
        }
        return;
    }
    QString session;
    for (const auto &item : mModel->parameters())
        if (item.toMap()["type"].toString() == "Session") {
            session = mModel->value(item.toMap()["name"].toString()).toString();
            break;
        }
    QString why;
    auto chosen = tool;
    chosen["isolated"] = mIsolated->isChecked();
    const auto folder = tool["kind"] == "coupling"
                            ? mRuns->startCoupling(tool["configuration"].toMap(), &why)
                            : mRuns->startTool(chosen, mModel->values(), session, &why);
    mStatus->setText(folder.isEmpty()
                         ? why
                         : tr("Running. History in the Analysis Toolbox shows its progress and "
                              "results. Record: %1")
                               .arg(QDir::toNativeSeparators(folder)));
    updateButtons();
}

void ToolPanel::updateButtons()
{
    const bool mine = mRuns && mRuns->tool() == mId;
    if (mRunning && !mine)
        mStatus->setText(tr("Finished. History in the Analysis Toolbox has its outcome and "
                            "results."));
    mRunning = mine;
    mRun->setEnabled(mRuns && mRuns->state() == "idle");
    mCancel->setEnabled(mine && mRuns->state() == "running");
}
}
