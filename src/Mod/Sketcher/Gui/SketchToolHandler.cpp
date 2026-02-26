// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <cmath>

#include <QApplication>

#include <App/Application.h>
#include <Base/Console.h>
#include <Gui/BitmapFactory.h>
#include <Gui/Command.h>
#include <Gui/CommandT.h>

#include "SketchToolHandler.h"
#include "Utils.h"

using namespace SketcherGui;

namespace
{
/// OVP enforcement can produce non-finite positions (e.g. degenerate input); those must not be used.
bool isFiniteSketchPosition(const Base::Vector2d& pos)
{
    return std::isfinite(pos.x) && std::isfinite(pos.y);
}
}  // namespace

// --- Construction / Destruction ---

SketchToolHandler::SketchToolHandler(int initialMode)
    : currentMode(initialMode)
{}

SketchToolHandler::~SketchToolHandler() = default;

// --- DrawSketchHandler overrides (final pipeline) ---

void SketchToolHandler::mouseMove(SnapManager::SnapHandle snapHandle)
{
    Base::Vector2d onSketchPos = snapHandle.compute();
    if (!snapToTangentHint(onSketchPos)) {
        snapToParallelPerpendicularHint(onSketchPos);
    }

    // Track first move for OVP activation
    if (!toolEngine->hasFirstMoveOccurred()) {
        toolEngine->setFirstMoveOccurred();
        toolEngine->activatePhase(currentPhase);
    }

    enforceOVP(onSketchPos);
    if (!isFiniteSketchPosition(onSketchPos)) {
        return;
    }
    toolEngine->setPrevCursorPosition(onSketchPos);
    toolEngine->setLastEnforcedPosition(onSketchPos);
    toolEngine->restoreFocus();

    updateDataAndDrawToPosition(onSketchPos);
    adaptOVP(onSketchPos);
}

bool SketchToolHandler::pressButton(Base::Vector2d onSketchPos)
{
    if (!snapToTangentHint(onSketchPos)) {
        snapToParallelPerpendicularHint(onSketchPos);
    }

    // Ensure controller state is initialized even if no mouseMove occurred
    if (!toolEngine->hasFirstMoveOccurred()) {
        toolEngine->setFirstMoveOccurred();
        toolEngine->activatePhase(currentPhase);
    }

    enforceOVP(onSketchPos);
    if (!isFiniteSketchPosition(onSketchPos)) {
        return false;
    }
    toolEngine->setPrevCursorPosition(onSketchPos);
    toolEngine->setLastEnforcedPosition(onSketchPos);
    toolEngine->restoreFocus();

    updateDataAndDrawToPosition(onSketchPos);
    adaptOVP(onSketchPos);

    onButtonPressed(onSketchPos);
    return true;
}

bool SketchToolHandler::releaseButton(Base::Vector2d onSketchPos)
{
    Q_UNUSED(onSketchPos);
    finish();
    return true;
}

void SketchToolHandler::registerPressedKey(bool pressed, int key)
{
    // M key cycles construction methods
    if (key == SoKeyboardEvent::M && pressed && !isEndPhase()) {
        if (modeCount() > 1) {
            int nextMode = (currentMode + 1) % modeCount();
            setMode(nextMode);
        }
    }
    else if (key == SoKeyboardEvent::ESCAPE && pressed) {
        cancelCurrentAction();
        return;  // handler may be destroyed by quit()/purgeHandler()
    }

    // Tool-specific key shortcuts (U, J, R, F, etc.)
    onToolKeyPressed(pressed, key);

    // TAB cycles focus
    if (key == SoKeyboardEvent::TAB && !pressed && toolEngine) {
        toolEngine->cycleFocusForward();
    }
}

void SketchToolHandler::pressRightButton(Base::Vector2d onSketchPos)
{
    Q_UNUSED(onSketchPos);
    cancelCurrentAction();
}

