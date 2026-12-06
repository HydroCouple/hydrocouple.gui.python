/**
 * @file StateColor.hpp
 * @brief Green, amber and red for states (trust, an environment's status), from the palette.
 * @details Colors are computed from the widget's palette when they are used, so they follow the
 * theme: lighter on a dark base. A tint mixes 15 % of the color into the base, for a background.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QColor>
#include <QPalette>
#include <QString>

namespace SwmmvisAutomation
{
/** @brief How a state reads: good (green), caution (amber) or bad (red). */
enum class Tone { Good, Caution, Bad };

/** @brief The tone's text color on palette. */
inline QColor stateColor(const QPalette &palette, Tone tone)
{
    const bool dark =
        palette.color(QPalette::Base).lightness() < palette.color(QPalette::Text).lightness();
    const int hue = tone == Tone::Good ? 145 : tone == Tone::Caution ? 35 : 0;
    return QColor::fromHsl(hue, 150, dark ? 175 : 70);
}

/** @brief A light tint of the tone's color over the palette's base, for a background. */
inline QColor stateTint(const QPalette &palette, Tone tone)
{
    const auto base = palette.color(QPalette::Base);
    const auto color = stateColor(palette, tone);
    const auto mix = [](int a, int b) { return a + (b - a) * 15 / 100; };
    return {mix(base.red(), color.red()), mix(base.green(), color.green()),
            mix(base.blue(), color.blue())};
}

/** @brief The tone of an environment's status (EnvironmentModel::status): Ready is good, Needs
 * sync and Not checked are cautions, anything else (Incompatible, Broken, none) is bad. */
inline Tone statusTone(const QString &status)
{
    return status == QLatin1String("Ready") ? Tone::Good
           : status == QLatin1String("Needs sync") || status == QLatin1String("Not checked")
               ? Tone::Caution
               : Tone::Bad;
}
}
