/**
 * @file EditorController.cpp
 * @brief The editor's commands; see EditorController.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "EditorController.hpp"
#include "BreakpointModel.hpp"
#include "CodeEdit.hpp"
#include "ConsoleModel.hpp"
#include "DebugSession.hpp"
#include "EditorView.hpp"
#include "EnvironmentModel.hpp"
#include "LanguageClient.hpp"
#include "PythonSession.hpp"
#include "RunController.hpp"
#include "ScriptDocument.hpp"
#include "WorkspaceModel.hpp"

#include <sdk/ExtensionHost.hpp>
#include <sdk/IModelInstance.hpp>
#include <sdk/IProject.hpp>
#include <sdk/ISettings.hpp>

#include <QDir>
#include <QCloseEvent>
#include <QFile>
#include <QSaveFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QToolTip>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
namespace
{
/** @brief Lowercase letters and digits joined by underscores, with prefix before a leading digit:
 * "Flow check" -> flow_check. */
QString snakeName(const QString &text, const QString &prefix)
{
    QString stem;
    for (const QChar c : text.toLower())
        stem += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : QChar('_');
    stem = stem.split('_', Qt::SkipEmptyParts).join('_');
    if (stem.isEmpty() || stem.front().isDigit())
        stem.prepend(prefix);
    return stem;
}
const char *const problemsChannel = "problems";

bool isCellMarker(const QTextBlock &block)
{
    static const QRegularExpression marker(QStringLiteral(R"(^\s*#\s*%%)"));
    return marker.match(block.text()).hasMatch();
}
QString environmentName(const QString &name)
{
    return name == EnvironmentModel::base()
               ? EditorController::tr("SWMMVis's own Python (%1)").arg(name)
               : name;
}
}

EditorController::EditorController(ExtensionHost *host, DocumentRegistry *documents,
                                   RunController *runs, WorkspaceModel *workspaces,
                                   PythonSession *session, ConsoleModel *console,
                                   LanguageClient *language, QString prefix, QObject *parent)
    : QObject(parent), mHost(host), mDocuments(documents), mRuns(runs), mWorkspaces(workspaces),
      mSession(session), mConsole(console), mLanguage(language), mPrefix(std::move(prefix))
{
    setObjectName(mPrefix + ".editor");
    host->observe(this, [this](const QString &event, const QVariantMap &) {
        if (event != "themeChanged")
            return;
        const auto colors = EditorColors::from(mHost);
        for (const auto &view : mViews)
            if (view)
                view->editor()->setColors(colors);
    });
    host->console()->setLocationHandler(
        this, [this](const QString &path, int line) { open(path, line); });
}

bool EditorController::open(const QString &path, int line, int column)
{
    QString error;
    auto *document = mDocuments->open(path, &error);
    if (!document) {
        mHost->console()->append(
            "error", tr("Cannot open %1: %2").arg(QDir::toNativeSeparators(path), error));
        return false;
    }
    auto *view = viewOf(document);
    if (!view) {
        mPending = document->path();
        view = qobject_cast<EditorView *>(
            mHost->ui()->openDocumentView(QStringLiteral("editor"), instanceFor(path)));
        mPending.clear();
        if (!view) {
            mHost->console()->append(
                "error",
                tr("No editor tab could be opened for %1.").arg(QDir::toNativeSeparators(path)));
            return false;
        }
    }
    for (auto *widget = view->parentWidget(); widget; widget = widget->parentWidget())
        if (auto *window = qobject_cast<QMdiSubWindow *>(widget)) {
            if (window->mdiArea())
                window->mdiArea()->setActiveSubWindow(window);
            break;
        }
    view->editor()->setFocus();
    if (line > 0)
        view->editor()->goTo(line, std::max(column, 1));
    return true;
}

bool EditorController::save(const QString &path)
{
    auto *document = mDocuments->find(path);
    return document && saveDocument(document);
}

QString EditorController::newTool(const QString &title, const QString &folder)
{
    const auto name = title.simplified();
    if (name.isEmpty()) {
        mHost->console()->append("warning", tr("A new tool needs a title."));
        return {};
    }
    const auto workspace = folder.isEmpty() ? defaultWorkspace() : folder;
    // A file name and id from the title: "Flow check" -> flow_check.py, flow-check.
    const auto stem = snakeName(name, "tool_");
    const auto text = "\"\"\"A Python tool for the Analysis Toolbox.\"\"\"\n"
                      "from swmmvis import params as p\n"
                      "from swmmvis import tool\n\n\n"
                      "@tool(id=%ID%, title=" +
                      PythonSession::literal(name) +
                      ", tags=[\"python\"])\n"
                      "def run(ctx, value: p.Float(1.0, label=\"Value\")):\n"
                      "    \"\"\"What the tool does: its description in the toolbox.\"\"\"\n"
                      "    ctx.progress(0.5, \"Working\")\n"
                      "    ctx.result_value(\"Value\", value)\n";
    return writeTool(workspace, stem, text, 7);
}

