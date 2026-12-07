/**
 * @file EditorView.cpp
 * @brief An editor tab and its factory; see EditorView.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EditorView.hpp"
#include "AutomationIcons.hpp"
#include "CodeEdit.hpp"
#include "DebugSession.hpp"
#include "EditorController.hpp"
#include "RunController.hpp"
#include "ScriptDocument.hpp"

#include <QAction>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QAbstractItemView>
#include <QCompleter>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
EditorView::EditorView(EditorController *controller, const QString &prefix, QWidget *parent)
    : QWidget(parent), mController(controller), mEdit(new CodeEdit(this)), mPrefix(prefix)
{
    setObjectName(prefix + ".editor.view");
    mEdit->setObjectName(prefix + ".editor.text");
    setWindowTitle(tr("Python"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *bar = new QToolBar(this);
    bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    layout->addWidget(bar);

    auto *save = command("save", tr("Save"), tr("Save the file; ruff formats and checks it"),
                         QKeySequence::Save);
    auto *run = command("run", tr("Run"), tr("Run the file on a worker"), Qt::Key_F5);
    auto *interactive = command("run-interactive", tr("Run Interactive"),
                                tr("Run the file on the GUI thread. SWMMVis waits for it, Stop "
                                   "cannot interrupt it and the debugger cannot pause it: use "
                                   "Run for anything long"),
                                Qt::SHIFT | Qt::Key_F5);
    auto *isolated = command("run-isolated", tr("Run Isolated"),
                             tr("Run the file in its own process on a model snapshot"));
    auto *debug = command("debug-job", tr("Debug"),
                          tr("Run the file on a worker and pause at its breakpoints"));
    auto *debugIsolated = command("debug-isolated", tr("Debug Isolated"),
                                  tr("Run the file in its own process on a model snapshot and "
                                     "pause at its breakpoints"));
    auto *selection =
        command("run-selection", tr("Run Selection"),
                tr("Run the selected lines, or the cursor's line, in the Python Console"),
                Qt::CTRL | Qt::SHIFT | Qt::Key_Return);
    auto *cell = command("run-cell", tr("Run Cell"),
                         tr("Run the # %% cell around the cursor in the Python Console"),
                         Qt::CTRL | Qt::Key_Return);
    auto *stop = command("stop", tr("Stop"), tr("Stop the running script"));
    auto *resume =
        command("debug-continue", tr("Continue"), tr("Run on to the next breakpoint"), Qt::Key_F9);
    auto *stepOver =
        command("debug-step-over", tr("Step Over"), tr("Run the current line"), Qt::Key_F8);
    auto *stepInto = command("debug-step-into", tr("Step Into"),
                             tr("Enter the call on the current line"), Qt::Key_F7);
    auto *stepOut = command("debug-step-out", tr("Step Out"),
                            tr("Run to the end of the current function"), Qt::SHIFT | Qt::Key_F8);
    auto *comment = command("comment", tr("Comment"), tr("Comment or uncomment the selected lines"),
                            Qt::CTRL | Qt::Key_Slash);
    auto *findCommand = command("find", tr("Find"), tr("Find and replace"), QKeySequence::Find);
    auto *goToLine =
        command("go-to-line", tr("Go to Line"), tr("Go to a line"), Qt::CTRL | Qt::Key_L);
#ifdef Q_OS_MACOS
    const QKeySequence completeKey(Qt::META | Qt::Key_Space); // Cmd+Space is Spotlight's.
#else
    const QKeySequence completeKey(Qt::CTRL | Qt::Key_Space);
#endif
    auto *complete = command("complete", tr("Complete"), tr("Show completions"), completeKey);
    auto *definition = command("go-to-definition", tr("Go to Definition"),
                               tr("Open where the name at the cursor is defined"), Qt::Key_F12);
    auto *rename =
        command("rename", tr("Rename…"),
                tr("Rename the name at the cursor everywhere in its workspace"), Qt::Key_F2);
    auto *organize =
        command("organize-imports", tr("Organize Imports"),
                tr("Sort and group the imports with ruff"), Qt::ALT | Qt::SHIFT | Qt::Key_O);
    auto *asTool = command("save-as-tool", tr("Save Script as Tool"),
                           tr("Make a tool in the workspace's tools folder that runs this script"));
    for (auto *action :
         {save, run, interactive, isolated, debug, debugIsolated, selection, cell, stop})
        bar->addAction(action);
    auto *separator = bar->addSeparator();
    for (auto *action : {resume, stepOver, stepInto, stepOut})
        bar->addAction(action);
    mEdit->setCommands(actions());
    mEdit->completer()->popup()->setObjectName(prefix + ".editor.completions");
    mEdit->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(
        mEdit, &QWidget::customContextMenuRequested, this,
        [this, definition, rename, organize, comment, findCommand, asTool](const QPoint &point) {
            std::unique_ptr<QMenu> menu(mEdit->createStandardContextMenu(point));
            menu->addSeparator();
            for (auto *action : {definition, rename, organize, comment, findCommand, asTool})
                menu->addAction(action);
            menu->exec(mEdit->viewport()->mapToGlobal(point));
        });
    layout->addWidget(mEdit, 1);

    // Find bar.
    mFindBar = new QWidget(this);
    auto *row = new QHBoxLayout(mFindBar);
    row->setContentsMargins(4, 2, 4, 2);
    mFind = new QLineEdit(mFindBar);
    mFind->setObjectName(prefix + ".editor.find.text");
    mFind->setPlaceholderText(tr("Find"));
    mReplace = new QLineEdit(mFindBar);
    mReplace->setObjectName(prefix + ".editor.find.replace");
    mReplace->setPlaceholderText(tr("Replace with"));
    row->addWidget(mFind, 1);
    const auto button = [this, row](const QString &text, auto slot) {
        auto *widget = new QToolButton(mFindBar);
        widget->setText(text);
        connect(widget, &QToolButton::clicked, this, slot);
        row->addWidget(widget);
    };
    button(tr("Previous"), [this]() { find(true); });
    button(tr("Next"), [this]() { find(false); });
    row->addWidget(mReplace, 1);
    button(tr("Replace"), [this]() { replace(false); });
    button(tr("Replace All"), [this]() { replace(true); });
    button(tr("Close"), [this]() {
        mFindBar->hide();
        mEdit->setFocus();
    });
    connect(mFind, &QLineEdit::returnPressed, this, [this]() { find(false); });
    mFindBar->hide();
    layout->addWidget(mFindBar);

    // Status line: the cursor's position and what Save does.
    auto *status = new QLabel(this);
    status->setObjectName(prefix + ".editor.status");
    status->setContentsMargins(6, 2, 6, 2);
    status->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(status);
    const auto showStatus = [this, status]() {
        const auto cursor = mEdit->textCursor();
        auto text =
            tr("Ln %1, Col %2").arg(cursor.blockNumber() + 1).arg(cursor.positionInBlock() + 1);
        if (const auto save = mController ? mController->saveBehavior() : QString();
            !save.isEmpty())
            text += " · " + save;
        status->setText(text);
    };
    connect(mEdit, &QPlainTextEdit::cursorPositionChanged, this, showStatus);
    showStatus();

    connect(save, &QAction::triggered, this, [this]() {
        if (mController)
            mController->save(this);
    });
    for (const auto &[action, mode] : {std::pair{run, "job"}, std::pair{interactive, "interactive"},
                                       std::pair{isolated, "isolated"}})
        connect(action, &QAction::triggered, this, [this, mode = QString(mode)]() {
            if (mController)
                mController->run(this, mode);
        });
    for (const auto &[action, mode] :
         {std::pair{debug, "job"}, std::pair{debugIsolated, "isolated"}})
        connect(action, &QAction::triggered, this, [this, mode = QString(mode)]() {
            if (mController)
                mController->run(this, mode, true);
        });
    const auto session = [this]() { return mController ? mController->debugger() : nullptr; };
    connect(resume, &QAction::triggered, this, [session]() {
        if (auto *debugger = session())
            debugger->continueRun();
    });
    connect(stepOver, &QAction::triggered, this, [session]() {
        if (auto *debugger = session())
            debugger->stepOver();
    });
    connect(stepInto, &QAction::triggered, this, [session]() {
        if (auto *debugger = session())
            debugger->stepInto();
    });
    connect(stepOut, &QAction::triggered, this, [session]() {
        if (auto *debugger = session())
            debugger->stepOut();
    });
    connect(mEdit, &CodeEdit::breakpointToggled, this, [this](int line) {
        if (mController)
            mController->toggleBreakpoint(this, line);
    });
    connect(asTool, &QAction::triggered, this, [this]() {
        if (mController && mDocument)
            mController->saveScriptAsTool(mDocument->path());
    });
    connect(selection, &QAction::triggered, this, [this]() {
        if (mController)
            mController->runCode(this, true);
    });
    connect(cell, &QAction::triggered, this, [this]() {
        if (mController)
            mController->runCode(this, false);
    });
    connect(comment, &QAction::triggered, mEdit, &CodeEdit::toggleComment);
    const auto completeHere = [this]() {
        if (mController)
            mController->complete(this);
    };
    connect(complete, &QAction::triggered, this, completeHere);
    connect(mEdit, &CodeEdit::completionRequested, this, completeHere);
    connect(mEdit, &CodeEdit::signatureRequested, this, [this]() {
        if (mController)
            mController->signature(this);
    });
    connect(mEdit, &CodeEdit::hoverRequested, this,
            [this](const QTextCursor &cursor, const QPoint &global) {
                if (mController)
                    mController->hover(this, cursor, global);
            });
    connect(definition, &QAction::triggered, this, [this]() {
        if (mController)
            mController->goToDefinition(this);
    });
    connect(rename, &QAction::triggered, this, [this]() {
        if (!mController || !mDocument)
            return;
        auto cursor = mEdit->textCursor();
        cursor.select(QTextCursor::WordUnderCursor);
        bool ok = false;
        const auto name = QInputDialog::getText(this, tr("Rename"), tr("New name:"),
                                                QLineEdit::Normal, cursor.selectedText(), &ok);
        if (ok && !name.isEmpty())
            mController->rename(mDocument->path(), mEdit->textCursor().blockNumber() + 1,
                                mEdit->textCursor().positionInBlock() + 1, name);
    });
    connect(organize, &QAction::triggered, this, [this]() {
        if (mController)
            mController->organizeImports(this);
    });
    connect(findCommand, &QAction::triggered, this, [this]() {
        mFindBar->show();
        if (mEdit->textCursor().hasSelection())
            mFind->setText(mEdit->textCursor().selectedText());
        mFind->setFocus();
        mFind->selectAll();
    });
    connect(goToLine, &QAction::triggered, this, [this]() {
        bool ok = false;
        const int line = QInputDialog::getInt(
            this, tr("Go to Line"), tr("Line (1–%1):").arg(mEdit->blockCount()),
            mEdit->textCursor().blockNumber() + 1, 1, mEdit->blockCount(), 1, &ok);
        if (ok)
            mEdit->goTo(line);
    });
    auto *runs = controller->runs();
    auto *debugger = controller->debugger();
    connect(stop, &QAction::triggered, runs, &RunController::stop);
    const auto update = [runs, debugger, run, interactive, isolated, debug, debugIsolated,
                         selection, cell, stop, separator, resume, stepOver, stepInto, stepOut]() {
        const bool idle = runs->state() == "idle";
        for (auto *action : {run, interactive, isolated, selection, cell})
            action->setEnabled(idle);
        const auto state = debugger ? debugger->state() : QStringLiteral("idle");
        for (auto *action : {debug, debugIsolated})
            action->setEnabled(idle && state == "idle");
        stop->setEnabled(runs->state() == "running" && runs->mode() != "interactive");
        // The step commands show while a session is active and work while it is paused.
        for (auto *action : {separator, resume, stepOver, stepInto, stepOut}) {
            action->setVisible(state != "idle");
            action->setEnabled(state == "paused");
        }
    };
    connect(runs, &RunController::changed, this, update);
    if (debugger)
        connect(debugger, &DebugSession::changed, this, update);
    update();
}

void EditorView::showBreakpoints(const QList<int> &lines, const QList<int> &unverified)
{
    mEdit->setBreakpoints(lines, unverified);
}

EditorView::~EditorView()
{
    if (mController)
        mController->closed(this);
}

QAction *EditorView::command(const QString &id, const QString &text, const QString &tip,
                             const QKeySequence &key)
{
    auto *action = new QAction(text, this);
    action->setObjectName(mPrefix + ".editor." + id);
    action->setShortcut(key);
    // CodeEdit takes these keys while it has focus; elsewhere they stay the application's.
    action->setShortcutContext(Qt::WidgetShortcut);
    action->setToolTip(
        key.isEmpty() ? tip : tr("%1 (%2)").arg(tip, key.toString(QKeySequence::NativeText)));
    addAction(action);
    return action;
}

void EditorView::setScriptDocument(ScriptDocument *document)
{
    if (mDocument)
        disconnect(mDocument, nullptr, this, nullptr);
    mDocument = document;
    mEdit->showDocument(document->document(), document->path());
    mEdit->setDiagnostics(document->diagnostics());
    setWindowTitle(QFileInfo(document->path()).fileName() + QStringLiteral("[*]"));
    setWindowModified(document->isDirty());
    setToolTip(document->path());
    connect(document->document(), &QTextDocument::modificationChanged, this,
            &QWidget::setWindowModified);
    connect(document, &ScriptDocument::diagnosticsChanged, this,
            [this]() { mEdit->setDiagnostics(mDocument->diagnostics()); });
}

QJsonObject EditorView::state() const
{
    if (!mDocument)
        return {};
    const auto cursor = mEdit->textCursor();
    return {{"path", mDocument->path()},
            {"line", cursor.blockNumber() + 1},
            {"column", cursor.positionInBlock() + 1},
            {"firstVisibleLine", mEdit->verticalScrollBar()->value() + 1}};
}

void EditorView::restoreCursor(int line, int column, int firstVisibleLine)
{
    mEdit->goTo(line, column);
    mEdit->verticalScrollBar()->setValue(std::max(firstVisibleLine, 1) - 1);
}

void EditorView::find(bool backward)
{
    const auto text = mFind->text();
    if (text.isEmpty())
        return;
    const auto flags = backward ? QTextDocument::FindFlags(QTextDocument::FindBackward)
                                : QTextDocument::FindFlags();
    if (!mEdit->find(text, flags)) {
        // Wrap around once.
        auto cursor = mEdit->textCursor();
        cursor.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        mEdit->setTextCursor(cursor);
        mEdit->find(text, flags);
    }
}

void EditorView::replace(bool all)
{
    const auto text = mFind->text();
    if (text.isEmpty())
        return;
    if (!all) {
        auto cursor = mEdit->textCursor();
        if (cursor.selectedText() == text)
            cursor.insertText(mReplace->text());
        find(false);
        return;
    }
    QTextCursor edit(mEdit->document());
    edit.beginEditBlock();
    for (auto found = mEdit->document()->find(text, 0); !found.isNull();
         found = mEdit->document()->find(text, found)) {
        found.insertText(mReplace->text());
    }
    edit.endEditBlock();
}

QWidget *EditorViewFactory::create(IModelInstance *, ExtensionHost *)
{
    auto *view = mController ? mController->createView() : nullptr;
    // The view's window icon is its tab's icon: this document holds a Python script.
    if (view)
        view->setWindowIcon(automationIcon(AutomationIcon::ScriptDocument));
    return view;
}

QJsonObject EditorViewFactory::saveState(QWidget *view) const
{
    auto *editor = qobject_cast<EditorView *>(view);
    return editor ? editor->state() : QJsonObject{};
}

void EditorViewFactory::restoreState(QWidget *view, const QJsonObject &state)
{
    if (auto *editor = qobject_cast<EditorView *>(view); editor && mController)
        mController->restore(editor, state);
}
}