void SketchToolHandler::cancelCurrentAction()
{
    rightButtonOrEsc();
}

// --- Phase management ---

int SketchToolHandler::phase() const
{
    return currentPhase;
}

bool SketchToolHandler::isPhase(int p) const
{
    return currentPhase == p;
}

bool SketchToolHandler::isFirstPhase() const
{
    return currentPhase == 0;
}

bool SketchToolHandler::isEndPhase() const
{
    return currentPhase >= endPhase;
}

void SketchToolHandler::setPhase(int p)
{
    currentPhase = p;
    nextPhaseValue = std::nullopt;  // a pending request refers to the phase being left
    onPhaseChanged();
}

void SketchToolHandler::moveToNextPhase()
{
    setPhase(firstActivePhaseFrom(currentPhase + 1));
}

int SketchToolHandler::firstActivePhaseFrom(int p) const
{
    while (p < endPhase && !isPhaseActive(p)) {
        p++;
    }
    return p;
}

void SketchToolHandler::setNextPhase(int p)
{
    nextPhaseValue = p;
}

// --- Mode management ---

int SketchToolHandler::mode() const
{
    return currentMode;
}

void SketchToolHandler::setMode(int m)
{
    currentMode = m;
    const auto& schema = getSchema();
    if (m >= 0 && m < std::ssize(schema.modes)) {
        endPhase = std::ssize(schema.modes[m].phases);
        sugConstraints.resize(schema.modes[m].autoConstraintSlots);
    }

    updateCursor();

    if (resetOnModeChange()) {
        reset();
    }

    redrawAtCurrentPosition();
}

int SketchToolHandler::modeCount() const
{
    return std::ssize(getSchema().modes);
}

// --- OVP access ---

bool SketchToolHandler::isActivated() const
{
    return toolEngine != nullptr;
}

ToolEngine& SketchToolHandler::ovp()
{
    return *toolEngine;
}

const ToolEngine& SketchToolHandler::ovp() const
{
    return *toolEngine;
}

// --- Default implementations for optional overrides ---

void SketchToolHandler::addOVPConstraints()
{}
void SketchToolHandler::adaptDrawingToOVPChange(int index, double value)
{
    Q_UNUSED(index);
    Q_UNUSED(value);
}
void SketchToolHandler::adaptDrawingToWidgetParamChange(int index, double value)
{
    Q_UNUSED(index);
    Q_UNUSED(value);
}
void SketchToolHandler::adaptDrawingToCheckboxChange(int index, bool value)
{
    Q_UNUSED(index);
    Q_UNUSED(value);
}
void SketchToolHandler::onToolKeyPressed(bool pressed, int key)
{
    Q_UNUSED(pressed);
    Q_UNUSED(key);
}
bool SketchToolHandler::isPhaseActive(int phase) const
{
    Q_UNUSED(phase);
    return true;
}

bool SketchToolHandler::canGoToNextPhase()
{
    return true;
}

void SketchToolHandler::onButtonPressed(Base::Vector2d onSketchPos)
{
    updateDataAndDrawToPosition(onSketchPos);
    if (canGoToNextPhase()) {
        moveToNextPhase();
    }
}

void SketchToolHandler::createShape(bool onlyeditoutline)
{
    Q_UNUSED(onlyeditoutline);
}

void SketchToolHandler::configureOVP()
{}
void SketchToolHandler::configureWidget()
{}
void SketchToolHandler::onReset()
{}
void SketchToolHandler::angleSnappingControl()
{}

bool SketchToolHandler::resetOnModeChange()
{
    return true;
}

// --- Activation ---

