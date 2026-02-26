// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <Base/Parameter.h>
#include <Base/Tools2D.h>
#include <Gui/EditableDatumLabel.h>
#include <Gui/SoDatumLabel.h>

#include "DrawSketchKeyboardManager.h"
#include "SketcherToolDefaultWidget.h"
#include "ToolSchema.h"

namespace Gui
{
class View3DInventorViewer;
}

namespace SketcherGui
{

/** @brief Non-templated engine managing on-view parameters (OVP labels) and widget controls
 *
 * Absorbs mechanism from DrawSketchController (~896 lines) and
 * DrawSketchDefaultWidgetController (~461 lines).
 *
 * The engine owns the EditableDatumLabel instances, handles focus cycling,
 * visibility management, and widget signal wiring. It does NOT know about
 * geometry or constraint meaning -- that's the tool's job.
 */
class ToolEngine
{
public:
    ToolEngine();
    ~ToolEngine();

    ToolEngine(const ToolEngine&) = delete;
    ToolEngine& operator=(const ToolEngine&) = delete;

    /** @name Lifecycle */
    //@{
    /// Creates OVP labels and wires widget signals for the given schema mode.
    void init(const ToolSchema& schema, int mode, Gui::View3DInventorViewer* viewer);

    /// Resets OVP labels and widget for a new mode (e.g. after construction method change).
    void reset(const ToolSchema& schema, int mode);

    /// Destroys all OVP labels and disconnects widget signals.
    void destroy();
    //@}

    /** @name Phase management */
    //@{
    /// Activates OVPs belonging to the given phase; deactivates others.
    void activatePhase(int phase);

    /// Returns the phase that a given parameter belongs to.
    std::optional<int> paramPhase(int index) const;
    //@}

    /** @name Parameter access */
    //@{
    bool isSet(int index) const;

    /// Returns the value if manually set, or std::nullopt if mouse-driven.
    std::optional<double> getValue(int index) const;

    /// Sets the OVP spinbox value if the parameter is visible and not manually set.
    void updateIfUnset(int index, double val, const Base::Unit& unit = Base::Unit::Length);

    /// Sets the OVP spinbox value unconditionally (if visible). Use for display sync.
    void update(int index, double val, const Base::Unit& unit = Base::Unit::Length);

    /// Access the underlying label for custom point/type configuration.
    Gui::EditableDatumLabel* param(int index);

    int paramCount() const;

    /// Unsets a parameter by index so it takes mouse-driven values again.
    void unsetParam(int index);
    //@}

    /** @name Focus */
    //@{
    /// Cycles focus to the next visible OVP in the current phase, then to widget params.
    void cycleFocusForward();

    /// Gives focus to a specific parameter (OVP or widget).
    bool setFocusTo(int index);

    /// Gives focus back to the tracked OVP (unless focusAutoPassing is off), e.g. after the user
    /// interacted outside the 3D view or a label grabbed focus when it started editing.
    void restoreFocus();

    /// Accepts all visible OVPs of the current phase (Ctrl+Enter).
    void finishAllInPhase(int phase);
    //@}

    /** @name Widget management */
    //@{
    void initWidget(
        SketcherToolDefaultWidget* widget,
        const ToolSchema& schema,
        int mode,
        bool constructionMode
    );
    void resetWidget(const ToolSchema& schema, int mode, bool constructionMode);

    /// Re-applies widget param decimals from schema. Call after configureWidget()
    /// since setParameter/setValue can reset spinbox formatting.
    void applyWidgetDecimals(const ToolSchema& schema, int mode);

    /// Blocks widget signal connections while the returned object is alive.
    using WidgetSignalBlock = std::array<fastsignals::shared_connection_block, 4>;
    [[nodiscard]] WidgetSignalBlock blockWidgetSignals();
    //@}

    /** @name Visibility */
    //@{
    bool isParameterVisible(int index);

    void toggleDynamicOverride();

    bool shouldDrawPositionAtCursor() const;
    bool shouldDrawDimensionsAtCursor() const;
    //@}

    /** @name Cursor position tracking (for redraw after control changes) */
    //@{
    void setPrevCursorPosition(Base::Vector2d pos);
    Base::Vector2d prevCursorPosition() const;

    void setLastEnforcedPosition(Base::Vector2d pos);
    Base::Vector2d lastEnforcedPosition() const;
    //@}

    /** @name First-move tracking */
    //@{
    bool hasFirstMoveOccurred() const;
    void setFirstMoveOccurred();
    void resetFirstMove();
    //@}

    /// Returns the keyboard manager (owned by this engine).
    DrawSketchKeyboardManager* keyManager();

    /** @name Callbacks -- wired by SketchToolHandler to route events to the tool */
    //@{
    std::function<void(int, double)> onOVPValueChanged;
    std::function<void(int, double)> onWidgetParamChanged;
    std::function<void(int, bool)> onCheckboxChanged;
    std::function<void(int, int)> onComboboxChanged;
    std::function<void()> onFinishControlsChanged;
    std::function<void()> onEditingCanceled;
    //@}

    /// Controls whether focus is auto-passed back to OVP after mouse interaction.
    bool focusAutoPassing = true;

private:
    /// Color state for OVP labels.
    struct ColorManager
    {
        SbColor dimConstrColor;
        SbColor dimConstrDeactivatedColor;
        ColorManager();
    };

    /// Visibility policy for OVP labels.
    class VisibilityManager
    {
    public:
        enum class Visibility
        {
            Hidden = 0,
            OnlyDimensional = 1,
            ShowAll = 2
        };

        VisibilityManager();
        Visibility visibility() const;
        bool isVisible(Gui::EditableDatumLabel* ovp) const;
        void toggleDynamicOverride();
        void resetDynamicOverride();

    private:
        Visibility ovpVisibility;
        bool dynamicOverride = false;
    };

    /// Unsets a parameter so it takes mouse-driven values again.
    void unsetParam(Gui::EditableDatumLabel* label);

    /// Shows a parameter's label (seeded at the cursor if it was not shown yet) and starts editing.
    void activateParam(int index);

    /// Handles OVP value-changed signal (focus cycling, adaptation callback).
    void handleOVPValueChanged(int index, double value);

    /// Checks if a parameter index belongs to the given phase.
    bool isParamOfPhase(int index, int phase) const;

    std::vector<std::unique_ptr<Gui::EditableDatumLabel>> ovpLabels;
    std::vector<ToolSchema::Param> paramDefs;  // flattened from current mode's phases
    std::vector<int> phaseOffsets;             // phaseOffsets[i] = first param index of phase i
                                               // phaseOffsets[numPhases] = total param count

    Gui::View3DInventorViewer* viewer = nullptr;  // non-owning, stored for reset/re-init

    int currentPhase = 0;
    std::optional<int> parameterWithFocus;

    ColorManager colorManager;
    VisibilityManager visibilityManager;
    std::unique_ptr<DrawSketchKeyboardManager> keymanager;

    // Widget state
    SketcherToolDefaultWidget* toolWidget = nullptr;
    int nWidgetParams = 0;

    using Connection = fastsignals::advanced_connection;
    Connection connParamTabOrEnter;
    Connection connParamValueChanged;
    Connection connCheckboxChanged;
    Connection connComboboxChanged;

    // Cursor position tracking
    Base::Vector2d prevCursorPos;
    Base::Vector2d lastEnforcedPos;
    bool firstMoveInit = false;
};

}  // namespace SketcherGui
