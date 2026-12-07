/**
 * @file AutomationIcons.hpp
 * @brief The Automation ribbon's icons and the script tab's icon, drawn as the application's own.
 * @details The glyphs follow the design mockup's shapes and SWMMVis's icon rules: 24 x 24, a body
 * in #777777 and the part that carries the meaning in the accent sentinel #0071BF. An icon is
 * recolored when it is drawn, from the application palette, as SWMMVis's own icons are: the body
 * in ButtonText and the accent in Accent; Selected draws both in HighlightedText; Disabled mixes
 * both 42 % toward Window. A palette change (a theme or contrast switch) needs no refresh.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QIcon>

namespace SwmmvisAutomation
{

/** @brief The plugin's glyphs. */
enum class AutomationIcon {
    CheckPython,   ///< Check Python: a check in a circle.
    OpenScript,    ///< Open Script: a folder holding code.
    NewTool,       ///< New Tool: a plus in a square.
    NewCoupling,   ///< New Coupling Run: two linked circles.
    Workspace,     ///< The Workspace dock: a folder tree.
    Console,       ///< The Python Console dock: a terminal with a prompt.
    Toolbox,       ///< The Analysis Toolbox dock: the application's toolbox glyph.
    ScriptDocument ///< A Python script's document tab: a page holding code.
};

/**
 * @brief The icon of @p kind, recolored from the application palette whenever it is drawn.
 * @param[in] kind The glyph.
 * @return An icon that owns its engine; null only if the plugin's resource is missing.
 * @note GUI thread only: rendering reads the application palette and QPixmapCache.
 */
QIcon automationIcon(AutomationIcon kind);

} // namespace SwmmvisAutomation
