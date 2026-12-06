/**
 * @file ToolPanel.hpp
 * @brief A Python tool's panel in the Analysis Toolbox: a form built from its parameters, Run
 * isolated, and Run, Cancel and Edit Source.
 * @details ToolParameterModel holds a tool's parameters (as ToolCatalog lists them) and their
 * values, as JSON-ready values by name; ToolPanel is the form that shows and edits them. Laid out
 * as the design's tool panel, top to bottom (the host's dock gives the title, and its run history
 * follows): the tool's description; each field under its label, with the parameter's help below
 * it ("Filled from the map selection." too for objects); "Run isolated (separate process)",
 * checked when the tool asks to be isolated, for this panel's runs, and hidden for coupling and
 * participant configurations, which have their own mode; the buttons; the status line.
 *
 * A field's objectName is `<prefix>.tool.param.<name>` (a date-time range has `.start` and
 * `.end`) and its help's `<prefix>.tool.param.<name>.help`. The description, Run isolated, Run,
 * Cancel, Edit Source and the status line are `<prefix>.tool.description`, `.isolated`, `.run`,
 * `.cancel`, `.edit-source` and `.status`; the panel is `<prefix>.tool.panel.<tool id>`.
 *
 * Fields by type: Session, a list of the open models (the active one first chosen); Objects,
 * names separated by commas, filled from the selection of that category, with Use Selection;
 * Layer, the model's project layers; Results1D and Results2D, the model's loaded results of that
 * kind or a file chosen with Browse; files and folders, a path with Browse; Float and Integer,
 * spin boxes with the tool's limits and unit; Boolean, a check box; Text and TimeSeriesName, a
 * line; Choice, a list; DateTimeRange, two UTC date-times.
 *
 * Run checks the values a tool cannot do without (an open model, objects that are in the model,
 * a layer, existing input files and folders, where to write), then starts the tool through
 * RunController::startTool(), or a coupling configuration's run through startCoupling(); the
 * status line says what happened. When the tool's file changes,
 * the form follows its parameters and keeps the values of the ones that stayed.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QJsonObject>
#include <QJsonValue>
#include <QPointer>
#include <QVariantList>
#include <QWidget>

#include <optional>

class QCheckBox;
class QFormLayout;
class QLabel;
class QPushButton;

namespace OpenSWMM::Sdk
{
class ExtensionHost;
class IModelInstance;
}

namespace SwmmvisAutomation
{
class EditorController;
class Participants;
class RunController;
class ToolCatalog;

/** @brief A tool's parameters and their values; GUI thread. */
class ToolParameterModel final : public QObject
{
    Q_OBJECT
public:
    explicit ToolParameterModel(QObject *parent = nullptr) : QObject(parent) {}
    /** @brief Set the parameters; a parameter with the same name and type keeps its value, any
     * other starts at the default its schema gives (none for model-dependent types). */
    void setParameters(const QVariantList &parameters);
    QVariantList parameters() const { return mParameters; }
    /** @brief A value; undefined when none is set. */
    QJsonValue value(const QString &name) const { return mValues.value(name); }
    void setValue(const QString &name, const QJsonValue &value);
    /** @brief Every set value by name. */
    QJsonObject values() const { return mValues; }

signals:
    /** @brief The parameters changed; values may have been reset. */
    void parametersChanged();

private:
    QVariantList mParameters;
    QJsonObject mValues;
};

/** @brief The form of one tool; GUI thread. */
class ToolPanel final : public QWidget
{
    Q_OBJECT
public:
    /** @brief Create the panel of tool id. All pointers are borrowed and outlive it.
     * @param[in] prefix `ext.<plugin id>`. */
    ToolPanel(const QString &id, ToolCatalog *catalog, RunController *runs,
              EditorController *editor, OpenSWMM::Sdk::ExtensionHost *host, const QString &prefix,
              QWidget *parent = nullptr);
    /** @brief Attach and detach participant run configurations through participants.
     * @param[in] participants Borrowed; may be null. */
    void setParticipants(Participants *participants) { mParticipants = participants; }

private:
    void rebuild();
    QWidget *field(const QVariantMap &parameter);
    void run();
    QString problem() const;
    void updateButtons();
    OpenSWMM::Sdk::IModelInstance *instance() const;
    QString name(const QString &part) const { return mPrefix + ".tool." + part; }

    QString mId;
    QPointer<ToolCatalog> mCatalog;
    QPointer<RunController> mRuns;
    QPointer<Participants> mParticipants;
    QPointer<EditorController> mEditor;
    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    QString mPrefix;
    ToolParameterModel *mModel = nullptr;
    QLabel *mDescription = nullptr;
    QWidget *mForm = nullptr;
    QFormLayout *mLayout = nullptr;
    QCheckBox *mIsolated = nullptr;
    std::optional<bool> mAsksIsolated; ///< Whether the tool asked to be isolated, once loaded.
    QPushButton *mRun = nullptr;
    QPushButton *mCancel = nullptr;
    QLabel *mStatus = nullptr;
    bool mRunning = false; ///< This tool's run is the current one.
};
}