void EditorController::installCloseGuard(QWidget *window)
{
    if (mGuarded)
        mGuarded->removeEventFilter(this);
    mGuarded = window;
    if (mGuarded)
        mGuarded->installEventFilter(this);
}

bool EditorController::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == mGuarded && event->type() == QEvent::Close && !confirmClose()) {
        event->ignore();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

bool EditorController::confirmClose()
{
    QList<ScriptDocument *> dirty;
    for (const auto &path : mDocuments->paths())
        if (auto *document = mDocuments->find(path); document && document->isDirty())
            dirty << document;
    if (dirty.isEmpty())
        return true;
    QStringList names;
    for (auto *document : std::as_const(dirty))
        names << QDir::toNativeSeparators(document->path());
    QMessageBox box(
        QMessageBox::Warning, tr("Unsaved scripts"),
        dirty.size() == 1
            ? tr("A script has unsaved changes. Save it before closing?")
            : tr("%1 scripts have unsaved changes. Save them before closing?").arg(dirty.size()),
        QMessageBox::SaveAll | QMessageBox::Discard | QMessageBox::Cancel, mGuarded);
    box.setObjectName(mPrefix + ".editor.unsaved");
    box.setInformativeText(names.join('\n'));
    box.setDefaultButton(QMessageBox::SaveAll);
    box.setEscapeButton(QMessageBox::Cancel);
    const auto choice = box.exec();
    if (choice == QMessageBox::Discard)
        return true;
    if (choice != QMessageBox::SaveAll)
        return false;
    for (auto *document : std::as_const(dirty))
        if (!saveDocument(document)) {
            mHost->console()->append("warning",
                                     tr("SWMMVis stays open: %1 could not be saved.")
                                         .arg(QDir::toNativeSeparators(document->path())));
            return false;
        }
    return true;
}

QVariantList EditorController::couplingTemplates() const
{
    QVariantList list;
    QFile file(couplingTemplateFolder() + "/templates.json");
    if (file.open(QIODevice::ReadOnly))
        for (const auto &value :
             QJsonDocument::fromJson(file.readAll()).object()["templates"].toArray())
            list << value.toObject().toVariantMap();
    return list;
}

QString EditorController::newCoupling(const QString &file, const QString &name,
                                      const QString &folder)
{
    const auto title = name.simplified();
    const auto refuse = [this](const QString &text) {
        mHost->console()->append("warning", text);
        return QString();
    };
    if (title.isEmpty())
        return refuse(tr("A coupling run needs a name."));
    QVariantMap entry;
    for (const auto &value : couplingTemplates())
        if (value.toMap()["file"].toString() == file)
            entry = value.toMap();
    const auto source = couplingTemplateFolder() + "/" + file;
    if (entry.isEmpty() || !QFileInfo(source).isFile())
        return refuse(tr("SWMMVis has no coupling template %1.").arg(file));
    const auto workspace = folder.isEmpty() ? defaultWorkspace() : folder;
    // The configuration goes into the workspace's file, which must stay readable JSON.
    const auto jsonPath = workspace + "/swmmvis-workspace.json";
    QJsonObject document;
    if (QFile json(jsonPath); json.exists()) {
        QJsonParseError parse{};
        if (!json.open(QIODevice::ReadOnly) ||
            (document = QJsonDocument::fromJson(json.readAll(), &parse).object(),
             parse.error != QJsonParseError::NoError))
            return refuse(tr("%1 is not readable JSON; %2 was not added.")
                              .arg(QDir::toNativeSeparators(jsonPath), title));
    }
    const QDir coupling(workspace + "/coupling");
    const auto stem = snakeName(title, "coupling_");
    auto driver = coupling.filePath(stem + ".py");
    for (int i = 2; QFileInfo::exists(driver); ++i)
        driver = coupling.filePath(stem + "_" + QString::number(i) + ".py");
    if (!QDir().mkpath(coupling.path()) || !QFile::copy(source, driver))
        return refuse(tr("%1 could not be written.").arg(QDir::toNativeSeparators(driver)));
    // The first role is the active model; the others are for the user to fill in.
    QJsonObject models;
    const auto roles = entry["roles"].toStringList();
    auto *active = mHost->activeInstance();
    for (const auto &role : roles)
        models[role] = role == roles.first() && active && active->isOpen()
                           ? QDir(workspace).relativeFilePath(active->inpPath())
                           : QString();
    auto runs = document["runs"].toArray();
    auto unique = title;
    const auto taken = [&runs](const QString &candidate) {
        for (const auto &run : std::as_const(runs))
            if (run.toObject()["name"].toString() == candidate)
                return true;
        return false;
    };
    for (int i = 2; taken(unique); ++i)
        unique = title + " " + QString::number(i);
    if (entry["kind"].toString() == "participant")
        // A run participant: attached to the active model's own runs, so no roles or mode.
        runs.append(
            QJsonObject{{"name", unique},
                        {"kind", "participant"},
                        {"driver", QDir(workspace).relativeFilePath(driver)},
                        {"interval", entry["interval"].toDouble()},
                        {"parameters", QJsonObject::fromVariantMap(entry["parameters"].toMap())}});
    else
        runs.append(
            QJsonObject{{"name", unique},
                        {"kind", "coupling"},
                        {"driver", QDir(workspace).relativeFilePath(driver)},
                        {"models", models},
                        {"interval", entry["interval"].toDouble()},
                        {"parameters", QJsonObject::fromVariantMap(entry["parameters"].toMap())},
                        {"mode", entry["mode"].toString()}});
    document["runs"] = runs;
    QSaveFile out(jsonPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(document).toJson()) < 0 ||
        !out.commit())
        return refuse(
            tr("%1 could not be written; %2 is in %3 but not configured.")
                .arg(QDir::toNativeSeparators(jsonPath), title, QDir::toNativeSeparators(driver)));
    mWorkspaces->refresh();
    open(driver, 1);
    return driver;
}

