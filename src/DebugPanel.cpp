/**
 * @file DebugPanel.cpp
 * @brief The Debug dock; see DebugPanel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "DebugPanel.hpp"
#include "DebugSession.hpp"
#include "DebugVariables.hpp"
#include "PanelHeading.hpp"

#include <sdk/ExtensionHost.hpp>

#include <QCoreApplication>
#include <QDockWidget>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QStandardItemModel>
#include <QTreeView>
#include <QVBoxLayout>

#include <utility>

using OpenSWMM::Sdk::ExtensionHost;

namespace SwmmvisAutomation
{
namespace
{
QString text(const char *source)
{
    return QCoreApplication::translate("SwmmvisAutomation::DebugPanel", source);
}
const char *const dockId = "debugger";
}

DebugPanel::DebugPanel(ExtensionHost *host, DebugSession *session, const QString &name,
                       QWidget *parent)
    : QWidget(parent), mHost(host), mSession(session)
{
    setObjectName(name + ".panel");
    auto *layout = new QVBoxLayout(this);
    const int rowHeight = fontMetrics().height() + 4;

    mState = new QLabel;
    mState->setObjectName(name + ".state");
    mState->setWordWrap(true);
    layout->addWidget(mState);

    // The call stack, top frame first.
    layout->addWidget(heading(text("CALL STACK")));
    mStack = new QStandardItemModel(0, 3, this);
    mStack->setHorizontalHeaderLabels({text("Function"), text("Line"), text("File")});
    mFrames = new QTreeView;
    mFrames->setObjectName(name + ".frames");
    mFrames->setModel(mStack);
    mFrames->setRootIsDecorated(false);
    mFrames->setUniformRowHeights(true);
    mFrames->setSelectionBehavior(QAbstractItemView::SelectRows);
    mFrames->setSelectionMode(QAbstractItemView::SingleSelection);
    mFrames->header()->setStretchLastSection(true);
    mFrames->setMaximumHeight(rowHeight * 7);
    layout->addWidget(mFrames);

    // The selected frame's variables; Locals is expanded when a frame is shown.
    layout->addWidget(heading(text("VARIABLES")));
    mVariables = new QTreeView;
    mVariables->setObjectName(name + ".variables");
    mVariables->setModel(session->variables());
    mVariables->setUniformRowHeights(true);
    mVariables->setAlternatingRowColors(true);
    mVariables->header()->setStretchLastSection(true);
    layout->addWidget(mVariables, 1);

    // Evaluate: the answers, then the line.
    layout->addWidget(heading(text("EVALUATE")));
    mOutput = new QPlainTextEdit;
    mOutput->setObjectName(name + ".evaluate.output");
    mOutput->setReadOnly(true);
    mOutput->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    mOutput->setMaximumBlockCount(500);
    mOutput->setMaximumHeight(rowHeight * 6);
    layout->addWidget(mOutput);
    mInput = new QLineEdit;
    mInput->setObjectName(name + ".evaluate");
    mInput->setFont(mOutput->font());
    mInput->setPlaceholderText(text("Expression in the selected frame; Enter evaluates it"));
    mInput->setClearButtonEnabled(true);
    mInput->installEventFilter(this);
    layout->addWidget(mInput);

    connect(mInput, &QLineEdit::returnPressed, this, &DebugPanel::evaluate);
    connect(mSession, &DebugSession::evaluated, this, &DebugPanel::showEvaluation);
    connect(mSession, &DebugSession::changed, this, &DebugPanel::showSession);
    connect(mFrames->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex &current) {
                if (!mSelecting && current.isValid())
                    mSession->selectFrame(current.data(Qt::UserRole).toInt());
            });
    // A frame's scopes arrived: open Locals, asking for its values now, whether or not the view
    // is laid out yet.
    auto *variables = session->variables();
    connect(variables, &QAbstractItemModel::modelReset, this, [this, variables]() {
        if (variables->rowCount() == 0)
            return;
        const auto first = variables->index(0, 0);
        if (variables->canFetchMore(first))
            variables->fetchMore(first);
        mVariables->expand(first);
    });
    showSession();
}

bool DebugPanel::eventFilter(QObject *object, QEvent *event)
{
    if (object == mInput && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if ((key == Qt::Key_Up || key == Qt::Key_Down) && !mHistory.isEmpty()) {
            mHistoryIndex =
                qBound<qsizetype>(0, mHistoryIndex + (key == Qt::Key_Up ? -1 : 1), mHistory.size());
            mInput->setText(mHistoryIndex < mHistory.size() ? mHistory[mHistoryIndex] : QString());
            return true;
        }
    }
    return QWidget::eventFilter(object, event);
}

void DebugPanel::showSession()
{
    const auto state = mSession->state();
    const auto frames = mSession->frames();
    if (state == "idle")
        mState->setText(text("No debug session."));
    else if (state == "starting")
        mState->setText(text("Waiting for the script to connect…"));
    else if (state == "running")
        mState->setText(text("Running…"));
    else if (state == "ending")
        mState->setText(text("Ending…"));
    else if (frames.isEmpty())
        mState->setText(text("Paused."));
    else {
        const auto top = frames.first().toMap();
        auto where = text("Paused in %1, line %2 of %3")
                         .arg(top["name"].toString())
                         .arg(top["line"].toInt())
                         .arg(QFileInfo(top["path"].toString()).fileName());
        if (const auto thread = mSession->threadName(); !thread.isEmpty())
            where += text(" (thread %1)").arg(thread);
        mState->setText(where);
    }
    mInput->setEnabled(state == "paused");
    showFrames();
    // The dock appears at a session's first pause and goes when the session ends.
    if (state == "paused" && !mRaised) {
        mRaised = true;
        if (mHost && mHost->ui())
            mHost->ui()->showDock(dockId);
    } else if (state == "idle") {
        mRaised = false;
        if (auto *dock = qobject_cast<QDockWidget *>(parentWidget()))
            dock->hide();
    }
}

void DebugPanel::showFrames()
{
    const auto frames = mSession->frames();
    if (frames != mShownFrames) {
        mShownFrames = frames;
        mSelecting = true;
        mStack->removeRows(0, mStack->rowCount());
        for (const auto &value : frames) {
            const auto frame = value.toMap();
            auto *function = new QStandardItem(frame["name"].toString());
            function->setData(frame["id"].toInt(), Qt::UserRole);
            auto *line = new QStandardItem(QString::number(frame["line"].toInt()));
            line->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            auto *file = new QStandardItem(QFileInfo(frame["path"].toString()).fileName());
            file->setToolTip(frame["path"].toString());
            for (auto *item : {function, line, file})
                item->setEditable(false);
            mStack->appendRow({function, line, file});
        }
        mSelecting = false;
    }
    // The selected frame's row is current.
    const int selected = mSession->frameId();
    for (int row = 0; row < mStack->rowCount(); ++row) {
        if (mStack->item(row, 0)->data(Qt::UserRole).toInt() != selected)
            continue;
        const auto index = mStack->index(row, 0);
        if (mFrames->currentIndex().row() != row) {
            mSelecting = true;
            mFrames->setCurrentIndex(index);
            mSelecting = false;
        }
        break;
    }
}

void DebugPanel::evaluate()
{
    const auto expression = mInput->text().trimmed();
    if (expression.isEmpty())
        return;
    if (mHistory.isEmpty() || mHistory.last() != expression)
        mHistory.append(expression);
    mHistoryIndex = mHistory.size();
    mInput->clear();
    mOutput->appendPlainText(QStringLiteral("› ") + expression);
    mSession->evaluate(expression);
}

void DebugPanel::showEvaluation(const QString &, bool ok, const QString &result, const QString &)
{
    // An error is one line, however the adapter wrapped it.
    mOutput->appendPlainText(ok ? result : text("error: %1").arg(result.simplified()));
}

DebugPanelFactory::DebugPanelFactory(DebugSession *session, QString prefix)
    : mSession(session), mPrefix(std::move(prefix))
{
}
QString DebugPanelFactory::id() const
{
    return QLatin1String(dockId);
}
QString DebugPanelFactory::title() const
{
    return text("Debug");
}
Qt::DockWidgetArea DebugPanelFactory::defaultArea() const
{
    return Qt::RightDockWidgetArea;
}
QString DebugPanelFactory::tabifyWith() const
{
    return mPrefix + ".workspace";
}
QWidget *DebugPanelFactory::create(ExtensionHost *host)
{
    if (!mSession)
        return nullptr;
    return new DebugPanel(host, mSession, mPrefix + "." + dockId);
}
}
