// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <QApplication>

#include <App/Application.h>
#include <Gui/BitmapFactory.h>
#include <Base/Console.h>
#include <Base/Exception.h>
#include <Base/Tools.h>
#include <Gui/Application.h>
#include <Gui/Document.h>
#include <Gui/View3DInventorViewer.h>

#include "ToolEngine.h"

using namespace SketcherGui;

namespace
{
constexpr std::string_view constrIconSuffix = "_Constr";
constexpr const char* constructionMethodLabel = QT_TRANSLATE_NOOP("ToolSchema", "Mode (M)");
}  // namespace

// --- ColorManager ---

ToolEngine::ColorManager::ColorManager()
{
    ParameterGrp::handle hGrp = App::GetApplication().GetParameterGroupByPath(
        "User parameter:BaseApp/Preferences/View"
    );

    dimConstrColor = SbColor(1.0f, 0.149f, 0.0f);           // NOLINT
    dimConstrDeactivatedColor = SbColor(0.5f, 0.5f, 0.5f);  // NOLINT

    float transparency = 0.f;
    unsigned long color = static_cast<unsigned long>(dimConstrColor.getPackedValue());
    color = hGrp->GetUnsigned("ConstrainedDimColor", color);
    dimConstrColor.setPackedValue(static_cast<uint32_t>(color), transparency);

    color = static_cast<unsigned long>(dimConstrDeactivatedColor.getPackedValue());
    color = hGrp->GetUnsigned("DeactivatedConstrDimColor", color);
    dimConstrDeactivatedColor.setPackedValue(static_cast<uint32_t>(color), transparency);
}

// --- VisibilityManager ---

ToolEngine::VisibilityManager::VisibilityManager()
{
    ParameterGrp::handle hGrp = App::GetApplication().GetParameterGroupByPath(
        "User parameter:BaseApp/Preferences/Mod/Sketcher/Tools"
    );

    ovpVisibility = static_cast<Visibility>(hGrp->GetInt("OnViewParameterVisibility", 1));
}

ToolEngine::VisibilityManager::Visibility ToolEngine::VisibilityManager::visibility() const
{
    return ovpVisibility;
}

bool ToolEngine::VisibilityManager::isVisible(Gui::EditableDatumLabel* ovp) const
{
    if (ovp->getFunction() == Gui::EditableDatumLabel::Function::Forced) {
        return true;
    }

    switch (ovpVisibility) {
        case Visibility::Hidden:
            return dynamicOverride;
        case Visibility::OnlyDimensional: {
            auto isDimensional
                = (ovp->getFunction() == Gui::EditableDatumLabel::Function::Dimensioning);
            return isDimensional != dynamicOverride;
        }
        case Visibility::ShowAll:
            return !dynamicOverride;
    }

    return false;
}

void ToolEngine::VisibilityManager::toggleDynamicOverride()
{
    dynamicOverride = !dynamicOverride;
}

void ToolEngine::VisibilityManager::resetDynamicOverride()
{
    dynamicOverride = false;
}

namespace
{
template<typename Container>
bool inBounds(int index, const Container& c)
{
    return index >= 0 && index < std::ssize(c);
}
}  // namespace

// --- ToolEngine ---

ToolEngine::ToolEngine()
    : keymanager(std::make_unique<DrawSketchKeyboardManager>())
{}

ToolEngine::~ToolEngine()
{
    destroy();
}