QString EditorController::defaultWorkspace() const
{
    for (const auto &candidate : mWorkspaces->folders())
        if (mWorkspaces->kind(candidate) == "project" && mWorkspaces->isTrusted(candidate))
            return candidate;
    return WorkspaceModel::userFolder();
}

QString EditorController::couplingTemplateFolder() const
{
    return mWorkspaces->environments()->pythonHome() + "/" SWMMVIS_SITE_RELATIVE
                                                       "/swmmvis/templates/coupling";
}

QString EditorController::saveScriptAsTool(const QString &path)
{
    const QFileInfo script(path);
    if (auto *document = mDocuments->find(path); document && document->isDirty())
        saveDocument(document);
    const auto workspace = mWorkspaces->workspaceOf(script.absoluteFilePath());
    if (!script.isFile() || workspace.isEmpty()) {
        mHost->console()->append("warning",
                                 tr("Save Script as Tool needs a saved file in a workspace; %1 is "
                                    "not one.")
                                     .arg(QDir::toNativeSeparators(path)));
        return {};
    }
    const QDir tools(workspace + "/tools");
    if (script.absolutePath() == tools.absolutePath()) {
        mHost->console()->append(
            "warning",
            tr("%1 is already in the tools folder.").arg(QDir::toNativeSeparators(path)));
        return {};
    }
    QString stem;
    for (const QChar c : script.completeBaseName().toLower())
        stem += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : QChar('_');
    if (stem.isEmpty() || stem.front().isDigit())
        stem.prepend("script_");
    const auto text =
        "\"\"\"Runs a script as an Analysis Toolbox tool; the tool's run is its current run.\"\"\"\n"
        "import runpy\n"
        "from pathlib import Path\n\n"
        "from swmmvis import tool\n\n"
        "SCRIPT = Path(__file__).resolve().parent / " +
        PythonSession::literal(tools.relativeFilePath(script.absoluteFilePath())) +
        "\n\n\n"
        "@tool(id=" +
        PythonSession::literal(QString(stem).replace('_', '-') + "-script") +
        ", title=" + PythonSession::literal(tr("Run %1").arg(script.fileName())) +
        ", tags=[\"script\"])\n"
        "def run(ctx):\n"
        "    \"\"\"Runs the script as __main__.\"\"\"\n"
        "    runpy.run_path(str(SCRIPT), run_name=\"__main__\")\n";
    return writeTool(workspace, stem + "_tool", text, 11);
}

QString EditorController::writeTool(const QString &folder, const QString &stem,
                                    const QByteArray &text, int line)
{
    const QDir tools(folder + "/tools");
    auto file = tools.filePath(stem + ".py");
    for (int i = 2; QFileInfo::exists(file); ++i)
        file = tools.filePath(stem + "_" + QString::number(i) + ".py");
    // A template's id is its file's name, so two new tools never share one.
    auto content = text;
    content.replace("%ID%",
                    PythonSession::literal(QFileInfo(file).completeBaseName().replace('_', '-')));
    QFile out(file);
    if (!QDir().mkpath(tools.path()) || !out.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
        out.write(content) != content.size()) {
        mHost->console()->append("warning",
                                 tr("%1 could not be written: %2")
                                     .arg(QDir::toNativeSeparators(file), out.errorString()));
        return {};
    }
    out.close();
    open(file, line, 5);
    return file;
}

