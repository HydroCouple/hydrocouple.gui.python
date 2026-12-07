/**
 * @file CodeEdit.cpp
 * @brief The editor's text widget and its Python highlighter; see CodeEdit.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "CodeEdit.hpp"

#include <sdk/ExtensionHost.hpp>

#include <QAbstractItemView>
#include <QAction>
#include <QCompleter>
#include <QScrollBar>
#include <QStringListModel>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <QRegularExpression>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QToolTip>

namespace SwmmvisAutomation
{
namespace
{
QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t),
                            float(a.greenF() * (1 - t) + b.greenF() * t),
                            float(a.blueF() * (1 - t) + b.blueF() * t));
}

/** @brief The left margin: breakpoints, the paused line, line numbers and problem marks. */
class Margin final : public QWidget
{
public:
    explicit Margin(CodeEdit *edit) : QWidget(edit), mEdit(edit) {}
    QSize sizeHint() const override { return {mEdit->lineNumberWidth(), 0}; }

protected:
    void paintEvent(QPaintEvent *event) override { mEdit->paintLineNumbers(event); }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(event);
            return;
        }
        if (const int line = mEdit->lineAt(int(event->position().y())))
            emit mEdit->breakpointToggled(line);
    }

private:
    CodeEdit *mEdit;
};
}

