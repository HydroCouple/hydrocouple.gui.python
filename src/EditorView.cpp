/**
 * @file EditorView.cpp
 * @brief An editor tab and its factory; see EditorView.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EditorView.hpp"
#include "CodeEdit.hpp"
#include "EditorController.hpp"
#include "RunController.hpp"
#include "ScriptDocument.hpp"

#include <QAction>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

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
                                tr("Run the file on the GUI thread"), Qt::SHIFT | Qt::Key_F5);
    auto *isolated = command("run-isolated", tr("Run Isolated"),
                             tr("Run the file in its own process on a model snapshot"));
    auto *selection =
        command("run-selection", tr("Run Selection"),
                tr("Run the selected lines, or the cursor's line, in the Python Console"),
                Qt::CTRL | Qt::SHIFT | Qt::Key_Return);
    auto *cell = command("run-cell", tr("Run Cell"),
                         tr("Run the # %% cell around the cursor in the Python Console"),
                         Qt::CTRL | Qt::Key_Return);
    auto *stop = command("stop", tr("Stop"), tr("Stop the running script"));
    auto *comment = command("comment", tr("Comment"), tr("Comment or uncomment the selected lines"),
                            Qt::CTRL | Qt::Key_Slash);
    auto *findCommand = command("find", tr("Find"), tr("Find and replace"), QKeySequence::Find);
    auto *goToLine =
        command("go-to-line", tr("Go to Line"), tr("Go to a line"), Qt::CTRL | Qt::Key_L);
    for (auto *action : {save, run, interactive, isolated, selection, cell, stop})
        bar->addAction(action);
    mEdit->setCommands(actions());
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
    connect(selection, &QAction::triggered, this, [this]() {
        if (mController)
            mController->runCode(this, true);
    });
    connect(cell, &QAction::triggered, this, [this]() {
        if (mController)
            mController->runCode(this, false);
    });
    connect(comment, &QAction::triggered, mEdit, &CodeEdit::toggleComment);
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
    connect(stop, &QAction::triggered, runs, &RunController::stop);
    const auto update = [runs, run, interactive, isolated, selection, cell, stop]() {
        const bool idle = runs->state() == "idle";
        for (auto *action : {run, interactive, isolated, selection, cell})
            action->setEnabled(idle);
        stop->setEnabled(runs->state() == "running" && runs->mode() != "interactive");
    };
    connect(runs, &RunController::changed, this, update);
    update();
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
    return mController ? mController->createView() : nullptr;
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