EditorView *EditorController::createView()
{
    auto *view = new EditorView(this, mPrefix);
    view->editor()->setColors(EditorColors::from(mHost));
    if (auto *document = mPending.isEmpty() ? nullptr : mDocuments->find(mPending)) {
        view->setScriptDocument(document);
        view->editor()->setReadOnly(isProtected(document->path()));
        showBreakpoints(view);
    }
    mViews << view;
    return view;
}

void EditorController::restore(EditorView *view, const QJsonObject &state)
{
    const auto path = state["path"].toString();
    QString error = tr("the project names no file");
    auto *document = path.isEmpty() ? nullptr : mDocuments->open(path, &error);
    if (!document) {
        mHost->console()->append(
            "warning",
            tr("The editor of %1 did not return: %2").arg(QDir::toNativeSeparators(path), error));
        return;
    }
    view->setScriptDocument(document);
    view->editor()->setReadOnly(isProtected(document->path()));
    showBreakpoints(view);
    view->restoreCursor(state["line"].toInt(1), state["column"].toInt(1),
                        state["firstVisibleLine"].toInt(1));
}

void EditorController::setDebugger(BreakpointModel *breakpoints, DebugSession *debug)
{
    mBreakpoints = breakpoints;
    mDebug = debug;
    const auto refresh = [this](const QString &path) {
        const auto key = BreakpointModel::keyOf(path);
        for (const auto &view : mViews)
            if (view && view->scriptDocument() &&
                BreakpointModel::keyOf(view->scriptDocument()->path()) == key)
                showBreakpoints(view);
    };
    connect(breakpoints, &BreakpointModel::changed, this, refresh);
    connect(breakpoints, &BreakpointModel::verificationChanged, this, refresh);
    connect(debug, &DebugSession::changed, this, &EditorController::showPaused);
    connect(debug, &DebugSession::frameSelected, this,
            [this](const QString &path, int line) { open(path, line); });
    for (const auto &view : mViews)
        if (view)
            showBreakpoints(view);
}

void EditorController::toggleBreakpoint(EditorView *view, int line)
{
    if (mBreakpoints && view->scriptDocument())
        mBreakpoints->toggle(view->scriptDocument()->path(), line);
}

void EditorController::showBreakpoints(EditorView *view)
{
    auto *document = view->scriptDocument();
    if (mBreakpoints && document)
        view->showBreakpoints(mBreakpoints->lines(document->path()),
                              mBreakpoints->unverifiedLines(document->path()));
}

void EditorController::showPaused()
{
    const bool paused = mDebug->state() == "paused" && !mDebug->pausedPath().isEmpty();
    const auto path = mDebug->pausedPath();
    const int line = mDebug->pausedLine();
    // Its tab, at the line, once per pause (Output says why when it cannot be read); later
    // changes of the session leave the cursor where the user, or a chosen frame, put it.
    if (paused && (path != mShownPausePath || line != mShownPauseLine))
        open(path, line);
    mShownPausePath = paused ? path : QString();
    mShownPauseLine = paused ? line : 0;
    const auto key = paused ? BreakpointModel::keyOf(path) : QString();
    for (const auto &view : mViews)
        if (view)
            view->editor()->setPausedLine(
                paused && view->scriptDocument() &&
                        BreakpointModel::keyOf(view->scriptDocument()->path()) == key
                    ? line
                    : 0);
}

void EditorController::closed(EditorView *view)
{
    mViews.removeAll(view);
    // The document stays: opening the file again shows the unsaved text.
    auto *document = view->scriptDocument();
    if (document && document->isDirty() && !viewOf(document))
        mHost->console()->append("warning",
                                 tr("The editor of %1 closed with unsaved changes; they are kept "
                                    "until SWMMVis ends. Open the file again to save them.")
                                     .arg(QDir::toNativeSeparators(document->path())));
}

bool EditorController::save(EditorView *view)
{
    return view->scriptDocument() && saveDocument(view->scriptDocument());
}

void EditorController::run(EditorView *view, const QString &mode, bool debug)
{
    auto *document = view->scriptDocument();
    if (!document || (document->isDirty() && !saveDocument(document)))
        return;
    auto chosen = mode;
    if (mode != "isolated") {
        const auto choice = confirmEnvironment(document->path(), true);
        if (choice == Choice::Cancel)
            return;
        if (choice == Choice::Isolated)
            chosen = "isolated";
    }
    mRuns->start(document->path(), chosen, {}, debug && chosen == "isolated");
}