void ToolEngine::init(const ToolSchema& schema, int mode, Gui::View3DInventorViewer* viewerArg)
{
    destroy();

    if (!inBounds(mode, schema.modes)) {
        return;
    }

    viewer = viewerArg;

    const auto& modeDef = schema.modes[mode];

    // Flatten phases into paramDefs and compute phase boundaries
    paramDefs.clear();
    phaseOffsets.clear();
    for (const auto& phase : modeDef.phases) {
        phaseOffsets.push_back(std::ssize(paramDefs));
        paramDefs.insert(paramDefs.end(), phase.begin(), phase.end());
    }
    phaseOffsets.push_back(std::ssize(paramDefs));

    auto doc = Gui::Application::Instance->editDocument();
    auto placement = Base::Placement(doc->getEditingTransform());

    int n = std::ssize(paramDefs);
    ovpLabels.clear();
    ovpLabels.reserve(n);

    for (int i = 0; i < n; i++) {
        auto label = std::make_unique<Gui::EditableDatumLabel>(
            viewer,
            placement,
            /*autoDistance=*/true,
            /*avoidMouseCursor=*/true
        );

        auto* rawLabel = label.get();

        const auto handleLabelValueChanged = [this, rawLabel, i](double value) {
            rawLabel->setColor(colorManager.dimConstrColor);
            handleOVPValueChanged(i, value);
        };

        // Live edits emit valueChanged; accepting with Enter/Tab emits only editingFinished.
        QObject::connect(rawLabel, &Gui::EditableDatumLabel::valueChanged, handleLabelValueChanged);
        QObject::connect(rawLabel, &Gui::EditableDatumLabel::editingFinished, handleLabelValueChanged);

        QObject::connect(rawLabel, &Gui::EditableDatumLabel::editingCanceled, [this](double) {
            if (onEditingCanceled) {
                onEditingCanceled();
            }
        });

        QObject::connect(rawLabel, &Gui::EditableDatumLabel::parameterUnset, [this, rawLabel]() {
            unsetParam(rawLabel);
            if (onFinishControlsChanged) {
                onFinishControlsChanged();
            }
        });

        QObject::connect(rawLabel, &Gui::EditableDatumLabel::finishEditingOnAllOVPs, [this]() {
            finishAllInPhase(currentPhase);
        });

        // Configure label type and function from schema
        rawLabel->setLabelType(paramDefs[i].datumType, paramDefs[i].function);

        ovpLabels.push_back(std::move(label));
    }

    parameterWithFocus = 0;
}

void ToolEngine::reset(const ToolSchema& schema, int mode)
{
    if (!inBounds(mode, schema.modes)) {
        return;
    }

    if (viewer) {
        init(schema, mode, viewer);
    }

    firstMoveInit = false;
}

void ToolEngine::destroy()
{
    connParamTabOrEnter.disconnect();
    connParamValueChanged.disconnect();
    connCheckboxChanged.disconnect();
    connComboboxChanged.disconnect();

    ovpLabels.clear();
    paramDefs.clear();
    phaseOffsets.clear();
    toolWidget = nullptr;
    nWidgetParams = 0;
}

void ToolEngine::activatePhase(int phase)
{
    currentPhase = phase;
    visibilityManager.resetDynamicOverride();

    parameterWithFocus = std::nullopt;

    // Past the last phase the tool is finishing, so no parameter stays on screen.
    const bool atEndPhase = phase >= std::ssize(phaseOffsets) - 1;

    for (int i = 0; i < std::ssize(ovpLabels); i++) {
        if (!isParamOfPhase(i, phase)) {
            ovpLabels[i]->stopEdit();
            if (!ovpLabels[i]->isSet || atEndPhase) {
                ovpLabels[i]->deactivate();
            }
        }
        else {
            if (!parameterWithFocus) {
                parameterWithFocus = i;
            }

            if (isParameterVisible(i)) {
                activateParam(i);
            }
        }
    }

    // startEdit on the last label grabs focus; restore it to the first param
    if (parameterWithFocus) {
        setFocusTo(*parameterWithFocus);
    }
}

void ToolEngine::activateParam(int index)
{
    auto* label = ovpLabels[index].get();

    if (!label->isActive()) {
        // Set the initial points before making the label visible. The points/value will be
        // overridden by the redraw triggered by the phase change. Seeding at the previous cursor
        // position prevents a redraw from flashing at the origin.
        const Base::Vector3d cursorPosition(prevCursorPos.x, prevCursorPos.y, 0.0);
        label->setPoints(cursorPosition, cursorPosition);
        label->activate();
    }

    label->startEdit(0.0, keymanager.get());
}

std::optional<int> ToolEngine::paramPhase(int index) const
{
    if (phaseOffsets.size() < 2) {
        return std::nullopt;
    }

    // First offset that is strictly greater than index
    auto nextBoundary = std::ranges::upper_bound(phaseOffsets, index);

    if (nextBoundary == phaseOffsets.begin() || nextBoundary == phaseOffsets.end()) {
        return std::nullopt;
    }

    auto currentBoundary = std::prev(nextBoundary);
    return static_cast<int>(std::distance(phaseOffsets.begin(), currentBoundary));
}

bool ToolEngine::isSet(int index) const
{
    if (!inBounds(index, ovpLabels)) {
        return false;
    }
    return ovpLabels[index]->isSet;
}

std::optional<double> ToolEngine::getValue(int index) const
{
    if (!isSet(index)) {
        return std::nullopt;
    }
    return ovpLabels[index]->getValue();
}

void ToolEngine::updateIfUnset(int index, double val, const Base::Unit& unit)
{
    if (!inBounds(index, ovpLabels)) {
        return;
    }
    if (ovpLabels[index]->isSet) {
        return;
    }
    if (isParameterVisible(index)) {
        ovpLabels[index]->setSpinboxValue(val, unit);
    }
}