void SketchToolHandler::activated()
{
    avoidRedundants = sketchgui->AvoidRedundant.getValue() && sketchgui->Autoconstraints.getValue();

    ParameterGrp::handle hGrp = App::GetApplication().GetParameterGroupByPath(
        "User parameter:BaseApp/Preferences/Mod/Sketcher"
    );

    const auto& schema = getSchema();

    continuousMode = schema.continuousMode && hGrp->GetBool("ContinuousCreationMode", true);

    if (currentMode >= 0 && currentMode < std::ssize(schema.modes)) {
        endPhase = std::ssize(schema.modes[currentMode].phases);
        sugConstraints.resize(schema.modes[currentMode].autoConstraintSlots);
    }

    // Initialize OVP engine (constructed here, not in handler ctor, to avoid
    // pulling in App::Application and Qt dependencies before activation)
    toolEngine = std::make_unique<ToolEngine>();
    toolEngine->init(schema, currentMode, getViewer());
    configureOVP();

    // Wire OVP callbacks
    toolEngine->onOVPValueChanged = [this](int index, double value) {
        handleOVPValueChanged(index, value);
    };
    toolEngine->onFinishControlsChanged = [this]() {
        handleFinishControlsChanged();
    };
    toolEngine->onComboboxChanged = [this](int comboboxindex, int value) {
        handleComboboxChanged(comboboxindex, value);
    };
    toolEngine->onWidgetParamChanged = [this](int index, double value) {
        adaptDrawingToWidgetParamChange(index, value);
    };
    toolEngine->onCheckboxChanged = [this](int index, bool value) {
        adaptDrawingToCheckboxChange(index, value);
    };
    toolEngine->onEditingCanceled = [this]() {
        cancelCurrentAction();  // handler may be destroyed by quit()/purgeHandler()
    };

    applyCursor();
    updateHint();

    // The widget was already created during preActivated() → signalToolChanged(),
    // but onWidgetChanged() early-returned because toolEngine didn't exist yet.
    // Now that toolEngine is ready, populate the widget.
    onWidgetChanged();
}

// --- NVI ---

std::string SketchToolHandler::getToolName() const
{
    return getSchema().name;
}

QString SketchToolHandler::getCrosshairCursorSVGName() const
{
    const auto& schema = getSchema();
    if (currentMode >= 0 && currentMode < std::ssize(schema.modes)) {
        const auto& modeCursor = schema.modes[currentMode].cursorSVG;
        if (!modeCursor.empty()) {
            return QString::fromStdString(modeCursor);
        }
    }
    return QString::fromStdString(schema.cursorSVG);
}

std::unique_ptr<QWidget> SketchToolHandler::createWidget() const
{
    return std::make_unique<SketcherToolDefaultWidget>();
}

bool SketchToolHandler::isWidgetVisible() const
{
    ParameterGrp::handle hGrp = App::GetApplication().GetParameterGroupByPath(
        "User parameter:BaseApp/Preferences/Mod/Sketcher/Tools"
    );
    if (hGrp->GetInt("OnViewParameterVisibility", 1) == 0) {
        return false;
    }

    const auto& schema = getSchema();
    if (schema.includeConstructionMethodCombobox) {
        return true;
    }
    for (const auto& m : schema.modes) {
        if (!m.widgetParams.empty() || !m.widgetCheckboxes.empty() || !m.widgetComboboxes.empty()) {
            return true;
        }
    }
    return false;
}

QPixmap SketchToolHandler::getToolIcon() const
{
    const auto& schema = getSchema();
    if (currentMode < 0 || currentMode >= std::ssize(schema.modes)) {
        return QPixmap();
    }
    const auto& icon = schema.modes[currentMode].icon;
    if (icon.empty()) {
        return QPixmap();
    }
    return Gui::BitmapFactory().pixmap(icon.c_str());
}

QString SketchToolHandler::getToolWidgetText() const
{
    const auto& schema = getSchema();
    if (schema.widgetText.empty()) {
        return QString();
    }
    return QApplication::translate(schema.name.c_str(), schema.widgetText.c_str());
}

std::list<Gui::InputHint> SketchToolHandler::getToolHints() const
{
    return Gui::lookupHints<HintState>({mode(), phase()}, getToolHintSchema());
}