/** @brief Lexical Python highlighting; block state 1 or 2 is inside a ''' or """ string. */
class PythonHighlighter final : public QSyntaxHighlighter
{
public:
    explicit PythonHighlighter(QObject *parent) : QSyntaxHighlighter(parent) {}
    void setColors(const EditorColors &colors)
    {
        const auto format = [](const QColor &color, bool bold = false) {
            QTextCharFormat result;
            result.setForeground(color);
            if (bold)
                result.setFontWeight(QFont::Bold);
            return result;
        };
        mKeyword = format(colors.keyword);
        mBuiltin = format(colors.builtin);
        mString = format(colors.string);
        mNumber = format(colors.number);
        mComment = format(colors.comment);
        mDecorator = format(colors.decorator);
        mCell = format(colors.cell, true);
        mCell.setBackground(colors.cellBackground);
        mCell.setProperty(QTextFormat::FullWidthSelection, true);
        rehighlight();
    }

protected:
    void highlightBlock(const QString &text) override
    {
        static const QSet<QString> keywords{
            "False", "None",     "True",  "and",    "as",   "assert", "async",  "await",    "break",
            "class", "continue", "def",   "del",    "elif", "else",   "except", "finally",  "for",
            "from",  "global",   "if",    "import", "in",   "is",     "lambda", "nonlocal", "not",
            "or",    "pass",     "raise", "return", "try",  "while",  "with",   "yield"};
        static const QSet<QString> builtins{"abs",
                                            "all",
                                            "any",
                                            "bool",
                                            "bytes",
                                            "callable",
                                            "chr",
                                            "dict",
                                            "dir",
                                            "divmod",
                                            "enumerate",
                                            "eval",
                                            "exec",
                                            "filter",
                                            "float",
                                            "format",
                                            "frozenset",
                                            "getattr",
                                            "hasattr",
                                            "hash",
                                            "help",
                                            "id",
                                            "input",
                                            "int",
                                            "isinstance",
                                            "issubclass",
                                            "iter",
                                            "len",
                                            "list",
                                            "map",
                                            "max",
                                            "min",
                                            "next",
                                            "object",
                                            "open",
                                            "ord",
                                            "pow",
                                            "print",
                                            "property",
                                            "range",
                                            "repr",
                                            "reversed",
                                            "round",
                                            "set",
                                            "setattr",
                                            "slice",
                                            "sorted",
                                            "staticmethod",
                                            "classmethod",
                                            "str",
                                            "sum",
                                            "super",
                                            "tuple",
                                            "type",
                                            "vars",
                                            "zip",
                                            "Exception",
                                            "ValueError",
                                            "TypeError",
                                            "KeyError",
                                            "IndexError",
                                            "RuntimeError",
                                            "OSError",
                                            "AttributeError",
                                            "ImportError",
                                            "StopIteration",
                                            "KeyboardInterrupt",
                                            "NotImplementedError",
                                            "FileNotFoundError"};
        static const QRegularExpression word(QStringLiteral(R"(\b[A-Za-z_][A-Za-z0-9_]*\b)"));
        static const QRegularExpression number(QStringLiteral(
            R"(\b(?:0[xX][0-9a-fA-F_]+|0[bB][01_]+|0[oO][0-7_]+|[0-9][0-9_]*(?:\.[0-9_]*)?(?:[eE][+-]?[0-9]+)?[jJ]?)\b)"));
        static const QRegularExpression decorator(QStringLiteral(R"(^\s*@[\w.]+)"));
        static const QRegularExpression cell(QStringLiteral(R"(^\s*#\s*%%)"));

        const int length = int(text.size());
        int i = 0;
        const int previous = previousBlockState();
        setCurrentBlockState(0);
        if (previous == 1 || previous == 2) {
            const QString close(3, previous == 1 ? QLatin1Char('\'') : QLatin1Char('"'));
            const auto end = text.indexOf(close);
            if (end < 0) {
                setFormat(0, length, mString);
                setCurrentBlockState(previous);
                return;
            }
            setFormat(0, int(end) + 3, mString);
            i = int(end) + 3;
        } else if (cell.match(text).hasMatch()) {
            setFormat(0, length, mCell);
            return;
        }
        for (auto it = word.globalMatch(text, i); it.hasNext();) {
            const auto match = it.next();
            if (keywords.contains(match.captured()))
                setFormat(int(match.capturedStart()), int(match.capturedLength()), mKeyword);
            else if (builtins.contains(match.captured()))
                setFormat(int(match.capturedStart()), int(match.capturedLength()), mBuiltin);
        }
        for (auto it = number.globalMatch(text, i); it.hasNext();) {
            const auto match = it.next();
            setFormat(int(match.capturedStart()), int(match.capturedLength()), mNumber);
        }
        if (const auto match = decorator.match(text); i == 0 && match.hasMatch())
            setFormat(int(match.capturedStart()), int(match.capturedLength()), mDecorator);
        // Strings and comments last: they cover what the patterns found inside them.
        while (i < length) {
            const auto ch = text[i];
            if (ch == '#') {
                setFormat(i, length - i, mComment);
                return;
            }
            if (ch != '\'' && ch != '"') {
                ++i;
                continue;
            }
            const QString triple(3, ch);
            if (text.mid(i, 3) == triple) {
                const auto end = text.indexOf(triple, i + 3);
                if (end < 0) {
                    setFormat(i, length - i, mString);
                    setCurrentBlockState(ch == '\'' ? 1 : 2);
                    return;
                }
                setFormat(i, int(end) + 3 - i, mString);
                i = int(end) + 3;
                continue;
            }
            int j = i + 1;
            while (j < length && text[j] != ch)
                j += text[j] == '\\' ? 2 : 1;
            setFormat(i, std::min(j + 1, length) - i, mString);
            i = j + 1;
        }
    }

private:
    QTextCharFormat mKeyword, mBuiltin, mString, mNumber, mComment, mDecorator, mCell;
};

EditorColors EditorColors::from(OpenSWMM::Sdk::ExtensionHost *host)
{
    const auto base = host->themeColor(QPalette::Base);
    const auto text = host->themeColor(QPalette::Text);
    const auto highlight = host->themeColor(QPalette::Highlight);
    const bool dark = base.lightness() < text.lightness();
    const int lightness = dark ? 175 : 90;
    const auto hue = [lightness](int h, int s) { return QColor::fromHsl(h, s, lightness); };
    EditorColors colors;
    colors.currentLine = mix(base, highlight, dark ? 0.18 : 0.10);
    colors.lineNumber = mix(text, base, 0.5);
    colors.keyword = hue(215, 170);
    colors.builtin = hue(185, 150);
    colors.string = hue(25, 160);
    colors.number = hue(140, 140);
    colors.decorator = hue(285, 140);
    colors.comment = mix(text, base, 0.45);
    colors.cell = mix(text, base, 0.3);
    colors.cellBackground = mix(base, highlight, 0.15);
    colors.error = QColor::fromHsl(0, 200, dark ? 160 : 110);
    colors.warning = QColor::fromHsl(40, 220, dark ? 150 : 100);
    colors.mark = colors.warning;
    colors.bracket = mix(base, highlight, 0.35);
    colors.breakpoint = QColor::fromHsl(0, 200, dark ? 150 : 120);
    colors.pausedMark = QColor::fromHsl(45, 230, dark ? 150 : 95);
    colors.paused = mix(base, colors.pausedMark, dark ? 0.35 : 0.25);
    return colors;
}