void ToolEngine::update(int index, double val, const Base::Unit& unit)
{
    if (!inBounds(index, ovpLabels)) {
        return;
    }
    if (isParameterVisible(index)) {
        ovpLabels[index]->setSpinboxValue(val, unit);
    }
}

Gui::EditableDatumLabel* ToolEngine::param(int index)
{
    if (!inBounds(index, ovpLabels)) {
        return nullptr;
    }
    return ovpLabels[index].get();
}

int ToolEngine::paramCount() const
{
    return std::ssize(ovpLabels);
}

void ToolEngine::unsetParam(int index)
{
    if (!inBounds(index, ovpLabels)) {
        return;
    }
    unsetParam(ovpLabels[index].get());
}

void ToolEngine::cycleFocusForward()
{
    int total = std::ssize(ovpLabels) + nWidgetParams;
    if (total == 0) {
        return;
    }

    int index = parameterWithFocus ? (*parameterWithFocus + 1) % total : 0;

    auto trySetFocus = [this, total](int& idx) -> bool {
        while (idx < std::ssize(ovpLabels)) {
            if (isParamOfPhase(idx, currentPhase) && isParameterVisible(idx)) {
                setFocusTo(idx);
                return true;
            }
            idx++;
        }
        // Try widget params
        if (idx < total) {
            if (toolWidget) {
                int widgetIdx = idx - std::ssize(ovpLabels);
                toolWidget->setParameterFocus(widgetIdx);
                parameterWithFocus = idx;
            }
            return true;
        }
        return false;
    };

    if (!trySetFocus(index)) {
        index = 0;  // wrap around to the beginning
        trySetFocus(index);
    }
}

bool ToolEngine::setFocusTo(int index)
{
    if (!inBounds(index, ovpLabels)) {
        return false;
    }
    if (!isParameterVisible(index)) {
        return false;
    }
    ovpLabels[index]->setFocusToSpinbox();
    parameterWithFocus = index;
    return true;
}

void ToolEngine::restoreFocus()
{
    // Widget parameters are out of OVP range; setFocusTo() leaves their focus alone.
    if (focusAutoPassing && parameterWithFocus) {
        setFocusTo(*parameterWithFocus);
    }
}

void ToolEngine::finishAllInPhase(int phase)
{
    if (phase < 0 || phase + 1 >= std::ssize(phaseOffsets)) {
        return;
    }

    for (int i = phaseOffsets[phase]; i < phaseOffsets[phase + 1]; i++) {
        if (!isParameterVisible(i)) {
            continue;
        }

        auto& label = *ovpLabels[i];
        label.isSet = true;
        label.hasFinishedEditing = true;
        handleOVPValueChanged(i, label.getValue());
    }
}

/// Returns the icon for the given base name, appending the construction suffix when needed.
/// Falls back to the base icon if the construction variant doesn't exist.
static QIcon schemaIcon(const std::string& baseName, bool constructionMode)
{
    QIcon icon;
    auto& factory = Gui::BitmapFactory();
    if (constructionMode) {
        auto constrName = baseName + std::string(constrIconSuffix);
        icon = factory.iconFromTheme(constrName.c_str());
    }
    if (icon.isNull()) {
        icon = factory.iconFromTheme(baseName.c_str());
    }
    return icon;
}

