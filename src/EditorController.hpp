/**
 * @file EditorController.hpp
 * @brief Opens files in editor tabs, saves them with ruff, and runs them, their cells and
 * selections.
 * @details objectName `ext.<id>.editor`. A file opens in a tab of the model of the project whose
 * workspace holds it, else of the active model, else of none; the host saves a tab with its
 * model's project and returns it when the project opens. A file already open shows its tab.
 *
 * Save writes the file. Before writing, `ruff format` formats it (plugin setting `formatOnSave`,
 * default on) as one undo step that keeps the cursor. After writing, `ruff check` finds its
 * problems (`lintOnSave`, default on) for the tab and the Python Console's Problems channel.
 * ruff is the base runtime's own binary, run in the file's folder so the workspace's ruff
 * configuration applies; it runs no project code, so it also runs for untrusted workspaces.
 *
 * Run, Run Interactive and Run Isolated save a changed file first and go to RunController. Run
 * Cell (the `# %%` block around the cursor) and Run Selection run in the Python Console's
 * namespace through RunController::startCell(). Before an in-process run of a workspace's file
 * whose environment is not the one Python runs in, a message box (`<prefix>.editor.mismatch`)
 * offers Run Isolated (for whole files), running in Python's environment, or Cancel.
 *
 * Completion, hover, signature help, Go to Definition and Rename come from the workspace's
 * language server (LanguageClient); a refusal (an untrusted workspace) is said once per workspace
 * in the status bar. Go to Definition opens the location; a file under the base runtime opens
 * read-only and is never saved. Rename applies the server's edit only when every change is inside
 * the file's workspace; open documents are left changed, files that were not open are saved.
 * Organize Imports is `ruff check --select I --fix` on the buffer, as one undo step.
 *
 * New Tool writes a tool file from a template into a workspace's `tools/` folder and opens it;
 * Save Script as Tool writes a tool there that runs a workspace's script with `runpy`. ToolCatalog
 * registers both as soon as they are written. New Coupling Run copies a coupling template that
 * SWMMVis ships into the workspace's `coupling/` folder, adds its configuration and opens it.
 *
 * Debug runs the tab's file isolated under the debugger (RunController, DebugSession). A click in
 * an editor's margin sets or clears that line's breakpoint (BreakpointModel), and every tab of the
 * file shows the file's breakpoints. While the session is paused, the file paused in is opened at
 * that line and the line is marked in its tabs; a frame chosen in the Debug dock opens its own
 * line, the mark staying where execution is.
 *
 * Double-clicking a located line in Output opens its file at that line. Colors follow the host's
 * theme.
 *
 * Close guard: with installCloseGuard(), a close request on the main window while any open file
 * has unsaved changes shows a message box (`<prefix>.editor.unsaved`) naming them: Save All saves
 * each as Save does and lets the close go on (if one cannot be saved, the close is canceled and
 * Output says why); Discard lets the close go on; Cancel keeps SWMMVis open. The SDK has no close
 * hook, so this is a Qt event filter on IUiHost::mainWindow().
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTextCursor>

#include <functional>

namespace OpenSWMM::Sdk
{
class ExtensionHost;
class IModelInstance;
}

namespace SwmmvisAutomation
{
class BreakpointModel;
class ConsoleModel;
class DebugSession;
class DocumentRegistry;
class EditorView;
class LanguageClient;
class PythonSession;
class RunController;
class ScriptDocument;
class WorkspaceModel;

/** @brief The editor's commands; GUI thread. */
class EditorController final : public QObject
{
    Q_OBJECT
public:
    /** @brief Create the controller. All pointers are borrowed and outlive it.
     * @param[in] prefix `ext.<plugin id>`. @param[in] parent Owner. */
    EditorController(OpenSWMM::Sdk::ExtensionHost *host, DocumentRegistry *documents,
                     RunController *runs, WorkspaceModel *workspaces, PythonSession *session,
                     ConsoleModel *console, LanguageClient *language, QString prefix,
                     QObject *parent = nullptr);
    /** @brief Open a file in its tab, or show its tab. @param[in] line One-based line to go to;
     * 0 keeps the cursor. @param[in] column One-based column. @return False if it cannot be
     * read or no tab can be made (Output says why). */
    Q_INVOKABLE bool open(const QString &path, int line = 0, int column = 0);
    /** @brief Save an open file as the Save command does. @return False if it is not open or
     * cannot be written. */
    Q_INVOKABLE bool save(const QString &path);
    /** @brief What Save does besides writing, for the editor's status line: "formats and lints on
     * save", "formats on save", "lints on save", or empty (plugin settings). */
    QString saveBehavior() const;
    /** @brief Write a new tool from the template and open it. @param[in] title Its title.
     * @param[in] folder The workspace; empty for the first trusted project workspace, else the user
     * workspace. @return The new file, or empty when it was refused (Output says why). */
    Q_INVOKABLE QString newTool(const QString &title, const QString &folder = {});
    /** @brief Write a tool that runs a workspace's script, as Save Script as Tool does, and open
     * it. @return The tool's file, or empty when it was refused (Output says why). */
    Q_INVOKABLE QString saveScriptAsTool(const QString &path);
    /** @brief The coupling templates SWMMVis ships: maps of `file`, `title`, `description`,
     * `roles`, `parameters`, `interval` and `mode`, from their `templates.json`; a run
     * participant's has `"kind": "participant"`, no roles and no mode. */
    Q_INVOKABLE QVariantList couplingTemplates() const;
    /** @brief Make a coupling run from a template, as New Coupling Run does: copy the template to
     * `<workspace>/coupling/<name>.py`, add a configuration to `swmmvis-workspace.json` (the first
     * role is the active model; a participant template's is a participant configuration), list
     * it and open the driver. @param[in] file The template's
     * file name. @param[in] folder The workspace; empty for the first trusted project workspace,
     * else the user workspace. @return The driver, or empty when refused (Output says why). */
    Q_INVOKABLE QString newCoupling(const QString &file, const QString &name,
                                    const QString &folder = {});
    /** @brief Rename the name at a one-based line and column of an open file, as Rename does.
     * @return False when no request could be sent (Output or the status bar says why). */
    Q_INVOKABLE bool rename(const QString &path, int line, int column, const QString &name);
    RunController *runs() const { return mRuns; }
    /** @brief Give the editor its breakpoints and debug session. Both are borrowed and outlive
     * the controller. */
    void setDebugger(BreakpointModel *breakpoints, DebugSession *debug);
    DebugSession *debugger() const { return mDebug; }

