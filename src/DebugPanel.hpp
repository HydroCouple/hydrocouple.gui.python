/**
 * @file DebugPanel.hpp
 * @brief The Debug dock: where the debuggee is paused, its call stack, variables and an
 * evaluate line.
 * @details A view of DebugSession. Rows, top to bottom:
 * - the state ("No debug session.", "Running…", "Paused in compute, line 9 of a.py (thread
 *   MainThread)");
 * - CALL STACK: the paused thread's frames, top first (Function, Line, File); choosing one shows
 *   its variables and opens its line in the editor (DebugSession::selectFrame());
 * - VARIABLES: the selected frame's scopes, Locals expanded, children fetched when expanded
 *   (DebugVariables);
 * - EVALUATE: a line to evaluate an expression in the selected frame, with its answers above it
 *   and a history on the Up and Down keys.
 *
 * The dock is registered behind the Workspace on the right (DebugPanelFactory, id `debugger`,
 * title Debug) and starts hidden: the panel shows it when a session first pauses and hides it
 * when the session ends. objectNames, under `<prefix>.debugger`: `panel`, `state`, `frames`,
 * `variables`, `evaluate` (the line) and `evaluate.output`. GUI thread.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/IUiHost.hpp>

#include <QPointer>
#include <QStringList>
#include <QVariantList>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QStandardItemModel;
class QTreeView;

namespace OpenSWMM::Sdk
{
class ExtensionHost;
}

namespace SwmmvisAutomation
{
class DebugSession;

/** @brief The dock's widget; GUI thread. */
class DebugPanel final : public QWidget
{
    Q_OBJECT
public:
    /** @brief Create the view. @param[in] host Shows the dock. @param[in] session The session
     * shown. @param[in] name Object-name prefix of the panel's controls (`<prefix>.debugger`).
     * @param[in] parent Owner. */
    DebugPanel(OpenSWMM::Sdk::ExtensionHost *host, DebugSession *session, const QString &name,
               QWidget *parent = nullptr);

protected:
    /** @brief The evaluate line's history on Up and Down. */
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void showSession();
    void showFrames();
    void evaluate();
    void showEvaluation(const QString &expression, bool ok, const QString &result,
                        const QString &type);

    OpenSWMM::Sdk::ExtensionHost *mHost = nullptr;
    DebugSession *mSession = nullptr;
    QLabel *mState = nullptr;
    QTreeView *mFrames = nullptr;
    QStandardItemModel *mStack = nullptr;
    QTreeView *mVariables = nullptr;
    QPlainTextEdit *mOutput = nullptr;
    QLineEdit *mInput = nullptr;
    QStringList mHistory;
    qsizetype mHistoryIndex = 0;
    QVariantList mShownFrames; ///< What mStack lists, to rebuild it only on a change.
    bool mSelecting = false;   ///< The stack's current row is being set by the panel.
    bool mRaised = false;      ///< The dock was shown for the current session.
};

/** @brief Supplies the Debug dock to the host. */
class DebugPanelFactory final : public OpenSWMM::Sdk::IDockPanelFactory
{
public:
    /** @brief Create the factory. @param[in] session The session shown. @param[in] prefix The
     * plugin's object-name prefix, `ext.<id>`. */
    DebugPanelFactory(DebugSession *session, QString prefix);
    QString id() const override;
    QString title() const override;
    Qt::DockWidgetArea defaultArea() const override;
    /** @brief Behind the Workspace dock, as the design places it. */
    QString tabifyWith() const override;
    QWidget *create(OpenSWMM::Sdk::ExtensionHost *host) override;

private:
    QPointer<DebugSession> mSession;
    QString mPrefix;
};
}