void EditorController::runCode(EditorView *view, bool selection)
{
    auto *document = view->scriptDocument();
    if (!document)
        return;
    const auto cursor = view->editor()->textCursor();
    QString code;
    int firstLine = 0;
    if (selection && cursor.hasSelection()) {
        firstLine = document->document()->findBlock(cursor.selectionStart()).blockNumber() + 1;
        code = cursor.selectedText().replace(QChar::ParagraphSeparator, '\n');
    } else if (selection) {
        firstLine = cursor.blockNumber() + 1;
        code = cursor.block().text();
    } else {
        // The cell: after the marker at or above the cursor, up to the next marker.
        auto block = cursor.block();
        if (isCellMarker(block))
            block = block.next();
        else
            while (block.previous().isValid() && !isCellMarker(block.previous()))
                block = block.previous();
        if (block.isValid())
            firstLine = block.blockNumber() + 1;
        QStringList lines;
        for (; block.isValid() && !isCellMarker(block); block = block.next())
            lines << block.text();
        code = lines.join('\n');
    }
    if (code.trimmed().isEmpty()) {
        mHost->ui()->statusMessage(selection ? tr("Nothing selected to run.")
                                             : tr("The cell is empty."));
        return;
    }
    if (confirmEnvironment(document->path(), false) == Choice::Cancel)
        return;
    mRuns->startCell(document->path(), code + '\n', firstLine);
}

QString EditorController::saveBehavior() const
{
    auto *settings = mHost->settings();
    const bool format = settings->value("formatOnSave", true).toBool();
    const bool lint = settings->value("lintOnSave", true).toBool();
    return format && lint ? tr("formats and lints on save")
           : format       ? tr("formats on save")
           : lint         ? tr("lints on save")
                          : QString();
}

bool EditorController::saveDocument(ScriptDocument *document)
{
    if (isProtected(document->path())) {
        mHost->console()->append("warning", tr("%1 belongs to SWMMVis's Python and is not saved.")
                                                .arg(QDir::toNativeSeparators(document->path())));
        return false;
    }
    auto *settings = mHost->settings();
    if (settings->value("formatOnSave", true).toBool())
        format(document);
    QString error;
    if (!document->save(&error)) {
        mHost->console()->append(
            "error",
            tr("Cannot save %1: %2").arg(QDir::toNativeSeparators(document->path()), error));
        return false;
    }
    if (settings->value("lintOnSave", true).toBool())
        lint(document);
    return true;
}

void EditorController::format(ScriptDocument *document)
{
    const auto path = document->path();
    QByteArray output;
    QString error;
    if (!ruff({"format", "--no-cache", "--stdin-filename", path, "-"}, path,
              document->document()->toPlainText().toUtf8(), &output, &error)) {
        problem(
            tr("%1 was saved without formatting: %2").arg(QDir::toNativeSeparators(path), error));
        return;
    }
    replaceText(document, QString::fromUtf8(output));
}

void EditorController::replaceText(ScriptDocument *document, const QString &text)
{
    if (text == document->document()->toPlainText())
        return;
    // One undo step; the cursor stays on its line and column.
    auto *view = viewOf(document);
    const auto state = view ? view->state() : QJsonObject{};
    QTextCursor edit(document->document());
    edit.beginEditBlock();
    edit.select(QTextCursor::Document);
    edit.insertText(text);
    edit.endEditBlock();
    if (view)
        view->restoreCursor(state["line"].toInt(), state["column"].toInt(),
                            state["firstVisibleLine"].toInt());
}

bool EditorController::ask(EditorView *view, const QString &method, const QJsonObject &params,
                           std::function<void(EditorView *, const QJsonValue &)> reply)
{
    auto *document = view->scriptDocument();
    if (!document)
        return false;
    QString why;
    const bool sent = mLanguage->request(
        document, method, params,
        [view = QPointer<EditorView>(view), reply = std::move(reply)](const QJsonValue &result) {
            if (view)
                reply(view, result);
        },
        &why);
    if (!sent) {
        const auto root = mLanguage->rootOf(document->path());
        if (!mTold.contains(root)) {
            mTold << root;
            mHost->ui()->statusMessage(why, 8000);
        }
    }
    return sent;
}

namespace
{
QJsonObject position(const QTextCursor &cursor)
{
    return {{"position",
             QJsonObject{{"line", cursor.blockNumber()}, {"character", cursor.positionInBlock()}}}};
}
/** @brief The position of an LSP {line, character} in document. */
int offset(QTextDocument *document, const QJsonObject &where)
{
    const auto block = document->findBlockByNumber(where["line"].toInt());
    if (!block.isValid())
        return document->characterCount() - 1;
    return block.position() + std::clamp(where["character"].toInt(), 0, int(block.length()) - 1);
}
}

