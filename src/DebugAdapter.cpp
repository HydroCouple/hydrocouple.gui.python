/**
 * @file DebugAdapter.cpp
 * @brief A Debug Adapter Protocol client over a device; see DebugAdapter.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "DebugAdapter.hpp"

#include <QIODevice>
#include <QJsonDocument>

#include <utility>

namespace SwmmvisAutomation
{
DebugAdapter::DebugAdapter(QIODevice *device, QObject *parent) : QObject(parent), mDevice(device)
{
    connect(device, &QIODevice::readyRead, this, &DebugAdapter::read);
    connect(device, &QIODevice::readChannelFinished, this, &DebugAdapter::close);
    connect(device, &QIODevice::aboutToClose, this, &DebugAdapter::close);
    connect(device, &QObject::destroyed, this, [this]() {
        mDevice = nullptr;
        close();
    });
}

DebugAdapter::~DebugAdapter()
{
    abandon();
}

int DebugAdapter::request(const QString &command, const QJsonObject &arguments, Reply reply)
{
    if (!isOpen()) {
        if (reply)
            reply(false, {}, tr("the debug adapter is not running"));
        return 0;
    }
    const int seq = mNextSeq++;
    if (reply)
        mPending.insert(seq, std::move(reply));
    mDevice->write(
        frame({{"seq", seq}, {"type", "request"}, {"command", command}, {"arguments", arguments}}));
    return seq;
}

void DebugAdapter::abandon()
{
    if (mDevice)
        disconnect(mDevice, nullptr, this, nullptr);
    mPending.clear();
    mClosed = true;
}

QByteArray DebugAdapter::frame(const QJsonObject &message)
{
    const auto body = QJsonDocument(message).toJson(QJsonDocument::Compact);
    return "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

void DebugAdapter::read()
{
    if (!mDevice || mClosed)
        return;
    mBuffer += mDevice->readAll();
    while (!mClosed) {
        const auto end = mBuffer.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        qsizetype length = -1;
        for (const auto &header : mBuffer.left(end).split('\n'))
            if (header.trimmed().toLower().startsWith("content-length:"))
                length = header.mid(header.indexOf(':') + 1).trimmed().toLongLong();
        if (length < 0) {
            mBuffer.remove(0, end + 4);
            continue;
        }
        if (mBuffer.size() < end + 4 + length)
            return;
        const auto body = mBuffer.mid(end + 4, length);
        mBuffer.remove(0, end + 4 + length);
        handle(QJsonDocument::fromJson(body).object());
    }
}

void DebugAdapter::handle(const QJsonObject &message)
{
    const auto type = message["type"].toString();
    if (type == "event") {
        emit event(message["event"].toString(), message["body"].toObject());
        return;
    }
    if (type != "response")
        return; // A request from the adapter (runInTerminal) is not part of this client.
    const auto reply = mPending.take(message["request_seq"].toInt());
    if (reply)
        reply(message["success"].toBool(), message["body"].toObject(),
              message["message"].toString());
}

void DebugAdapter::close()
{
    if (mClosed)
        return;
    mClosed = true;
    const auto pending = std::exchange(mPending, {});
    for (const auto &reply : pending)
        reply(false, {}, tr("the debug adapter ended"));
    emit closed();
}
}
