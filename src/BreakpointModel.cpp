/**
 * @file BreakpointModel.cpp
 * @brief Breakpoints by file; see BreakpointModel.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "BreakpointModel.hpp"

#include <sdk/ISettings.hpp>

#include <QDir>
#include <QFileInfo>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>

namespace SwmmvisAutomation
{
namespace
{
const char *const settingKey = "breakpoints";

QList<int> sorted(const QSet<int> &lines)
{
    auto result = lines.values();
    std::sort(result.begin(), result.end());
    return result;
}
}

BreakpointModel::BreakpointModel(OpenSWMM::Sdk::ISettings *settings, QObject *parent)
    : QObject(parent), mSettings(settings)
{
    const auto stored = mSettings->value(settingKey).toMap();
    for (auto it = stored.begin(); it != stored.end(); ++it) {
        QSet<int> lines;
        for (const auto &value : it.value().toList())
            if (const int line = value.toInt(); line > 0)
                lines.insert(line);
        if (!lines.isEmpty())
            mLines.insert(it.key(), lines);
    }
}

QStringList BreakpointModel::paths() const
{
    return mLines.keys();
}

QList<int> BreakpointModel::lines(const QString &path) const
{
    return sorted(mLines.value(keyOf(path)));
}

bool BreakpointModel::toggle(const QString &path, int line)
{
    const auto key = keyOf(path);
    auto &lines = mLines[key];
    const bool set = !lines.contains(line);
    if (set)
        lines.insert(line);
    else
        lines.remove(line);
    if (lines.isEmpty())
        mLines.remove(key);
    // A toggled line starts without a verdict.
    if (auto it = mUnverified.find(key); it != mUnverified.end()) {
        it->remove(line);
        if (it->isEmpty())
            mUnverified.erase(it);
    }
    save();
    emit changed(key);
    return set;
}

bool BreakpointModel::isVerified(const QString &path, int line) const
{
    return !mUnverified.value(keyOf(path)).contains(line);
}

QList<int> BreakpointModel::unverifiedLines(const QString &path) const
{
    return sorted(mUnverified.value(keyOf(path)));
}

void BreakpointModel::setUnverified(const QString &path, const QList<int> &lines)
{
    const auto key = keyOf(path);
    const QSet<int> set(lines.begin(), lines.end());
    if (mUnverified.value(key) == set)
        return;
    if (set.isEmpty())
        mUnverified.remove(key);
    else
        mUnverified.insert(key, set);
    emit verificationChanged(key);
}

void BreakpointModel::clearUnverified()
{
    const auto keys = mUnverified.keys();
    mUnverified.clear();
    for (const auto &key : keys)
        emit verificationChanged(key);
}

QString BreakpointModel::keyOf(const QString &path)
{
    const QFileInfo info(path);
    const auto canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : canonical;
}

void BreakpointModel::save()
{
    QVariantMap map;
    for (auto it = mLines.begin(); it != mLines.end(); ++it) {
        QVariantList list;
        for (const int line : sorted(it.value()))
            list << line;
        map.insert(it.key(), list);
    }
    if (map.isEmpty())
        mSettings->remove(settingKey);
    else
        mSettings->setValue(settingKey, map);
}
}
