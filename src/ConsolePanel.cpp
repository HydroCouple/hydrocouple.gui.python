/**
 * @file ConsolePanel.cpp
 * @brief The Python Console dock; see ConsolePanel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "ConsolePanel.hpp"
#include "ConsoleModel.hpp"
#include "PythonSession.hpp"

#include <QComboBox>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QVBoxLayout>

using namespace OpenSWMM::Sdk;

namespace SwmmvisAutomation
{
ConsolePanel::ConsolePanel(ConsoleModel *model, PythonSession *session, const QString &name,
                           QWidget *parent)
    : QWidget(parent), mModel(model), mSession(session)
{
    setObjectName(name);
    const auto fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mChannels = new QComboBox(this);
    mChannels->setObjectName(name + ".channels");
    mChannels->setToolTip(tr("The REPL, or the output of one run"));
    mText = new QPlainTextEdit(this);
    mText->setObjectName(name + ".text");
    mText->setReadOnly(true);
    mText->setFont(fixed);
    mPrompt = new QLabel(model->prompt(), this);
    mPrompt->setFont(fixed);
    mInput = new QLineEdit(this);
    mInput->setObjectName(name + ".input");
    mInput->setFont(fixed);
    mInput->setPlaceholderText(tr("Type a Python statement and press Return"));
    mInput->installEventFilter(this);

    auto *input = new QHBoxLayout;
    input->setContentsMargins(0, 0, 0, 0);
    input->addWidget(mPrompt);
    input->addWidget(mInput, 1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->addWidget(mChannels);
    layout->addWidget(mText, 1);
    layout->addLayout(input);

    for (const auto &channel : model->channels())
        mChannels->addItem(model->title(channel), channel);
    showChannel(ConsoleModel::repl);
    connect(mChannels, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (!mModel || index < 0)
            return;
        mText->setPlainText(mModel->lines(mChannels->itemData(index).toString()).join('\n'));
        mText->moveCursor(QTextCursor::End);
    });
    connect(model, &ConsoleModel::channelAdded, this, [this](const QString &channel) {
        mChannels->addItem(mModel->title(channel), channel);
        showChannel(channel); // a run that starts shows its output
    });
    connect(model, &ConsoleModel::lineAppended, this,
            [this](const QString &channel, const QString &line) {
                if (mChannels->currentData().toString() == channel)
                    mText->appendPlainText(line);
            });
    connect(model, &ConsoleModel::promptChanged, this,
            [this]() { mPrompt->setText(mModel->prompt()); });
    connect(mInput, &QLineEdit::returnPressed, this, &ConsolePanel::submit);
}

bool ConsolePanel::eventFilter(QObject *object, QEvent *event)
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

void ConsolePanel::showChannel(const QString &channel)
{
    const int index = mChannels->findData(channel);
    if (index >= 0)
        mChannels->setCurrentIndex(index);
}

void ConsolePanel::submit()
{
    if (!mModel)
        return;
    const auto line = mInput->text();
    mInput->clear();
    if (!line.trimmed().isEmpty())
        mHistory.append(line);
    mHistoryIndex = mHistory.size();
    showChannel(ConsoleModel::repl);
    mModel->append(ConsoleModel::repl, mModel->prompt() + line);
    if (!mSession || !mSession->ensureStarted()) {
        mModel->append(ConsoleModel::repl, tr("Python is not available; Output says why."));
        return;
    }
    QString error;
    if (!mSession->runSource("import swmmvis._repl\nswmmvis._repl.push(" +
                                 PythonSession::literal(line) + ")\n",
                             &error))
        mModel->append(ConsoleModel::repl, error);
}

ConsolePanelFactory::ConsolePanelFactory(ConsoleModel *model, PythonSession *session,
                                         const QString &name)
    : mModel(model), mSession(session), mName(name)
{
}

QString ConsolePanelFactory::id() const
{
    return QStringLiteral("console");
}

QString ConsolePanelFactory::title() const
{
    return QCoreApplication::translate("SwmmvisAutomation::ConsolePanel", "Python Console");
}

Qt::DockWidgetArea ConsolePanelFactory::defaultArea() const
{
    return Qt::BottomDockWidgetArea;
}

QWidget *ConsolePanelFactory::create(ExtensionHost *)
{
    return mModel ? new ConsolePanel(mModel, mSession, mName) : nullptr;
}
}
