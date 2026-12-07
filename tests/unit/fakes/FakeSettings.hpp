/**
 * @file FakeSettings.hpp
 * @brief An in-memory ISettings for unit tests.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <sdk/ISettings.hpp>

#include <QVariantMap>

namespace SwmmvisAutomation::Testing
{
/** @brief Plugin settings kept in a map; what the host would store, without a file. */
class FakeSettings final : public OpenSWMM::Sdk::ISettings
{
public:
    QVariant value(const QString &key, const QVariant &fallback = {}) const override
    {
        return values.value(key, fallback);
    }
    void setValue(const QString &key, const QVariant &value) override { values[key] = value; }
    void remove(const QString &key) override { values.remove(key); }
    QStringList keys() const override { return values.keys(); }

    QVariantMap values; ///< The stored settings, open to tests.
};
}