void EditorController::complete(EditorView *view)
{
    const bool sent = ask(view, "textDocument/completion", position(view->editor()->textCursor()),
                          [](EditorView *view, const QJsonValue &result) {
                              const auto items =
                                  result.isArray() ? result.toArray() : result["items"].toArray();
                              QStringList labels;
                              for (const auto &item : items)
                                  labels << item.toObject()["label"].toString();
                              view->editor()->showCompletions(labels);
                          });
    if (!sent)
        view->editor()->showCompletions({});
}

void EditorController::signature(EditorView *view)
{
    ask(view, "textDocument/signatureHelp", position(view->editor()->textCursor()),
        [](EditorView *view, const QJsonValue &result) {
            const auto signatures = result["signatures"].toArray();
            if (signatures.isEmpty())
                return;
            const auto chosen = signatures[std::clamp(result["activeSignature"].toInt(), 0,
                                                      int(signatures.size()) - 1)]
                                    .toObject();
            const auto label = chosen["label"].toString();
            const auto parameters = chosen["parameters"].toArray();
            const int active = result["activeParameter"].toInt(chosen["activeParameter"].toInt(-1));
            int from = -1, to = -1;
            if (active >= 0 && active < parameters.size()) {
                const auto name = parameters[active]["label"];
                if (name.isArray()) {
                    from = name[0].toInt();
                    to = name[1].toInt();
                } else {
                    from = int(label.indexOf(name.toString()));
                    to = from < 0 ? -1 : from + int(name.toString().size());
                }
            }
            const auto html = from >= 0 ? label.left(from).toHtmlEscaped() + "<b>" +
                                              label.mid(from, to - from).toHtmlEscaped() + "</b>" +
                                              label.mid(to).toHtmlEscaped()
                                        : label.toHtmlEscaped();
            auto *edit = view->editor();
            QToolTip::showText(edit->viewport()->mapToGlobal(edit->cursorRect().bottomLeft()),
                               "<code>" + html + "</code>", edit->viewport());
        });
}

void EditorController::hover(EditorView *view, const QTextCursor &cursor,
                             const QPoint &globalPosition)
{
    ask(view, "textDocument/hover", position(cursor),
        [globalPosition](EditorView *view, const QJsonValue &result) {
            const auto contents = result["contents"];
            QString markdown;
            if (contents.isObject())
                markdown = contents["value"].toString();
            else if (contents.isString())
                markdown = contents.toString();
            else
                for (const auto &part : contents.toArray())
                    markdown +=
                        (part.isString() ? part.toString() : part.toObject()["value"].toString()) +
                        "\n\n";
            if (markdown.trimmed().isEmpty())
                return;
            QTextDocument text;
            text.setMarkdown(markdown.left(4000));
            QToolTip::showText(globalPosition, text.toHtml(), view->editor()->viewport());
        });
}

void EditorController::goToDefinition(EditorView *view)
{
    ask(view, "textDocument/definition", position(view->editor()->textCursor()),
        [this](EditorView *, const QJsonValue &result) {
            const auto first = result.isArray() ? result.toArray().first() : result;
            const auto uri = first["uri"].toString(first["targetUri"].toString());
            const auto range =
                first["range"].isObject() ? first["range"] : first["targetSelectionRange"];
            if (uri.isEmpty()) {
                mHost->ui()->statusMessage(tr("No definition found."));
                return;
            }
            const auto start = range["start"].toObject();
            open(LanguageClient::pathOf(uri), start["line"].toInt() + 1,
                 start["character"].toInt() + 1);
        });
}