/// Sets translated labels, tooltips, and icons on the widget from schema data.
static void applySchemaToWidget(
    SketcherToolDefaultWidget* widget,
    const ToolSchema& schema,
    int mode,
    bool constructionMode
)
{
    const char* ctx = schema.name.c_str();
    const auto& modeDef = schema.modes[mode];

    // Widget params: labels, units, ranges, defaults, decimals
    for (int i = 0; i < std::ssize(modeDef.widgetParams); ++i) {
        const auto& wp = modeDef.widgetParams[i];
        if (!wp.label.empty()) {
            widget->setParameterLabel(i, QApplication::translate(ctx, wp.label.c_str()));
        }
        widget->configureParameterUnit(i, wp.unit);
        widget->configureParameterMin(i, wp.min);
        widget->configureParameterMax(i, wp.max);
        widget->configureParameterInitialValue(i, wp.def);
        // Decimals must be set last — setUnit/setValue can reset them.
        if (wp.decimals) {
            widget->configureParameterDecimals(i, *wp.decimals);
        }
    }

    // Checkbox labels, tooltips, defaults, and icons
    for (int i = 0; i < std::ssize(modeDef.widgetCheckboxes); ++i) {
        const auto& cb = modeDef.widgetCheckboxes[i];
        if (!cb.label.empty()) {
            widget->setCheckboxLabel(i, QApplication::translate(ctx, cb.label.c_str()));
        }
        if (!cb.tooltip.empty()) {
            widget->setCheckboxToolTip(i, QApplication::translate(ctx, cb.tooltip.c_str()));
        }
        widget->setCheckboxChecked(i, cb.def);
        if (!cb.icon.empty()) {
            widget->setCheckboxIcon(i, schemaIcon(cb.icon, constructionMode));
        }
    }

    // Construction method combobox (always at index 0 when present)
    int comboOffset = 0;
    if (schema.includeConstructionMethodCombobox) {
        comboOffset = 1;
        widget->setComboboxLabel(0, QApplication::translate("ToolSchema", constructionMethodLabel));

        QStringList names;
        names.reserve(std::ssize(schema.modes));
        for (const auto& m : schema.modes) {
            names.append(QApplication::translate(ctx, m.name.c_str()));
        }
        widget->setComboboxElements(0, names);
        widget->setComboboxIndex(0, mode);

        for (int m = 0; m < std::ssize(schema.modes); ++m) {
            if (!schema.modes[m].icon.empty()) {
                widget->setComboboxItemIcon(0, m, schemaIcon(schema.modes[m].icon, constructionMode));
            }
        }
    }

    // Schema-declared comboboxes (offset by 1 when construction method combobox is present)
    for (int c = 0; c < std::ssize(modeDef.widgetComboboxes); ++c) {
        const auto& combo = modeDef.widgetComboboxes[c];
        int widgetIndex = c + comboOffset;
        if (!combo.label.empty()) {
            widget->setComboboxLabel(widgetIndex, QApplication::translate(ctx, combo.label.c_str()));
        }
        if (!combo.items.empty()) {
            QStringList items;
            items.reserve(std::ssize(combo.items));
            for (const auto& item : combo.items) {
                items.append(QApplication::translate(ctx, item.c_str()));
            }
            widget->setComboboxElements(widgetIndex, items);
        }
    }
}

void ToolEngine::initWidget(
    SketcherToolDefaultWidget* widget,
    const ToolSchema& schema,
    int mode,
    bool constructionMode
)
{
    if (!widget || mode < 0 || mode >= std::ssize(schema.modes)) {
        return;
    }
    toolWidget = widget;
    const auto& modeDef = schema.modes[mode];
    nWidgetParams = std::ssize(modeDef.widgetParams);

    int nCheckbox = std::ssize(modeDef.widgetCheckboxes);
    int nCombobox = std::ssize(modeDef.widgetComboboxes)
        + (schema.includeConstructionMethodCombobox ? 1 : 0);

    connParamTabOrEnter = toolWidget->registerParameterTabOrEnterPressed(
        [this](int /*parameterindex*/) { cycleFocusForward(); }
    );

    connParamValueChanged = toolWidget->registerParameterValueChanged(
        [this](int parameterindex, double value) {
            if (onWidgetParamChanged) {
                onWidgetParamChanged(parameterindex, value);
            }
            focusAutoPassing = false;
            if (onFinishControlsChanged) {
                onFinishControlsChanged();
            }
            focusAutoPassing = true;
        }
    );

    connCheckboxChanged = toolWidget->registerCheckboxCheckedChanged(
        [this](int checkboxindex, bool value) {
            if (onCheckboxChanged) {
                onCheckboxChanged(checkboxindex, value);
            }
            if (onFinishControlsChanged) {
                onFinishControlsChanged();
            }
        }
    );

    connComboboxChanged = toolWidget->registerComboboxSelectionChanged(
        [this](int comboboxindex, int value) {
            if (onComboboxChanged) {
                onComboboxChanged(comboboxindex, value);
            }
            if (onFinishControlsChanged) {
                onFinishControlsChanged();
            }
        }
    );

    // Populating the widget must not be mistaken for user input.
    auto signalBlock = blockWidgetSignals();

    toolWidget->initNParameters(nWidgetParams, keymanager.get());
    toolWidget->initNCheckboxes(nCheckbox);
    toolWidget->initNComboboxes(nCombobox);

    applySchemaToWidget(toolWidget, schema, mode, constructionMode);
}

ToolEngine::WidgetSignalBlock ToolEngine::blockWidgetSignals()
{
    return {
        fastsignals::shared_connection_block(connParamTabOrEnter),
        fastsignals::shared_connection_block(connParamValueChanged),
        fastsignals::shared_connection_block(connCheckboxChanged),
        fastsignals::shared_connection_block(connComboboxChanged),
    };
}