    /** @brief Guard window's close against unsaved files; null removes the guard. */
    void installCloseGuard(QWidget *window);
    /** @brief A new tab for the factory: the file open() is opening, or empty for a restore. */
    EditorView *createView();
    /** @brief Show a saved tab's file again. */
    void restore(EditorView *view, const QJsonObject &state);
    /** @brief A tab is going away. */
    void closed(EditorView *view);
    /** @brief Save the tab's file. */
    bool save(EditorView *view);
    /** @brief Run the tab's file. @param[in] mode `job`, `interactive` or `isolated`.
     * @param[in] debug Pause at breakpoints (isolated runs). */
    void run(EditorView *view, const QString &mode, bool debug = false);
    /** @brief Set the breakpoint at a one-based line of the tab's file, or clear it. */
    void toggleBreakpoint(EditorView *view, int line);
    /** @brief Run the cell around the cursor, or the selection (the cursor's line if none). */
    void runCode(EditorView *view, bool selection);
    /** @brief Show completions at the cursor. */
    void complete(EditorView *view);
    /** @brief Show the signature of the call around the cursor. */
    void signature(EditorView *view);
    /** @brief Show what the name at cursor is, in a tooltip at globalPosition. */
    void hover(EditorView *view, const QTextCursor &cursor, const QPoint &globalPosition);
    /** @brief Open where the name at the cursor is defined. */
    void goToDefinition(EditorView *view);
    /** @brief Sort the imports with ruff. */
    void organizeImports(EditorView *view);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Choice { Proceed, Isolated, Cancel };
    /** @brief Whether the close may go on, after asking about unsaved files. */
    bool confirmClose();
    bool saveDocument(ScriptDocument *document);
    void format(ScriptDocument *document);
    void replaceText(ScriptDocument *document, const QString &text);
    bool ask(EditorView *view, const QString &method, const QJsonObject &params,
             std::function<void(EditorView *, const QJsonValue &)> reply);
    bool isProtected(const QString &path) const;
    void lint(ScriptDocument *document);
    bool ruff(const QStringList &arguments, const QString &path, const QByteArray &input,
              QByteArray *output, QString *error) const;
    void problem(const QString &text);
    QString writeTool(const QString &folder, const QString &stem, const QByteArray &text, int line);
    QString defaultWorkspace() const;
    QString couplingTemplateFolder() const;
    Choice confirmEnvironment(const QString &path, bool offerIsolated);
    EditorView *viewOf(const ScriptDocument *document) const;
    OpenSWMM::Sdk::IModelInstance *instanceFor(const QString &path) const;
    void showBreakpoints(EditorView *view);
    void showPaused();

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    DocumentRegistry *mDocuments = nullptr;
    RunController *mRuns = nullptr;
    BreakpointModel *mBreakpoints = nullptr;
    DebugSession *mDebug = nullptr;
    QString mShownPausePath; ///< The pause last opened in its tab, so a frame choice holds.
    int mShownPauseLine = 0;
    WorkspaceModel *mWorkspaces = nullptr;
    PythonSession *mSession = nullptr;
    ConsoleModel *mConsole = nullptr;
    LanguageClient *mLanguage = nullptr;
    QString mPrefix;
    QStringList mTold; ///< Workspaces whose language refusal the status bar has shown.
    QString mPending; ///< The file open() is making a tab for.
    QList<QPointer<EditorView>> mViews;
    QPointer<QWidget> mGuarded; ///< The window whose close is guarded.
};
}