CodeEdit::CodeEdit(QWidget *parent)
    : QPlainTextEdit(parent), mMargin(new Margin(this)), mHighlighter(new PythonHighlighter(this))
{
    setLineWrapMode(QPlainTextEdit::NoWrap);
    QFont font(QStringLiteral("Menlo"));
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    setFont(font);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 4);
    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEdit::updateMargin);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &rect, int dy) {
        if (dy)
            mMargin->scroll(0, dy);
        else
            mMargin->update(0, rect.y(), mMargin->width(), rect.height());
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEdit::updateSelections);
    mCompletionModel = new QStringListModel(this);
    mCompleter = new QCompleter(mCompletionModel, this);
    mCompleter->setWidget(this);
    mCompleter->setCompletionMode(QCompleter::PopupCompletion);
    mCompleter->setCaseSensitivity(Qt::CaseInsensitive);
    mCompleter->setModelSorting(QCompleter::UnsortedModel);
    connect(mCompleter, qOverload<const QString &>(&QCompleter::activated), this,
            [this](const QString &text) {
                auto cursor = textCursor();
                cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor,
                                    int(wordBeforeCursor().size()));
                cursor.insertText(text);
                setTextCursor(cursor);
            });
    updateMargin();
}

CodeEdit::~CodeEdit()
{
    // The document belongs to its ScriptDocument; leave it without this widget's formats.
    mHighlighter->setDocument(nullptr);
}

void CodeEdit::showDocument(QTextDocument *document, const QString &path)
{
    mHighlighter->setDocument(nullptr);
    setDocument(document);
    mHighlighter->setDocument(document);
    mPath = path;
    updateMargin();
    updateSelections();
}

QColor CodeEdit::keywordColor() const
{
    return mColors.keyword;
}

void CodeEdit::setColors(const EditorColors &colors)
{
    mColors = colors;
    mHighlighter->setColors(colors);
    updateSelections();
    mMargin->update();
}

void CodeEdit::setDiagnostics(const QVariantList &diagnostics)
{
    mDiagnostics = diagnostics;
    updateSelections();
    mMargin->update();
}

int CodeEdit::lineNumberWidth() const
{
    int digits = 1;
    for (int count = std::max(1, blockCount()); count >= 10; count /= 10)
        ++digits;
    // 16 px for the markers, 4 px after the numbers.
    return 20 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * std::max(digits, 3);
}

void CodeEdit::paintLineNumbers(QPaintEvent *event)
{
    QPainter painter(mMargin);
    painter.fillRect(event->rect(), palette().color(QPalette::Base));
    painter.setRenderHint(QPainter::Antialiasing);
    QSet<int> marked;
    for (const auto &value : mDiagnostics)
        marked.insert(value.toMap()["line"].toInt());
    auto block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    const int height = fontMetrics().height();
    painter.setFont(font());
    while (block.isValid() && top <= event->rect().bottom()) {
        const int bottom = top + qRound(blockBoundingRect(block).height());
        if (block.isVisible() && bottom >= event->rect().top()) {
            const int number = block.blockNumber() + 1;
            const qreal middle = top + height / 2.0;
            if (mBreakpoints.contains(number)) {
                if (mUnverified.contains(number)) {
                    painter.setPen(QPen(mColors.breakpoint, 1.5));
                    painter.setBrush(Qt::NoBrush);
                } else {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(mColors.breakpoint);
                }
                painter.drawEllipse(QRectF(3.5, middle - 4.5, 9, 9));
            }
            if (marked.contains(number)) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(mColors.mark);
                painter.drawEllipse(QRectF(5, middle - 3, 6, 6));
            }
            if (number == mPausedLine) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(mColors.pausedMark);
                painter.drawPolygon(
                    QPolygonF{{2.0, middle - 5.5}, {13.0, middle}, {2.0, middle + 5.5}});
            }
            painter.setPen(mColors.lineNumber);
            painter.drawText(0, top, mMargin->width() - 4, height, Qt::AlignRight,
                             QString::number(number));
        }
        block = block.next();
        top = bottom;
    }
}