void SketchToolHandler::setupWidget()
{
    auto* widget = static_cast<SketcherToolDefaultWidget*>(toolwidget);
    const auto& schema = getSchema();
    if (currentMode >= 0 && currentMode < std::ssize(schema.modes)) {
        toolEngine->initWidget(widget, schema, currentMode, isConstructionMode());

        // Tools sync the widget to their own state here; that must not echo back as user input.
        auto signalBlock = toolEngine->blockWidgetSignals();
        configureWidget();
        toolEngine->applyWidgetDecimals(schema, currentMode);
    }
}

void SketchToolHandler::onWidgetChanged()
{
    if (!isActivated()) {
        return;
    }
    setupWidget();
    toolEngine->resetFirstMove();
}

// --- Internal lifecycle ---

bool SketchToolHandler::finish()
{
    if (!isEndPhase()) {
        return false;
    }

    unsetCursor();
    resetPositionText();

    try {
        executeCommands();

        if (!sugConstraints.empty()) {
            addOVPConstraints();
            createAutoConstraints();
        }
    }
    catch (const Base::RuntimeError& e) {
        Base::Console().error(e.what());
    }

    try {
        tryAutoRecomputeIfNotSolve(sketchgui->getSketchObject());
    }
    catch (const Base::RuntimeError& e) {
        Base::Console().error(e.what());
    }

    return handleContinuousMode();
}

void SketchToolHandler::reset()
{
    clearEdit();
    resetParallelPerpendicularHint();

    for (auto& ac : sugConstraints) {
        ac.clear();
    }

    AutoConstraints.clear();
    ShapeGeometry.clear();
    ShapeConstraints.clear();

    onReset();

    const auto& schema = getSchema();
    nextPhaseValue = std::nullopt;

    // Make sure focus is not lost if the new mode has no OVP to take it.
    ensureFocus();

    toolEngine->reset(schema, currentMode);
    configureOVP();

    // toolEngine->reset() destroys widget connections; re-wire them
    if (toolwidget) {
        setupWidget();
    }

    toolEngine->resetFirstMove();

    // Go back to the first phase through the regular phase change, so angle snapping, hints
    // and OVPs follow the new phase and the next shape is drawn at the cursor right away.
    if (currentPhase != 0) {
        setPhase(0);
    }

    applyCursor();
    updateHint();
}

bool SketchToolHandler::handleContinuousMode()
{
    if (continuousMode) {
        reset();
        return false;
    }
    else {
        sketchgui->purgeHandler();
        return true;
    }
}

void SketchToolHandler::rightButtonOrEsc()
{
    if (isFirstPhase()) {
        quit();
    }
    else {
        handleContinuousMode();
    }
}

bool SketchToolHandler::onPhaseChanged()
{
    angleSnappingControl();

    resetPositionText();
    updateHint();

    toolEngine->activatePhase(currentPhase);

    if (isEndPhase()) {
        return !finish();
    }

    // If not end, do a mouseMove to refresh state
    if (continuousMode || !isEndPhase()) {
        redrawAtCurrentPosition();
    }

    return true;
}

// --- OVP callback handlers ---

void SketchToolHandler::handleOVPValueChanged(int index, double value)
{
    adaptDrawingToOVPChange(index, value);
}

void SketchToolHandler::handleFinishControlsChanged()
{
    // Tools request the next phase from adaptOVP(), which also runs on plain mouse moves. Only a
    // request made while redrawing for this control change may be applied.
    nextPhaseValue = std::nullopt;

    redrawAtCurrentPosition();

    int currentPhaseBeforeCheck = currentPhase;
    preselectAtPoint(toolEngine->lastEnforcedPosition());
    updateDataAndDrawToPosition(toolEngine->lastEnforcedPosition());

    // Check if nextPhase was set by adaptOVP/enforceOVP
    if (nextPhaseValue) {
        int next = firstActivePhaseFrom(*nextPhaseValue);
        nextPhaseValue = std::nullopt;
        bool shouldReprocess = next != endPhase && next != currentPhaseBeforeCheck
            && toolEngine->hasFirstMoveOccurred();
        setPhase(next);

        if (shouldReprocess) {
            redrawAtCurrentPosition();
        }
    }
}