bool EditorController::rename(const QString &path, int line, int column, const QString &name)
{
    auto *document = mDocuments->find(path);
    auto *view = document ? viewOf(document) : nullptr;
    if (!view)
        return false;
    QTextCursor cursor(document->document()->findBlockByNumber(line - 1));
    cursor.setPosition(cursor.block().position() + column - 1);
    auto params = position(cursor);
    params["newName"] = name;
    return ask(
        view, "textDocument/rename", params,
        [this, path, name](EditorView *, const QJsonValue &result) {
            // Every change must be inside the file's workspace.
            QHash<QString, QJsonArray> edits;
            bool other = false;
            const auto changes = result["changes"].toObject();
            for (auto it = changes.begin(); it != changes.end(); ++it)
                for (const auto &edit : it.value().toArray())
                    edits[LanguageClient::pathOf(it.key())].append(edit);
            for (const auto &change : result["documentChanges"].toArray()) {
                other = other || change.toObject().contains("kind");
                for (const auto &edit : change.toObject()["edits"].toArray())
                    edits[LanguageClient::pathOf(
                              change.toObject()["textDocument"].toObject()["uri"].toString())]
                        .append(edit);
            }
            if (edits.isEmpty()) {
                mHost->ui()->statusMessage(tr("Nothing to rename here."));
                return;
            }
            const auto root = mLanguage->rootOf(path);
            for (auto it = edits.begin(); it != edits.end(); ++it)
                other = other || !DocumentRegistry::identity(it.key()).startsWith(root + '/') ||
                        isProtected(it.key());
            if (other) {
                mHost->console()->append(
                    "warning", tr("The rename to %1 was not applied: it would change files "
                                  "outside %2, or create, move or delete files.")
                                   .arg(name, QDir::toNativeSeparators(root)));
                return;
            }
            for (auto it = edits.begin(); it != edits.end(); ++it) {
                const bool wasOpen = mDocuments->find(it.key()) != nullptr;
                QString error;
                auto *target = mDocuments->open(it.key(), &error);
                if (!target) {
                    mHost->console()->append("error",
                                             tr("Cannot rename in %1: %2")
                                                 .arg(QDir::toNativeSeparators(it.key()), error));
                    continue;
                }
                // From the end, so earlier positions stay valid.
                auto list = it.value().toVariantList();
                std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
                    const auto x = a.toMap()["range"].toMap()["start"].toMap();
                    const auto y = b.toMap()["range"].toMap()["start"].toMap();
                    return std::pair(x["line"].toInt(), x["character"].toInt()) >
                           std::pair(y["line"].toInt(), y["character"].toInt());
                });
                QTextCursor edit(target->document());
                edit.beginEditBlock();
                for (const auto &value : list) {
                    const auto change = QJsonObject::fromVariantMap(value.toMap());
                    edit.setPosition(
                        offset(target->document(), change["range"]["start"].toObject()));
                    edit.setPosition(offset(target->document(), change["range"]["end"].toObject()),
                                     QTextCursor::KeepAnchor);
                    edit.insertText(change["newText"].toString());
                }
                edit.endEditBlock();
                if (!wasOpen && !target->save(&error))
                    mHost->console()->append(
                        "error",
                        tr("Cannot save %1: %2").arg(QDir::toNativeSeparators(it.key()), error));
            }
            mHost->console()->append(
                "info", tr("Renamed to %1 in %2 file(s).").arg(name).arg(edits.size()));
        });
}

void EditorController::organizeImports(EditorView *view)
{
    auto *document = view->scriptDocument();
    if (!document || view->editor()->isReadOnly())
        return;
    const auto path = document->path();
    const auto text = document->document()->toPlainText();
    QByteArray output;
    QString error;
    if (!ruff({"check", "--no-cache", "--select", "I", "--fix", "--exit-zero", "--stdin-filename",
               path, "-"},
              path, text.toUtf8(), &output, &error)) {
        problem(tr("The imports of %1 were not organized: %2")
                    .arg(QDir::toNativeSeparators(path), error));
        return;
    }
    if (!output.isEmpty() || text.isEmpty())
        replaceText(document, QString::fromUtf8(output));
}

bool EditorController::isProtected(const QString &path) const
{
    const auto runtime =
        DocumentRegistry::identity(QFileInfo(mSession->layout().pythonHome).path());
    return DocumentRegistry::identity(path).startsWith(runtime + '/');
}

void EditorController::lint(ScriptDocument *document)
{
    const auto path = document->path();
    QByteArray output;
    QString error;
    if (!ruff({"check", "--no-cache", "--output-format", "json", "--exit-zero", "--stdin-filename",
               path, "-"},
              path, document->document()->toPlainText().toUtf8(), &output, &error)) {
        problem(tr("%1 was not checked: %2").arg(QDir::toNativeSeparators(path), error));
        return;
    }
    QVariantList diagnostics;
    QStringList lines;
    for (const auto &value : QJsonDocument::fromJson(output).array()) {
        const auto item = value.toObject();
        const auto start = item["location"].toObject();
        const auto end = item["end_location"].toObject();
        const auto code = item["code"].toString();
        const auto message = item["message"].toString();
        diagnostics.append(QVariantMap{{"line", start["row"].toInt()},
                                       {"column", start["column"].toInt()},
                                       {"endLine", end["row"].toInt()},
                                       {"endColumn", end["column"].toInt()},
                                       {"code", code},
                                       {"message", message}});
        lines << tr("%1:%2:%3: %4 %5")
                     .arg(QDir::toNativeSeparators(path))
                     .arg(start["row"].toInt())
                     .arg(start["column"].toInt())
                     .arg(code, message);
    }
    document->setDiagnostics(diagnostics);
    // The Problems tab counts the open files' problems.
    int total = 0;
    for (const auto &open : mDocuments->paths())
        total += int(mDocuments->diagnostics(open).size());
    mConsole->addChannel(problemsChannel, tr("Problems"));
    mConsole->setTitle(problemsChannel, tr("Problems (%1)").arg(total));
    problem(
        lines.isEmpty()
            ? tr("%1: no problems.").arg(QFileInfo(path).fileName())
            : tr("%1: %n problem(s).", nullptr, int(lines.size())).arg(QFileInfo(path).fileName()));
    for (const auto &line : lines)
        problem(line);
}