int CodeEdit::lineAt(int y) const
{
    auto block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    while (block.isValid() && top <= y) {
        const int bottom = top + qRound(blockBoundingRect(block).height());
        if (block.isVisible() && y < bottom)
            return block.blockNumber() + 1;
        block = block.next();
        top = bottom;
    }
    return 0;
}

void CodeEdit::setBreakpoints(const QList<int> &lines, const QList<int> &unverified)
{
    mBreakpoints = QSet<int>(lines.begin(), lines.end());
    mUnverified = QSet<int>(unverified.begin(), unverified.end());
    mMargin->update();
}

QVariantList CodeEdit::breakpointList() const
{
    auto lines = mBreakpoints.values();
    std::sort(lines.begin(), lines.end());
    QVariantList result;
    for (const int line : lines)
        result << line;
    return result;
}

QVariantList CodeEdit::unverifiedList() const
{
    auto lines = mUnverified.values();
    std::sort(lines.begin(), lines.end());
    QVariantList result;
    for (const int line : lines)
        result << line;
    return result;
}

void CodeEdit::setPausedLine(int line)
{
    mPausedLine = std::max(line, 0);
    updateSelections();
    mMargin->update();
}

bool CodeEdit::event(QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride && command(static_cast<QKeyEvent *>(event))) {
        event->accept();
        return true;
    }
    return QPlainTextEdit::event(event);
}

bool CodeEdit::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        const auto cursor = cursorForPosition(help->pos());
        const int line = cursor.blockNumber() + 1, column = cursor.positionInBlock() + 1;
        QStringList messages;
        for (const auto &value : mDiagnostics) {
            const auto diagnostic = value.toMap();
            if (diagnostic["line"].toInt() <= line && line <= diagnostic["endLine"].toInt() &&
                (diagnostic["line"].toInt() < line || diagnostic["column"].toInt() <= column) &&
                (line < diagnostic["endLine"].toInt() ||
                 column <=
                     std::max(diagnostic["endColumn"].toInt(), diagnostic["column"].toInt() + 1)))
                messages << QStringLiteral("%1 %2").arg(diagnostic["code"].toString(),
                                                        diagnostic["message"].toString());
        }
        if (messages.isEmpty()) {
            QToolTip::hideText();
            emit hoverRequested(cursor, help->globalPos());
        } else {
            QToolTip::showText(help->globalPos(), messages.join('\n'), this);
        }
        return true;
    }
    return QPlainTextEdit::viewportEvent(event);
}

QAction *CodeEdit::command(QKeyEvent *event) const
{
    const QKeySequence pressed(event->keyCombination());
    for (auto *action : mCommands)
        for (const auto &shortcut : action->shortcuts())
            if (shortcut.matches(pressed) == QKeySequence::ExactMatch)
                return action;
    return nullptr;
}

void CodeEdit::keyPressEvent(QKeyEvent *event)
{
    // The open completion popup takes these keys.
    if (mCompleter->popup()->isVisible())
        switch (event->key()) {
        case Qt::Key_Enter:
        case Qt::Key_Return:
        case Qt::Key_Escape:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            event->ignore();
            return;
        default:
            break;
        }
    if (auto *action = command(event)) {
        if (action->isEnabled())
            action->trigger();
        return;
    }
    auto cursor = textCursor();
    if (event->key() == Qt::Key_Tab && event->modifiers() == Qt::NoModifier) {
        if (cursor.hasSelection() && document()->findBlock(cursor.selectionStart()) !=
                                         document()->findBlock(cursor.selectionEnd()))
            indent(true);
        else
            cursor.insertText(QString(4 - cursor.positionInBlock() % 4, QLatin1Char(' ')));
        return;
    }
    if (event->key() == Qt::Key_Backtab) {
        indent(false);
        return;
    }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) &&
        event->modifiers() == Qt::NoModifier) {
        // Keep the line's indent; one more level after a line that ends with ':'.
        const auto before = cursor.block().text().left(cursor.positionInBlock());
        QString indentation;
        for (const auto ch : before) {
            if (ch != ' ' && ch != '\t')
                break;
            indentation += ch;
        }
        auto code = before;
        if (const auto hash = code.indexOf('#'); hash >= 0)
            code.truncate(hash);
        if (code.trimmed().endsWith(':'))
            indentation += QStringLiteral("    ");
        cursor.insertText('\n' + indentation);
        ensureCursorVisible();
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
    if (isReadOnly())
        return;
    const auto text = event->text();
    if (text == QStringLiteral("."))
        emit completionRequested();
    else if (text == QStringLiteral("(") || text == QStringLiteral(","))
        emit signatureRequested();
    // Narrow an open popup as an identifier is typed; close it on anything else.
    if (mCompleter->popup()->isVisible()) {
        const bool word =
            event->key() == Qt::Key_Backspace ||
            (!text.isEmpty() && (text.back().isLetterOrNumber() || text.back() == '_'));
        mCompleter->setCompletionPrefix(wordBeforeCursor());
        if (!word || mCompleter->completionCount() == 0)
            mCompleter->popup()->hide();
        else
            mCompleter->popup()->setCurrentIndex(mCompleter->completionModel()->index(0, 0));
    }
}

