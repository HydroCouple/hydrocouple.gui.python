/**
 * @file DebugAdapter.hpp
 * @brief A Debug Adapter Protocol client over a device: requests with replies, and events.
 * @details The adapter (`python -m debugpy.adapter`) speaks DAP over its standard streams, framed
 * `Content-Length: N\r\n\r\n<JSON>` as the language server does. This class frames and numbers
 * requests, matches responses to their requests by `request_seq` in whatever order they come, and
 * emits events. A reply gets `ok` false with the adapter's message when the adapter refused the
 * request, and when the device ends; a request after the end is refused at once. The device is
 * borrowed: a QProcess (its standard output read, its standard input written) or, in tests, a
 * socket. GUI thread.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QIODevice;

namespace SwmmvisAutomation
{
/** @brief One adapter connection; GUI thread. */
class DebugAdapter final : public QObject
{
    Q_OBJECT
public:
    /** @brief A request's answer: whether the adapter succeeded, its `body`, and its message when
     * it did not. */
    using Reply = std::function<void(bool ok, const QJsonObject &body, const QString &message)>;
    /** @brief Speak DAP over an open device. @param[in] device Borrowed; it must stay open and
     * alive while requests are pending, or end, which fails them. @param[in] parent Owner. */
    explicit DebugAdapter(QIODevice *device, QObject *parent = nullptr);
    ~DebugAdapter() override;
    /** @brief The device still carries messages. */
    bool isOpen() const { return mDevice && !mClosed; }
    /** @brief Send a request. @return Its sequence number, or 0 when the adapter has ended (the
     * reply was already called). */
    int request(const QString &command, const QJsonObject &arguments = {}, Reply reply = {});
    /** @brief Stop listening to the device and forget pending replies without calling them. */
    void abandon();
    /** @brief A message with its `Content-Length` header. */
    static QByteArray frame(const QJsonObject &message);

signals:
    /** @brief The adapter sent an event. */
    void event(const QString &name, const QJsonObject &body);
    /** @brief The device ended; pending replies were failed. */
    void closed();

private:
    void read();
    void handle(const QJsonObject &message);
    void close();

    QPointer<QIODevice> mDevice; ///< Null once the device is gone, however that happened.
    QByteArray mBuffer;
    int mNextSeq = 1;
    bool mClosed = false;
    QHash<int, Reply> mPending;
};
}