void SketchToolHandler::handleComboboxChanged(int comboboxindex, int value)
{
    if (handlingModeChange) {
        return;
    }

    const auto& schema = getSchema();
    if (schema.includeConstructionMethodCombobox && comboboxindex == 0 && modeCount() > 1) {
        if (value >= 0 && value < modeCount() && value != currentMode) {
            Base::StateLocker lock(handlingModeChange, true);
            setMode(value);
        }
    }
}

// --- Drawing helpers ---

void SketchToolHandler::drawPositionAtCursorChecked(const Base::Vector2d& position)
{
    if (toolEngine->shouldDrawPositionAtCursor()) {
        drawPositionAtCursor(position);
    }
}

void SketchToolHandler::drawDirectionAtCursorChecked(
    const Base::Vector2d& position,
    const Base::Vector2d& origin
)
{
    if (toolEngine->shouldDrawDimensionsAtCursor()) {
        drawDirectionAtCursor(position, origin);
    }
}

void SketchToolHandler::drawWidthHeightAtCursorChecked(
    const Base::Vector2d& position,
    double val1,
    double val2
)
{
    if (toolEngine->shouldDrawDimensionsAtCursor()) {
        drawWidthHeightAtCursor(position, val1, val2);
    }
}

void SketchToolHandler::drawDoubleAtCursorChecked(
    const Base::Vector2d& position,
    double value,
    Base::Unit unit
)
{
    if (toolEngine->shouldDrawDimensionsAtCursor()) {
        drawDoubleAtCursor(position, value, unit);
    }
}

// --- Shape geometry helpers ---

Sketcher::Constraint* SketchToolHandler::addToShapeConstraints(
    Sketcher::ConstraintType type,
    int first,
    Sketcher::PointPos firstPos,
    int second,
    Sketcher::PointPos secondPos,
    int third,
    Sketcher::PointPos thirdPos
)
{
    auto constr = std::make_unique<Sketcher::Constraint>();
    constr->Type = type;
    constr->First = first;
    constr->FirstPos = firstPos;
    constr->Second = second;
    constr->SecondPos = secondPos;
    constr->Third = third;
    constr->ThirdPos = thirdPos;
    return ShapeConstraints.emplace_back(std::move(constr)).get();
}

Part::GeomLineSegment* SketchToolHandler::addLineToShapeGeometry(
    Base::Vector3d p1,
    Base::Vector3d p2,
    bool constructionMode
)
{
    auto line = std::make_unique<Part::GeomLineSegment>();
    line->setPoints(p1, p2);
    Sketcher::GeometryFacade::setConstruction(line.get(), constructionMode);
    return static_cast<Part::GeomLineSegment*>(ShapeGeometry.emplace_back(std::move(line)).get());
}

Part::GeomArcOfCircle* SketchToolHandler::addArcToShapeGeometry(
    Base::Vector3d center,
    double start,
    double end,
    double radius,
    bool constructionMode
)
{
    auto arc = std::make_unique<Part::GeomArcOfCircle>();
    arc->setCenter(center);
    arc->setRange(start, end, true);
    arc->setRadius(radius);
    Sketcher::GeometryFacade::setConstruction(arc.get(), constructionMode);
    return static_cast<Part::GeomArcOfCircle*>(ShapeGeometry.emplace_back(std::move(arc)).get());
}

Part::GeomPoint* SketchToolHandler::addPointToShapeGeometry(Base::Vector3d p1, bool constructionMode)
{
    auto point = std::make_unique<Part::GeomPoint>();
    point->setPoint(p1);
    Sketcher::GeometryFacade::setConstruction(point.get(), constructionMode);
    return static_cast<Part::GeomPoint*>(ShapeGeometry.emplace_back(std::move(point)).get());
}