QString CodeEdit::wordBeforeCursor() const
{
    const auto cursor = textCursor();
    const auto line = cursor.block().text();
    int start = cursor.positionInBlock();
    while (start > 0 && (line[start - 1].isLetterOrNumber() || line[start - 1] == '_'))
        --start;
    return line.mid(start, cursor.positionInBlock() - start);
}

void CodeEdit::showCompletions(const QStringList &items)
{
    mCompletions = items;
    ++mCompletionReplies;
    mCompletionModel->setStringList(items);
    mCompleter->setCompletionPrefix(wordBeforeCursor());
    if (items.isEmpty() || mCompleter->completionCount() == 0) {
        mCompleter->popup()->hide();
        return;
    }
    mCompleter->popup()->setCurrentIndex(mCompleter->completionModel()->index(0, 0));
    auto area = cursorRect();
    area.setWidth(mCompleter->popup()->sizeHintForColumn(0) +
                  mCompleter->popup()->verticalScrollBar()->sizeHint().width());
    mCompleter->complete(area);
}

void CodeEdit::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    const auto area = contentsRect();
    mMargin->setGeometry(area.left(), area.top(), lineNumberWidth(), area.height());
}

void CodeEdit::updateMargin()
{
    setViewportMargins(lineNumberWidth(), 0, 0, 0);
    const auto area = contentsRect();
    mMargin->setGeometry(area.left(), area.top(), lineNumberWidth(), area.height());
    mMargin->update();
}

void CodeEdit::updateSelections()
{
    QList<QTextEdit::ExtraSelection> selections;
    QTextEdit::ExtraSelection line;
    line.format.setBackground(mColors.currentLine);
    line.format.setProperty(QTextFormat::FullWidthSelection, true);
    line.cursor = textCursor();
    line.cursor.clearSelection();
    selections << line;
    // The paused line, over the current line's color when they coincide.
    if (const auto block = document()->findBlockByNumber(mPausedLine - 1);
        mPausedLine > 0 && block.isValid()) {
        QTextEdit::ExtraSelection paused;
        paused.format.setBackground(mColors.paused);
        paused.format.setProperty(QTextFormat::FullWidthSelection, true);
        paused.cursor = QTextCursor(block);
        selections << paused;
    }

    // The bracket at or before the cursor and its match, ignoring strings and comments.
    const auto text = document()->toPlainText();
    const int position = textCursor().position();
    static const QString opening = QStringLiteral("([{"), closing = QStringLiteral(")]}");
    for (const int at : {position, position - 1}) {
        if (at < 0 || at >= text.size())
            continue;
        const auto ch = text[at];
        int kind = int(opening.indexOf(ch)), step = 1;
        if (kind < 0) {
            kind = int(closing.indexOf(ch));
            step = -1;
        }
        if (kind < 0)
            continue;
        int depth = 0, match = -1;
        for (int i = at, scanned = 0; i >= 0 && i < text.size() && scanned < 20000;
             i += step, ++scanned) {
            if (text[i] == opening[kind])
                depth += step;
            else if (text[i] == closing[kind])
                depth -= step;
            if (depth == 0) {
                match = i;
                break;
            }
        }
        for (const int bracket : {at, match}) {
            if (bracket < 0)
                continue;
            QTextEdit::ExtraSelection selection;
            selection.format.setBackground(mColors.bracket);
            selection.cursor = QTextCursor(document());
            selection.cursor.setPosition(bracket);
            selection.cursor.setPosition(bracket + 1, QTextCursor::KeepAnchor);
            selections << selection;
        }
        break;
    }

    for (const auto &value : mDiagnostics) {
        const auto diagnostic = value.toMap();
        const auto start = document()->findBlockByNumber(diagnostic["line"].toInt() - 1);
        const auto end = document()->findBlockByNumber(diagnostic["endLine"].toInt() - 1);
        if (!start.isValid())
            continue;
        QTextEdit::ExtraSelection selection;
        const auto code = diagnostic["code"].toString();
        selection.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        selection.format.setUnderlineColor(
            code.isEmpty() || code.startsWith("E9") ? mColors.error : mColors.warning);
        selection.cursor = QTextCursor(document());
        const int from = start.position() +
                         std::clamp(diagnostic["column"].toInt() - 1, 0, int(start.length()) - 1);
        int to = end.isValid() ? end.position() + std::clamp(diagnostic["endColumn"].toInt() - 1, 0,
                                                             int(end.length()) - 1)
                               : from;
        if (to <= from)
            to = std::min(from + 1, start.position() + int(start.length()) - 1);
        selection.cursor.setPosition(from);
        selection.cursor.setPosition(to, QTextCursor::KeepAnchor);
        selections << selection;
    }
    setExtraSelections(selections);
}

