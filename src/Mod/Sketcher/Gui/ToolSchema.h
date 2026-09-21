// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include <optional>
#include <string>
#include <vector>

#include <Base/Unit.h>
#include <Gui/EditableDatumLabel.h>
#include <Gui/SoDatumLabel.h>

namespace SketcherGui
{

/** @brief Pure data struct describing tool structure.
 *
 * @details
 * A ToolSchema replaces all template parameters that formerly configured a tool's
 * state machine, on-view parameters, and widget layout. Each tool provides a static
 * ToolSchema instance that engines (ToolEngine, SketchToolHandler) consume at runtime.
 *
 * Parameters are grouped by phase in Mode::phases. The flattened index across
 * all phases is the parameter identity. Tools define local enums for
 * compile-time safe access:
 * @code
 *   enum OVP { CenterX, CenterY, Radius };  // flat indices: 0, 1, 2
 *   ovp.isSet(OVP::Radius)      // -> ovp.isSet(2)
 *   ovp.getValue(OVP::CenterX)  // -> ovp.getValue(0)
 * @endcode
 */
struct ToolSchema
{
    /// An on-view parameter label (OVP).
    struct Param
    {
        Gui::SoDatumLabel::Type datumType;           // DISTANCEX, DISTANCE, ANGLE, etc.
        Gui::EditableDatumLabel::Function function;  // Positioning, Dimensioning, Forced
        const char* debugName = nullptr;             // optional, for error messages only
    };

    /// A numeric spinbox in the task panel widget.
    struct WidgetParam
    {
        std::string label;
        Base::Unit unit;
        double def;
        double min;
        double max;
        std::optional<int> decimals;  ///< nullopt = use widget default
    };

    /// A checkbox in the task panel widget.
    struct WidgetCheckbox
    {
        std::string label;
        bool def;
        std::string tooltip;
        std::string prefPath;
        std::string icon;  // base icon name; "_Constr" appended in construction mode
    };

    /// A combobox in the task panel widget.
    struct WidgetCombobox
    {
        std::string label;
        std::vector<std::string> items;
    };

    /** @brief One construction mode of a tool.
     *
     * A tool may have multiple modes (e.g. Circle: "Center+Radius" and "3 Points").
     * Each mode defines its own phase count, parameter set, and widget layout.
     */
    struct Mode
    {
        std::string name;         // UI display name, e.g. "Center and Radius"
        int autoConstraintSlots;  // size of sugConstraints vector for this mode
        std::string cursorSVG;    // optional: overrides tool-level cursor for this mode
        std::string icon;         // combobox icon; "_Constr" appended in construction mode

        /// OVP params grouped by phase. phases.size() = number of clicks before End.
        std::vector<std::vector<Param>> phases;

        std::vector<WidgetParam> widgetParams;
        std::vector<WidgetCheckbox> widgetCheckboxes;
        std::vector<WidgetCombobox> widgetComboboxes;
    };

    /// When the task panel widget is shown, mirroring the tools' isWidgetVisible().
    enum class WidgetVisibility
    {
        Never,                 ///< the tool has no task panel controls
        Always,                ///< shown regardless of the on-view parameter preference
        WithOnViewParameters,  ///< shown unless on-view parameters are disabled
    };

    std::string name;        // debug/translation context, e.g. "DSH_Circle"
    std::string widgetText;  // task panel title, e.g. "Rectangle Parameters" (translated via name)
    std::string icon;        // task panel icon, e.g. "Sketcher_CreateCircle"
    std::string cursorSVG;   // e.g. "Sketcher_Pointer_Create_Circle"
    WidgetVisibility widgetVisibility = WidgetVisibility::Never;
    bool continuousMode = true;
    bool includeConstructionMethodCombobox = false;
    std::vector<Mode> modes;
};

}  // namespace SketcherGui
