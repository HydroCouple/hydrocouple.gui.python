/**
 * @file ConsoleModel.hpp
 * @brief Lines of the Python Console by channel: the REPL and one channel per run.
 * @details The model of the Python Console dock; views follow its signals. Channel `repl` always
 * exists; RunController adds a channel for each run, named after its run folder. append() and
 * setMore() may be called from any thread: the change is made on the GUI thread, in call order.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QHash>
#include <QObject>
#include <QStringList>

namespace SwmmvisAutomation
{
/** @brief Console channels and their lines; lives on the GUI thread. */
class ConsoleModel final : public QObject
{
    Q_OBJECT
    /** @brief The REPL prompt: `>>> `, or `... ` while a statement needs more lines. */
    Q_PROPERTY(QString prompt READ prompt NOTIFY promptChanged)
public:
    /** @brief The REPL's channel. */
    static inline const QString repl = QStringLiteral("repl");
    /** @brief Create the model with the REPL channel. @param[in] parent Owner. */
    explicit ConsoleModel(QObject *parent = nullptr);
    /** @brief Add a channel; GUI thread. An existing channel keeps its title and lines.
     * @param[in] id Channel identity. @param[in] title Name shown to the user. */
    void addChannel(const QString &id, const QString &title);
    /** @brief Rename a channel, such as Problems with its count; GUI thread.
     * @param[in] id Channel identity; unknown channels are ignored. @param[in] title New name. */
    void setTitle(const QString &id, const QString &title);
    /** @brief Append one line to a channel, adding the channel if needed; any thread. */
    void append(const QString &channel, const QString &line);
    /** @brief Ask the console panel to come forward with a channel. @param[in] channel Its id. */
    void requestChannel(const QString &channel) { emit channelRequested(channel); }
    /** @brief Set the prompt for a statement that needs more lines, or not; any thread. */
    void setMore(bool more);
    /** @brief Channel identities, oldest first. */
    Q_INVOKABLE QStringList channels() const;
    /** @brief A channel's title. */
    Q_INVOKABLE QString title(const QString &channel) const;
    /** @brief A channel's lines. */
    Q_INVOKABLE QStringList lines(const QString &channel) const;
    QString prompt() const;

signals:
    /** @brief A channel was added. */
    void channelAdded(const QString &channel);
    /** @brief A view is asked to show a channel (requestChannel()). */
    void channelRequested(const QString &channel);
    /** @brief A channel's title changed. */
    void titleChanged(const QString &channel);
    /** @brief A line was appended to a channel. */
    void lineAppended(const QString &channel, const QString &line);
    /** @brief The prompt changed. */
    void promptChanged();

private:
    struct Channel {
        QString title;
        QStringList lines;
    };
    QStringList mOrder;
    QHash<QString, Channel> mChannels;
    QString mPrompt = QStringLiteral(">>> ");
};
}