void CodeEdit::indent(bool in)
{
    auto cursor = textCursor();
    auto first = document()->findBlock(cursor.selectionStart());
    auto last = document()->findBlock(cursor.selectionEnd());
    if (cursor.hasSelection() && last != first && cursor.selectionEnd() == last.position())
        last = last.previous();
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (auto block = first; block.isValid(); block = block.next()) {
        edit.setPosition(block.position());
        if (in) {
            edit.insertText(QStringLiteral("    "));
        } else {
            int spaces = 0;
            while (spaces < 4 && spaces < block.text().size() && block.text()[spaces] == ' ')
                ++spaces;
            edit.setPosition(block.position() + spaces, QTextCursor::KeepAnchor);
            edit.removeSelectedText();
        }
        if (block == last)
            break;
    }
    edit.endEditBlock();
}

void CodeEdit::toggleComment()
{
    auto cursor = textCursor();
    auto first = document()->findBlock(cursor.selectionStart());
    auto last = document()->findBlock(cursor.selectionEnd());
    if (cursor.hasSelection() && last != first && cursor.selectionEnd() == last.position())
        last = last.previous();
    // Comment at the least indent of the non-blank lines; uncomment if all are comments.
    bool commented = true;
    int least = INT_MAX;
    for (auto block = first; block.isValid(); block = block.next()) {
        const auto text = block.text();
        const auto trimmed = text.trimmed();
        if (!trimmed.isEmpty()) {
            commented = commented && trimmed.startsWith('#');
            least = std::min(least, int(text.indexOf(trimmed.front())));
        }
        if (block == last)
            break;
    }
    if (least == INT_MAX)
        return;
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (auto block = first; block.isValid(); block = block.next()) {
        const auto text = block.text();
        if (!text.trimmed().isEmpty()) {
            if (commented) {
                const int hash = int(text.indexOf('#'));
                const int width = text.mid(hash, 2) == QStringLiteral("# ") ? 2 : 1;
                edit.setPosition(block.position() + hash);
                edit.setPosition(block.position() + hash + width, QTextCursor::KeepAnchor);
                edit.removeSelectedText();
            } else {
                edit.setPosition(block.position() + least);
                edit.insertText(QStringLiteral("# "));
            }
        }
        if (block == last)
            break;
    }
    edit.endEditBlock();
}

void CodeEdit::goTo(int line, int column)
{
    auto block = document()->findBlockByNumber(std::max(line, 1) - 1);
    if (!block.isValid())
        block = document()->lastBlock();
    QTextCursor cursor(block);
    cursor.setPosition(block.position() + std::clamp(column - 1, 0, int(block.length()) - 1));
    setTextCursor(cursor);
    centerCursor();
}
}