Part::GeomEllipse* SketchToolHandler::addEllipseToShapeGeometry(
    Base::Vector3d center,
    Base::Vector3d majorAxisDir,
    double majorRadius,
    double minorRadius,
    bool constructionMode
)
{
    auto ellipse = std::make_unique<Part::GeomEllipse>();
    ellipse->setMajorRadius(majorRadius);
    ellipse->setMinorRadius(minorRadius);
    ellipse->setMajorAxisDir(majorAxisDir);
    ellipse->setCenter(center);
    Sketcher::GeometryFacade::setConstruction(ellipse.get(), constructionMode);
    return static_cast<Part::GeomEllipse*>(ShapeGeometry.emplace_back(std::move(ellipse)).get());
}

Part::GeomCircle* SketchToolHandler::addCircleToShapeGeometry(
    Base::Vector3d center,
    double radius,
    bool constructionMode
)
{
    auto circle = std::make_unique<Part::GeomCircle>();
    circle->setRadius(radius);
    circle->setCenter(center);
    Sketcher::GeometryFacade::setConstruction(circle.get(), constructionMode);
    return static_cast<Part::GeomCircle*>(ShapeGeometry.emplace_back(std::move(circle)).get());
}

void SketchToolHandler::commandAddShapeGeometryAndConstraints()
{
    auto shapeGeometry = toPointerVector(ShapeGeometry);
    std::string sketchObj = Gui::Command::getObjectCmd(sketchgui->getObject());
    Gui::Command::doCommand(Gui::Command::Doc, "ActiveSketch = %s\n", sketchObj.c_str());
    Gui::Command::doCommand(
        Gui::Command::Doc,
        Sketcher::PythonConverter::convert(
            sketchObj,
            shapeGeometry,
            Sketcher::PythonConverter::Mode::OmitInternalGeometry
        )
            .c_str()
    );

    size_t initialConstraintCount = sketchgui->getSketchObject()->Constraints.getSize();
    auto shapeConstraints = toPointerVector(ShapeConstraints);
    Gui::Command::doCommand(
        Gui::Command::Doc,
        Sketcher::PythonConverter::convert(sketchObj, shapeConstraints).c_str()
    );

    reassignVirtualSpace(initialConstraintCount);
}

void SketchToolHandler::DrawShapeGeometry()
{
    drawEdit(toPointerVector(ShapeGeometry));
}

void SketchToolHandler::CreateAndDrawShapeGeometry()
{
    createShape(true);
    drawEdit(toPointerVector(ShapeGeometry));
}

// --- Auto-constraint helpers ---

void SketchToolHandler::generateAutoConstraintsOnElement(
    const std::vector<AutoConstraint>& autoConstrs,
    int geoId1,
    Sketcher::PointPos posId1
)
{
    if (!sketchgui->Autoconstraints.getValue()) {
        return;
    }

    for (const auto& ac : autoConstrs) {
        if (!generateOneAutoConstraintFromSuggestion(ac, geoId1, posId1, AutoConstraints)) {
            return;
        }
    }
}

void SketchToolHandler::createGeneratedAutoConstraints(bool owncommand)
{
    try {
        if (owncommand) {
            openCommand(QT_TRANSLATE_NOOP("Command", "Add Auto-Constraints"));
        }

        tryAddAutoConstraints();

        if (owncommand) {
            commitCommand();
        }
    }
    catch (const Base::PyException&) {
        if (owncommand) {
            abortCommand();
        }
    }
}

void SketchToolHandler::tryAddAutoConstraints()
{
    addGeneratedAutoConstraints(AutoConstraints);
}

