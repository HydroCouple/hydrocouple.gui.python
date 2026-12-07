/**
 * @file BreakpointModel.hpp
 * @brief The editor's breakpoints: one-based lines by file, kept in the plugin setting
 * `breakpoints`.
 * @details Breakpoints belong to the user, as trust does, so they live in the plugin's settings
 * (`breakpoints`: clean file path → list of lines) and never in a project: a shared project does
 * not carry someone else's breakpoints, and a file outside every project keeps its own. A debug
 * session (DebugSession) sends every file's lines when it attaches and a file's lines again when
 * they change; the lines the debugger could not bind (a blank line, a comment) are unverified
 * until the session ends, and the editor draws them hollow. objectName `ext.<id>.breakpoints`;
 * GUI thread.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

namespace OpenSWMM::Sdk
{
class ISettings;
}

namespace SwmmvisAutomation
{
/** @brief Breakpoints by file; GUI thread. */
class BreakpointModel final : public QObject
{
    Q_OBJECT
public:
    /** @brief Read the breakpoints from the plugin's settings. @param[in] settings Borrowed; it
     * outlives the model. @param[in] parent Owner. */
    explicit BreakpointModel(OpenSWMM::Sdk::ISettings *settings, QObject *parent = nullptr);
    /** @brief The files that have breakpoints, as the keys they are kept under. */
    Q_INVOKABLE QStringList paths() const;
    /** @brief A file's breakpoint lines, ascending. */
    Q_INVOKABLE QList<int> lines(const QString &path) const;
    /** @brief Set a line's breakpoint, or clear it. @return True when it is now set. */
    Q_INVOKABLE bool toggle(const QString &path, int line);
    /** @brief Whether the debugger bound the line: true until a session says otherwise. */
    bool isVerified(const QString &path, int line) const;
    /** @brief A file's breakpoint lines the debugger could not bind, ascending. */
    QList<int> unverifiedLines(const QString &path) const;
    /** @brief The lines of a file a session could not bind; replaces the file's earlier list. */
    void setUnverified(const QString &path, const QList<int> &lines);
    /** @brief Forget every file's unverified lines: a session ended. */
    void clearUnverified();
    /** @brief The key a file is kept under: its canonical path, or its clean absolute path. */
    static QString keyOf(const QString &path);

signals:
    /** @brief A file's breakpoint lines changed. */
    void changed(const QString &path);
    /** @brief Which of a file's breakpoints the debugger bound changed. */
    void verificationChanged(const QString &path);

private:
    void save();

    OpenSWMM::Sdk::ISettings *mSettings = nullptr;
    QMap<QString, QSet<int>> mLines;
    QHash<QString, QSet<int>> mUnverified;
};
}
