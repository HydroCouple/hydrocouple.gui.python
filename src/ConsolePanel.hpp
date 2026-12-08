/**
 * @file ConsolePanel.hpp
 * @brief The Python Console dock: a view of ConsoleModel and the REPL's input line.
 * @details A channel list, the selected channel's lines and an input line. Return sends the line
 * to the REPL (`swmmvis._repl.push`) on the GUI thread; Up and Down walk the input history. A run
 * that starts shows its channel; typing shows the REPL's.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/IUiHost.hpp>

#include <QPointer>
#include <QStringList>
#include <QWidget>

class QTabBar;
class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace SwmmvisAutomation
{
class ConsoleModel;
class PythonSession;

/** @brief The dock's widget; GUI thread. */
class ConsolePanel final : public QWidget
{
    Q_OBJECT
public:
    /** @brief Create the view. @param[in] model Lines to show. @param[in] session Python.
     * @param[in] name Object-name prefix of the panel's controls. @param[in] parent Owner. */
    ConsolePanel(ConsoleModel *model, PythonSession *session, const QString &name,
                 QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    int indexOf(const QString &channel) const;
    void showChannel(const QString &channel);
    void submit();

    QPointer<ConsoleModel> mModel;
    QPointer<PythonSession> mSession;
    QTabBar *mChannels = nullptr;
    QPlainTextEdit *mText = nullptr;
    QLabel *mPrompt = nullptr;
    QLineEdit *mInput = nullptr;
    QStringList mHistory;
    qsizetype mHistoryIndex = 0;
};

/** @brief Supplies the Python Console dock to the host. */
class ConsolePanelFactory final : public OpenSWMM::Sdk::IDockPanelFactory
{
public:
    /** @brief Create the factory. @param[in] model Lines. @param[in] session Python.
     * @param[in] name Object-name prefix of the panel's controls. */
    ConsolePanelFactory(ConsoleModel *model, PythonSession *session, const QString &name);
    QString id() const override;
    QString title() const override;
    Qt::DockWidgetArea defaultArea() const override;
    /** @brief Beside the host's Output dock, as the design shows. */
    QString tabifyWith() const override;
    QWidget *create(OpenSWMM::Sdk::ExtensionHost *host) override;

private:
    QPointer<ConsoleModel> mModel;
    QPointer<PythonSession> mSession;
    QString mName;
};
}
