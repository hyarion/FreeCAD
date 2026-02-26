// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include <Inventor/events/SoKeyboardEvent.h>

#include <Base/Exception.h>
#include <Gui/Command.h>
#include <Gui/InputHint.h>

#include <Mod/Part/App/Geometry.h>
#include <Mod/Sketcher/App/Constraint.h>
#include <Mod/Sketcher/App/GeoEnum.h>
#include <Mod/Sketcher/App/GeometryFacade.h>
#include <Mod/Sketcher/App/PythonConverter.h>
#include <Mod/Sketcher/App/SketchObject.h>
#include <Mod/Sketcher/App/SolverGeometryExtension.h>

#include "AutoConstraint.h"
#include "DrawSketchHandler.h"
#include "ToolEngine.h"
#include "SnapManager.h"
#include "ToolSchema.h"
#include "ViewProviderSketch.h"

namespace SketcherGui
{

/** @brief Non-templated base class for geometry creation tools.
 *
 * Absorbs DrawSketchDefaultHandler (~1300 lines) and DrawSketchControllableHandler (~220 lines)
 * into a single runtime-polymorphic class driven by ToolSchema data.
 *
 * Tools inherit from this and implement virtual methods providing geometric meaning.
 * All mechanism (phase management, OVP lifecycle, mouse pipeline, keyboard routing,
 * auto-constraint resolution) lives here.
 *
 * @par Dependency injection / testability notes
 *
 * This class currently mixes three distinct concerns:
 *  1. **Pure data** -- schema metadata and input-hint tables (no runtime deps)
 *  2. **UI wiring** -- ToolEngine, widget, cursor (needs App prefs + Qt)
 *  3. **Geometric logic** -- updateData, enforceOVP, constraints (needs sketch object)
 *
 * To keep tools testable without bootstrapping the full application,
 * ToolEngine is held as a @c unique_ptr and constructed lazily in @c activated().  This lets
 * unit tests instantiate a handler and query its schema / hint table without
 * pulling in App::Application or QApplication.
 *
 * A future refactor could go further by splitting these concerns into separate
 * collaborators injected via the constructor (see "Dependency Injection in C++ --
 * A Practical Guide", Pete Muldoon, C++Now 2024).  Concretely:
 *  - Extract a @c ToolMetadata interface for schema + hints (pure data, no deps).
 *  - Inject ToolEngine (or a factory/provider) rather than constructing it internally.
 *  - Inject the sketch-object accessor so geometric logic can be tested with a
 *    mock sketch.
 *
 * Each step is independently valuable and can be done incrementally.
 */
class SketchToolHandler: public DrawSketchHandler
{
    Q_DECLARE_TR_FUNCTIONS(SketcherGui::SketchToolHandler)

public:
    explicit SketchToolHandler(int initialMode = 0);
    ~SketchToolHandler() override;

    using HintState = std::pair<int, int>;

    /** @name Tool must implement (geometric meaning) */
    //@{
    virtual const ToolSchema& getSchema() const = 0;
    virtual Gui::HintTable<HintState> getToolHintSchema() const = 0;
    virtual void updateDataAndDrawToPosition(Base::Vector2d pos) = 0;
    virtual void executeCommands() = 0;
    virtual void createAutoConstraints() = 0;
    virtual void enforceOVP(Base::Vector2d& pos) = 0;
    virtual void adaptOVP(Base::Vector2d pos) = 0;
    //@}

    /** @name Tool may override (special cases) */
    //@{
    virtual void addOVPConstraints();
    virtual void adaptDrawingToOVPChange(int index, double value);
    virtual void adaptDrawingToWidgetParamChange(int index, double value);
    virtual void adaptDrawingToCheckboxChange(int index, bool value);
    virtual bool canGoToNextPhase();
    virtual void onButtonPressed(Base::Vector2d pos);
    virtual void createShape(bool onlyeditoutline);
    virtual void configureOVP();
    virtual void configureWidget();
    virtual void onReset();
    virtual void angleSnappingControl();
    virtual bool resetOnModeChange();
    virtual void onToolKeyPressed(bool pressed, int key);
    virtual bool isPhaseActive(int phase) const;
    //@}

    /** @name DrawSketchHandler overrides (final -- not overridable by tools) */
    //@{
    void mouseMove(SnapManager::SnapHandle snapHandle) override final;
    bool pressButton(Base::Vector2d onSketchPos) override final;
    bool releaseButton(Base::Vector2d onSketchPos) override final;
    void registerPressedKey(bool pressed, int key) override final;
    void pressRightButton(Base::Vector2d onSketchPos) override final;
    void cancelCurrentAction() override final;
    //@}

    /** @name Phase (state) management */
    //@{
    int phase() const;
    bool isPhase(int p) const;
    bool isFirstPhase() const;
    bool isEndPhase() const;
    void setPhase(int p);
    void moveToNextPhase();
    void setNextPhase(int p);
    //@}

    /** @name Mode (construction method) management */
    //@{
    int mode() const;
    void setMode(int m);
    int modeCount() const;
    //@}

