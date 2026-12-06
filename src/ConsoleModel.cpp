/**
 * @file ConsoleModel.cpp
 * @brief Python Console channels; see ConsoleModel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "ConsoleModel.hpp"

#include <QThread>

namespace SwmmvisAutomation
{
ConsoleModel::ConsoleModel(QObject *parent) : QObject(parent)
{
    addChannel(repl, tr("REPL"));
}

void ConsoleModel::addChannel(const QString &id, const QString &title)
{
    if (mChannels.contains(id))
        return;
    mChannels.insert(id, {title, {}});
    mOrder.append(id);
    emit channelAdded(id);
}

void ConsoleModel::setTitle(const QString &id, const QString &title)
{
    if (!mChannels.contains(id) || mChannels[id].title == title)
        return;
    mChannels[id].title = title;
    emit titleChanged(id);
}

void ConsoleModel::append(const QString &channel, const QString &line)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(
            this, [this, channel, line]() { append(channel, line); }, Qt::QueuedConnection);
        return;
    }
    addChannel(channel, channel);
    mChannels[channel].lines.append(line);
    emit lineAppended(channel, line);
}

void ConsoleModel::setMore(bool more)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, more]() { setMore(more); }, Qt::QueuedConnection);
        return;
    }
    const auto prompt = more ? QStringLiteral("... ") : QStringLiteral(">>> ");
    if (prompt == mPrompt)
        return;
    mPrompt = prompt;
    emit promptChanged();
}

QStringList ConsoleModel::channels() const
{
    return mOrder;
}

QString ConsoleModel::title(const QString &channel) const
{
    return mChannels.value(channel).title;
}

QStringList ConsoleModel::lines(const QString &channel) const
{
    return mChannels.value(channel).lines;
}

QString ConsoleModel::prompt() const
{
    return mPrompt;
}
}