bool EditorController::ruff(const QStringList &arguments, const QString &path,
                            const QByteArray &input, QByteArray *output, QString *error) const
{
    const auto home = mSession->layout().pythonHome;
#ifdef Q_OS_WIN
    const auto program = home + "/Scripts/ruff.exe";
#else
    const auto program = home + "/bin/ruff";
#endif
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setWorkingDirectory(QFileInfo(path).path());
    process.start();
    if (!process.waitForStarted(10000)) {
        *error = tr("ruff did not start (%1): %2")
                     .arg(QDir::toNativeSeparators(program), process.errorString());
        return false;
    }
    process.write(input);
    process.closeWriteChannel();
    if (!process.waitForFinished(30000)) {
        process.kill();
        process.waitForFinished();
        *error = tr("ruff did not finish in 30 s");
        return false;
    }
    *output = process.readAllStandardOutput();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        *error = QString::fromUtf8(process.readAllStandardError()).trimmed();
        if (error->isEmpty())
            *error = tr("ruff exited with code %1").arg(process.exitCode());
        return false;
    }
    return true;
}

void EditorController::problem(const QString &text)
{
    mConsole->addChannel(problemsChannel, tr("Problems"));
    mConsole->append(problemsChannel, text);
}

EditorController::Choice EditorController::confirmEnvironment(const QString &path,
                                                              bool offerIsolated)
{
    // Refusals (untrusted workspaces) are RunController's; Python does not start for them.
    QString environment, why;
    if (!mWorkspaces->checkRun(path, &environment, &why) || environment.isEmpty())
        return Choice::Proceed;
    if (!mSession->ensureStarted())
        return Choice::Cancel;
    const auto running =
        mSession->environment().isEmpty() ? EnvironmentModel::base() : mSession->environment();
    if (running == environment)
        return Choice::Proceed;
    const auto name = QFileInfo(path).fileName();
    QMessageBox box(QMessageBox::Question, tr("Run %1").arg(name),
                    tr("%1 is in a workspace that uses the environment %2, but Python runs in %3.")
                        .arg(name, environmentName(environment), environmentName(running)),
                    QMessageBox::NoButton, mHost->ui()->mainWindow());
    box.setObjectName(mPrefix + ".editor.mismatch");
    box.setInformativeText(
        offerIsolated
            ? tr("Run Isolated runs it in %1, in its own process. Python runs in one environment "
                 "per session: the project's, else the default; another takes effect when "
                 "SWMMVis starts again.")
                  .arg(environmentName(environment))
            : tr("Python runs in one environment per session: the project's, else the default; "
                 "another takes effect when SWMMVis starts again."));
    auto *isolated =
        offerIsolated ? box.addButton(tr("Run Isolated"), QMessageBox::AcceptRole) : nullptr;
    auto *inProcess =
        box.addButton(tr("Run in %1").arg(environmentName(running)), QMessageBox::AcceptRole);
    auto *cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(isolated ? isolated : cancel);
    box.setEscapeButton(cancel);
    box.exec();
    if (isolated && box.clickedButton() == isolated)
        return Choice::Isolated;
    return box.clickedButton() == inProcess ? Choice::Proceed : Choice::Cancel;
}

EditorView *EditorController::viewOf(const ScriptDocument *document) const
{
    for (const auto &view : mViews)
        if (view && view->scriptDocument() == document)
            return view;
    return nullptr;
}

IModelInstance *EditorController::instanceFor(const QString &path) const
{
    // The model of the project whose workspace holds the file, else the active model.
    const auto folder = mWorkspaces->workspaceOf(path);
    const auto project = folder.isEmpty() ? QUuid() : mWorkspaces->projectOf(folder);
    if (!project.isNull())
        for (auto *instance : mHost->instances())
            if (instance->isOpen() && instance->project() && instance->project()->id() == project)
                return instance;
    auto *active = mHost->activeInstance();
    return active && active->isOpen() ? active : nullptr;
}
}