void SketchToolHandler::removeRedundantAutoConstraints()
{
    if (!filterRedundantAutoConstraints(AutoConstraints)) {
        // This exception stops the procedure here, which means that:
        // 1) Geometry (and constraints of the geometry in case of a multicurve shape)
        // are created 2) No autoconstrains are actually added 3) No widget mandated
        // constraints are added
        THROWM(
            Base::RuntimeError,
            QT_TRANSLATE_NOOP(
                "Notifications",
                "Redundant constraint is not an autoconstraint. No autoconstraints "
                "or additional constraints were added. Please report!"
            ) "\n"
        );
    }
}

void SketchToolHandler::diagnoseWithAutoConstraints()
{
    auto sketchobject = getSketchObject();
    auto autoConstraints = toPointerVector(AutoConstraints);

    sketchobject->diagnoseAdditionalConstraints(autoConstraints);

    if (sketchobject->getLastHasRedundancies() || sketchobject->getLastHasConflicts()) {
        THROWM(
            Base::RuntimeError,
            QT_TRANSLATE_NOOP(
                "Notifications",
                "Unexpected Redundancy/Conflicting constraint. Check the "
                "constraints and autoconstraints of this operation."
            ) "\n"
        );
    }
}

Sketcher::SolverGeometryExtension::PointParameterStatus SketchToolHandler::getPointInfo(
    const Sketcher::GeoElementId& element
)
{
    if (element.isCurve()) {
        THROWM(Base::TypeError, "getPointInfo: Provided geometry element is not a point!")
    }

    auto sketchobject = getSketchObject();
    const auto& solvedsketch = sketchobject->getSolvedSketch();
    auto solvext = solvedsketch.getSolverExtension(element.GeoId);

    if (solvext) {
        return solvext->getPoint(element.Pos);
    }

    THROWM(
        Base::ValueError,
        "Geometry element does not have solver information (possibly when trying to apply "
        "widget constraints)!"
    )
}

int SketchToolHandler::getLineDoFs(int geoid)
{
    auto startpointinfo = getPointInfo(Sketcher::GeoElementId(geoid, Sketcher::PointPos::start));
    auto endpointinfo = getPointInfo(Sketcher::GeoElementId(geoid, Sketcher::PointPos::end));

    return startpointinfo.getDoFs() + endpointinfo.getDoFs();
}

Sketcher::SolverGeometryExtension::EdgeParameterStatus SketchToolHandler::getEdgeInfo(int geoid)
{
    auto sketchobject = getSketchObject();
    const auto& solvedsketch = sketchobject->getSolvedSketch();
    auto solvext = solvedsketch.getSolverExtension(geoid);

    if (solvext) {
        return solvext->getEdgeParameters();
    }

    THROWM(
        Base::ValueError,
        "Geometry does not have solver extension when trying to apply widget constraints!"
    )
}

// --- Private helpers ---

void SketchToolHandler::redrawAtCurrentPosition()
{
    SnapManager::SnapHandle snapHandle(nullptr, toolEngine->prevCursorPosition());
    mouseMove(snapHandle);
}

void SketchToolHandler::reassignVirtualSpace(size_t startIndex)
{
    if (ShapeConstraints.empty()) {
        return;
    }

    std::stringstream stream;
    bool hasConstraintsInVirtualSpace = false;
    for (size_t i = 0; i < ShapeConstraints.size(); ++i) {
        if (ShapeConstraints[i]->isInVirtualSpace) {
            if (hasConstraintsInVirtualSpace) {
                stream << ",";
            }
            stream << i + startIndex;
            hasConstraintsInVirtualSpace = true;
        }
    }
    if (!hasConstraintsInVirtualSpace) {
        return;
    }

    try {
        Gui::cmdAppObjectArgs(
            sketchgui->getObject(),
            "setVirtualSpace([%s], True)",
            stream.str().c_str()
        );
    }
    catch (const Base::Exception& e) {
        Base::Console().error("%s\n", e.what());
    }
}
