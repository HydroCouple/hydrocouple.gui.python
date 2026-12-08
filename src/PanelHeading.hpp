/**
 * @file PanelHeading.hpp
 * @brief The section heading of the plugin's docks: small, bold and gray, such as FILES.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QLabel>
#include <QPalette>
#include <QString>

namespace SwmmvisAutomation
{
/** @brief A small, bold, gray section heading such as FILES; its color follows the palette. */
inline QLabel *heading(const QString &label)
{
    auto *heading = new QLabel(label);
    auto font = heading->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 0.85);
    heading->setFont(font);
    heading->setForegroundRole(QPalette::PlaceholderText);
    return heading;
}
}