    /** @name Engine access (convenience forwarding to ToolEngine) */
    //@{
    ToolEngine& ovp();
    const ToolEngine& ovp() const;
    //@}

    /** @name Shape geometry helpers (from DrawSketchDefaultHandler) */
    //@{
    auto addToShapeConstraints(
        Sketcher::ConstraintType type,
        int first,
        Sketcher::PointPos firstPos = Sketcher::PointPos::none,
        int second = Sketcher::GeoEnum::GeoUndef,
        Sketcher::PointPos secondPos = Sketcher::PointPos::none,
        int third = Sketcher::GeoEnum::GeoUndef,
        Sketcher::PointPos thirdPos = Sketcher::PointPos::none
    ) -> Sketcher::Constraint*;

    Part::GeomLineSegment* addLineToShapeGeometry(
        Base::Vector3d p1,
        Base::Vector3d p2,
        bool constructionMode
    );
    Part::GeomArcOfCircle* addArcToShapeGeometry(
        Base::Vector3d center,
        double start,
        double end,
        double radius,
        bool constructionMode
    );
    Part::GeomPoint* addPointToShapeGeometry(Base::Vector3d p1, bool constructionMode);
    Part::GeomEllipse* addEllipseToShapeGeometry(
        Base::Vector3d center,
        Base::Vector3d majorAxisDir,
        double majorRadius,
        double minorRadius,
        bool constructionMode
    );
    Part::GeomCircle* addCircleToShapeGeometry(
        Base::Vector3d center,
        double radius,
        bool constructionMode
    );

    void commandAddShapeGeometryAndConstraints();
    void DrawShapeGeometry();
    void CreateAndDrawShapeGeometry();
    //@}

    /** @name Auto-constraint helpers (from DrawSketchDefaultHandler) */
    //@{
    void generateAutoConstraintsOnElement(
        const std::vector<AutoConstraint>& autoConstrs,
        int geoId1,
        Sketcher::PointPos posId1
    );
    void createGeneratedAutoConstraints(bool owncommand);
    void tryAddAutoConstraints();
    void removeRedundantAutoConstraints();
    void diagnoseWithAutoConstraints();

    Sketcher::SolverGeometryExtension::PointParameterStatus getPointInfo(
        const Sketcher::GeoElementId& element
    );
    int getLineDoFs(int geoid);
    Sketcher::SolverGeometryExtension::EdgeParameterStatus getEdgeInfo(int geoid);
    //@}

    /** @name Drawing helpers (forwarding through OVP visibility checks) */
    //@{
    void drawPositionAtCursorChecked(const Base::Vector2d& position);
    void drawDirectionAtCursorChecked(const Base::Vector2d& position, const Base::Vector2d& origin);
    void drawWidthHeightAtCursorChecked(const Base::Vector2d& position, double val1, double val2);
    void drawDoubleAtCursorChecked(
        const Base::Vector2d& position,
        double value,
        Base::Unit unit = Base::Unit::Length
    );
    //@}

protected:
    void activated() override;

    std::vector<std::vector<AutoConstraint>> sugConstraints;
    std::vector<std::unique_ptr<Part::Geometry>> ShapeGeometry;
    std::vector<std::unique_ptr<Sketcher::Constraint>> ShapeConstraints;
    std::vector<std::unique_ptr<Sketcher::Constraint>> AutoConstraints;

    bool avoidRedundants = true;
    bool continuousMode = true;

    std::string getToolName() const override;
    QString getCrosshairCursorSVGName() const override;
    std::unique_ptr<QWidget> createWidget() const override;
    bool isWidgetVisible() const override;
    QPixmap getToolIcon() const override;
    QString getToolWidgetText() const override;
    std::list<Gui::InputHint> getToolHints() const override;

private:
    void onWidgetChanged() override;

    bool finish();
    void reset();
    bool handleContinuousMode();
    void rightButtonOrEsc();
    bool onPhaseChanged();

    /// Returns p, or the first phase after it for which isPhaseActive() holds (or the end phase).
    int firstActivePhaseFrom(int p) const;

    /// Wired as ToolEngine callbacks
    void handleOVPValueChanged(int index, double value);
    void handleFinishControlsChanged();
    void handleComboboxChanged(int comboboxindex, int value);

    /// Wires the widget to the engine, applies schema, then lets the tool customise.
    void setupWidget();

    /// Re-runs the mouseMove pipeline at the last known cursor position.
    void redrawAtCurrentPosition();

    void reassignVirtualSpace(size_t startIndex);

    /// Whether the tool engine has been constructed (happens in activated()).
    bool isActivated() const;

    std::unique_ptr<ToolEngine> toolEngine;  // lazy — constructed in activated(), see class docstring

    int currentPhase = 0;
    int endPhase = 1;  // computed from schema mode's phaseCount
    std::optional<int> nextPhaseValue;

    int currentMode = 0;
    bool handlingModeChange = false;
};

}  // namespace SketcherGui
