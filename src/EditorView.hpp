/**
 * @file EditorView.hpp
 * @brief An editor tab: one ScriptDocument in a CodeEdit, with its commands and a find bar.
 * @details The toolbar has Save, Run, Run Interactive, Run Isolated, Debug (a job under the
 * debugger), Debug Isolated, Run Selection, Run Cell and Stop, and, while a debug session is
 * active, Continue, Step Over, Step Into and Step Out (enabled while it is paused). Comment, Find, Go to Line, Complete, Go to Definition, Rename
 * and Organize Imports are commands of the view too, also in the text's context menu, as is Save
 * Script as Tool. The view sends file, run, debug and language commands to EditorController and
 * edits the text itself; a click in the text's margin toggles that line's breakpoint through the
 * controller. objectNames, under `<prefix>.editor`: `view`, `text` (the CodeEdit), the actions
 * (`save`, `run`, `run-interactive`, `run-isolated`, `debug-job`, `debug-isolated`,
 * `run-selection`, `run-cell`, `stop`, `debug-continue`, `debug-step-over`, `debug-step-into`, `debug-step-out`,
 * `comment`, `find`, `go-to-line`, `complete`, `go-to-definition`, `rename`, `organize-imports`,
 * `save-as-tool`), `completions` (the completion popup), `find.text` and `find.replace`.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/IUiHost.hpp>

#include <QJsonObject>
#include <QPointer>
#include <QWidget>

class QLineEdit;

namespace SwmmvisAutomation
{
class CodeEdit;
class EditorController;
class ScriptDocument;

/** @brief One editor tab; GUI thread. */
class EditorView final : public QWidget
{
    Q_OBJECT
public:
    /** @brief Create an empty view. @param[in] controller Its commands. @param[in] prefix
     * `ext.<plugin id>`. @param[in] parent Owner. */
    EditorView(EditorController *controller, const QString &prefix, QWidget *parent = nullptr);
    ~EditorView() override;
    /** @brief Show a document. @param[in] document Borrowed; the registry keeps it. */
    void setScriptDocument(ScriptDocument *document);
    ScriptDocument *scriptDocument() const { return mDocument; }
    CodeEdit *editor() const { return mEdit; }
    /** @brief `path`, and the cursor's one-based `line` and `column` and `firstVisibleLine`. */
    QJsonObject state() const;
    /** @brief Put the cursor and the scroll back. All one-based. */
    void restoreCursor(int line, int column, int firstVisibleLine);
    /** @brief Show the file's breakpoints; see CodeEdit::setBreakpoints(). */
    void showBreakpoints(const QList<int> &lines, const QList<int> &unverified);

private:
    QAction *command(const QString &id, const QString &text, const QString &tip,
                     const QKeySequence &key = {});
    void find(bool backward);
    void replace(bool all);

    QPointer<EditorController> mController;
    QPointer<ScriptDocument> mDocument;
    CodeEdit *mEdit = nullptr;
    QWidget *mFindBar = nullptr;
    QLineEdit *mFind = nullptr;
    QLineEdit *mReplace = nullptr;
    QString mPrefix;
};

/** @brief Supplies editor tabs to the host, which saves them in the project of their model. */
class EditorViewFactory final : public OpenSWMM::Sdk::IDocumentViewFactory
{
public:
    explicit EditorViewFactory(EditorController *controller) : mController(controller) {}
    QString kind() const override { return QStringLiteral("editor"); }
    bool accepts(OpenSWMM::Sdk::IModelInstance *) const override { return true; }
    QWidget *create(OpenSWMM::Sdk::IModelInstance *instance,
                    OpenSWMM::Sdk::ExtensionHost *host) override;
    QJsonObject saveState(QWidget *view) const override;
    void restoreState(QWidget *view, const QJsonObject &state) override;

private:
    QPointer<EditorController> mController;
};
}