void ToolEngine::resetWidget(const ToolSchema& schema, int mode, bool constructionMode)
{
    if (!toolWidget || mode < 0 || mode >= std::ssize(schema.modes)) {
        return;
    }

    fastsignals::shared_connection_block paramFocusBlock(connParamTabOrEnter);
    fastsignals::shared_connection_block paramBlock(connParamValueChanged);
    fastsignals::shared_connection_block checkboxBlock(connCheckboxChanged);
    fastsignals::shared_connection_block comboboxBlock(connComboboxChanged);

    const auto& modeDef = schema.modes[mode];
    nWidgetParams = std::ssize(modeDef.widgetParams);
    int nCheckbox = std::ssize(modeDef.widgetCheckboxes);
    int nCombobox = std::ssize(modeDef.widgetComboboxes)
        + (schema.includeConstructionMethodCombobox ? 1 : 0);

    toolWidget->initNParameters(nWidgetParams, keymanager.get());
    toolWidget->initNCheckboxes(nCheckbox);
    toolWidget->initNComboboxes(nCombobox);

    applySchemaToWidget(toolWidget, schema, mode, constructionMode);
}

void ToolEngine::applyWidgetDecimals(const ToolSchema& schema, int mode)
{
    if (!toolWidget || mode < 0 || mode >= std::ssize(schema.modes)) {
        return;
    }
    const auto& modeDef = schema.modes[mode];
    for (int i = 0; i < std::ssize(modeDef.widgetParams); ++i) {
        if (modeDef.widgetParams[i].decimals) {
            toolWidget->configureParameterDecimals(i, *modeDef.widgetParams[i].decimals);
        }
    }
}

bool ToolEngine::isParameterVisible(int index)
{
    if (!inBounds(index, ovpLabels)) {
        return false;
    }
    return visibilityManager.isVisible(ovpLabels[index].get());
}

void ToolEngine::toggleDynamicOverride()
{
    visibilityManager.toggleDynamicOverride();
}

bool ToolEngine::shouldDrawPositionAtCursor() const
{
    return visibilityManager.visibility() != VisibilityManager::Visibility::ShowAll;
}

bool ToolEngine::shouldDrawDimensionsAtCursor() const
{
    return visibilityManager.visibility() == VisibilityManager::Visibility::Hidden;
}

void ToolEngine::setPrevCursorPosition(Base::Vector2d pos)
{
    prevCursorPos = pos;
}

Base::Vector2d ToolEngine::prevCursorPosition() const
{
    return prevCursorPos;
}

void ToolEngine::setLastEnforcedPosition(Base::Vector2d pos)
{
    lastEnforcedPos = pos;
}

Base::Vector2d ToolEngine::lastEnforcedPosition() const
{
    return lastEnforcedPos;
}

bool ToolEngine::hasFirstMoveOccurred() const
{
    return firstMoveInit;
}

void ToolEngine::setFirstMoveOccurred()
{
    firstMoveInit = true;
}

void ToolEngine::resetFirstMove()
{
    firstMoveInit = false;
}

DrawSketchKeyboardManager* ToolEngine::keyManager()
{
    return keymanager.get();
}

// --- Private ---

void ToolEngine::unsetParam(Gui::EditableDatumLabel* label)
{
    label->isSet = false;
    label->hasFinishedEditing = false;
    label->setColor(colorManager.dimConstrDeactivatedColor);
    label->setLockedAppearance(false);
}

void ToolEngine::handleOVPValueChanged(int index, double value)
{
    try {
        // After finishing editing, cycle focus to next unlocked parameter
        if (ovpLabels[index]->hasFinishedEditing) {
            auto findNextUnlocked = [this](int startIndex) -> std::optional<int> {
                for (int i = startIndex; i < std::ssize(ovpLabels); i++) {
                    if (isParamOfPhase(i, currentPhase) && !ovpLabels[i]->hasFinishedEditing) {
                        return i;
                    }
                }
                return std::nullopt;
            };

            auto nextUnlocked = findNextUnlocked(index + 1);
            auto firstOfPhase = findNextUnlocked(0);

            if (nextUnlocked) {
                setFocusTo(*nextUnlocked);
            }
            else if (firstOfPhase) {
                setFocusTo(*firstOfPhase);
            }
        }

        if (onOVPValueChanged) {
            onOVPValueChanged(index, value);
        }

        if (onFinishControlsChanged) {
            onFinishControlsChanged();
        }
    }
    catch (const Base::Exception& e) {
        e.reportException();
    }
    catch (const std::exception& e) {
        Base::Console().error("C++ exception in ToolEngine value changed: %s\n", e.what());
    }
}

bool ToolEngine::isParamOfPhase(int index, int phase) const
{
    return paramPhase(index) == phase;
}
