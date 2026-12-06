/**
 * @file CodeEdit.hpp
 * @brief The editor's text widget: a QPlainTextEdit for Python.
 * @details Line numbers with a mark on lines that have problems, the current line, the matching
 * bracket, Python highlighting (keywords, builtins, strings over several lines, comments,
 * numbers, decorators and `# %%` cell markers), auto-indent after `:`, Tab and Shift+Tab as four
 * spaces, comment toggle, and problems underlined with their message as a tooltip. Colors come
 * from EditorColors, which the host's palette gives.
 *
 * The keys of the actions given to setCommands() reach those actions while the text has focus,
 * before the application's own shortcuts, so Save saves the file and not the project.
 *
 * Language features are asked for by signals and answered by the editor's controller: typing `.`
 * asks for completions, `(` or `,` for signature help, and a tooltip where no problem is shown
 * asks for hover. showCompletions() shows a popup of the answer.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QColor>
#include <QList>
#include <QPlainTextEdit>
#include <QVariantList>

class QAction;
class QCompleter;
class QStringListModel;

namespace OpenSWMM::Sdk
{
class ExtensionHost;
}

namespace SwmmvisAutomation
{
class PythonHighlighter;

/** @brief The editor's colors. */
struct EditorColors {
    QColor currentLine, lineNumber, mark, keyword, builtin, string, number, comment, decorator,
        cell, cellBackground, error, warning, bracket;
    /** @brief Colors for the host's palette: hues fixed, lightness from Base and Text. */
    static EditorColors from(OpenSWMM::Sdk::ExtensionHost *host);
};

/** @brief A Python text editor; GUI thread. */
class CodeEdit final : public QPlainTextEdit
{
    Q_OBJECT
    /** @brief The file shown, for tests and saveState. */
    Q_PROPERTY(QString path READ path)
    /** @brief The keyword color in use. */
    Q_PROPERTY(QColor keywordColor READ keywordColor)
    /** @brief The last completions shown, as the server gave them. */
    Q_PROPERTY(QStringList completions READ completions)
    /** @brief How many completion answers have been shown. */
    Q_PROPERTY(int completionReplies READ completionReplies)
public:
    explicit CodeEdit(QWidget *parent = nullptr);
    ~CodeEdit() override;
    QString path() const { return mPath; }
    /** @brief Show a document. @param[in] document Borrowed; it must outlive this widget or be
     * replaced first. @param[in] path Its file. */
    void showDocument(QTextDocument *document, const QString &path);
    QColor keywordColor() const;
    /** @brief Use colors and highlight again. */
    void setColors(const EditorColors &colors);
    /** @brief Show problems; see ScriptDocument::diagnostics(). */
    void setDiagnostics(const QVariantList &diagnostics);
    /** @brief Actions whose keys this widget takes while it has focus. */
    void setCommands(const QList<QAction *> &commands) { mCommands = commands; }
    /** @brief Comment the selected lines, or uncomment them if all are comments. */
    void toggleComment();
    /** @brief Put the cursor at a one-based line and column and show it. */
    void goTo(int line, int column = 1);
    /** @brief Show completions for the identifier before the cursor; an empty list hides them. */
    void showCompletions(const QStringList &items);
    QStringList completions() const { return mCompletions; }
    int completionReplies() const { return mCompletionReplies; }
    QCompleter *completer() const { return mCompleter; }
    /** @brief The identifier characters just before the cursor. */
    QString wordBeforeCursor() const;

    int lineNumberWidth() const;
    void paintLineNumbers(QPaintEvent *event);

signals:
    /** @brief `.` was typed, or completion was asked for. */
    void completionRequested();
    /** @brief `(` or `,` was typed. */
    void signatureRequested();
    /** @brief A tooltip was asked for at cursor, where no problem is shown. */
    void hoverRequested(const QTextCursor &cursor, const QPoint &globalPosition);

protected:
    bool event(QEvent *event) override;
    bool viewportEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QAction *command(QKeyEvent *event) const;
    void updateMargin();
    void updateSelections();
    void indent(bool in);

    QWidget *mMargin = nullptr;
    PythonHighlighter *mHighlighter = nullptr;
    EditorColors mColors;
    QVariantList mDiagnostics;
    QList<QAction *> mCommands;
    QString mPath;
    QCompleter *mCompleter = nullptr;
    QStringListModel *mCompletionModel = nullptr;
    QStringList mCompletions;
    int mCompletionReplies = 0;
};
}
