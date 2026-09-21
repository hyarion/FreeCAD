// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <Gui/BitmapFactory.h>
#include <Gui/CommandT.h>
#include <Gui/Notifications.h>

#include <Mod/Part/App/Geometry2d.h>

#include "DrawSketchHandlerCircle.h"
#include "Utils.h"

using namespace SketcherGui;

namespace
{
using Gui::SoDatumLabel;
using Function = Gui::EditableDatumLabel::Function;

namespace CenterOVP
{
enum
{
    X,
    Y,
    Rad
};
}  // namespace CenterOVP
namespace RimOVP
{
enum
{
    X1,
    Y1,
    X2,
    Y2,
    X3,
    Y3
};
}  // namespace RimOVP

enum Mode
{
    Center,
    ThreeRim
};

// clang-format off
#define CTX "DSH_Circle"

const ToolSchema circleSchema {
    .name = CTX,
    .widgetText = QT_TRANSLATE_NOOP(CTX, "Circle Parameters"),
    .icon = "Sketcher_CreateCircle",
    .cursorSVG = "Sketcher_Pointer_Create_Circle",
    .widgetVisibility = ToolSchema::WidgetVisibility::Always,
    .continuousMode = true,
    .includeConstructionMethodCombobox = true,
    .modes = {
        {   // Mode 0: Center
            .name = QT_TRANSLATE_NOOP(CTX, "Center"),
            .autoConstraintSlots = 2,
            .cursorSVG = {},
            .icon = "Sketcher_CreateCircle",
            .phases = {
                {
                    {SoDatumLabel::DISTANCEX, Function::Positioning},
                    {SoDatumLabel::DISTANCEY, Function::Positioning},
                },
                {
                    {SoDatumLabel::DIAMETER, Function::Dimensioning},
                },
            },
            .widgetParams = {},
            .widgetCheckboxes = {},
            .widgetComboboxes = {},
        },
        {   // Mode 1: 3 rim points
            .name = QT_TRANSLATE_NOOP(CTX, "3 rim points"),
            .autoConstraintSlots = 3,
            .cursorSVG = "Sketcher_Pointer_Create_3PointCircle",
            .icon = "Sketcher_Create3PointCircle",
            .phases = {
                {
                    {SoDatumLabel::DISTANCEX, Function::Positioning},
                    {SoDatumLabel::DISTANCEY, Function::Positioning},
                },
                {
                    {SoDatumLabel::DISTANCEX, Function::Positioning},
                    {SoDatumLabel::DISTANCEY, Function::Positioning},
                },
                {
                    {SoDatumLabel::DISTANCEX, Function::Positioning},
                    {SoDatumLabel::DISTANCEY, Function::Positioning},
                },
            },
            .widgetParams = {},
            .widgetCheckboxes = {},
            .widgetComboboxes = {},
        },
    },
};

#undef CTX
// clang-format on
}  // namespace

// --- Construction ---

DrawSketchHandlerCircle::DrawSketchHandlerCircle(int initialMode)
    : SketchToolHandler(initialMode)
{}

// --- Schema ---

const ToolSchema& DrawSketchHandlerCircle::getSchema() const
{
    return circleSchema;
}

// --- Input hints ---

Gui::HintTable<SketchToolHandler::HintState> DrawSketchHandlerCircle::getToolHintSchema() const
{
    using enum Gui::InputHint::UserInput;

    const Gui::InputHint switchModeHint {tr("%1 switch mode"), {KeyM}};

    return {
        // Center method
        {.state = {Mode::Center, 0},
         .hints =
             {
                 {tr("%1 pick circle center"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::Center, 1},
         .hints =
             {
                 {tr("%1 pick rim point"), {MouseLeft}},
                 switchModeHint,
             }},

        // ThreeRim method
        {.state = {Mode::ThreeRim, 0},
         .hints =
             {
                 {tr("%1 pick first rim point"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::ThreeRim, 1},
         .hints =
             {
                 {tr("%1 pick second rim point"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::ThreeRim, 2},
         .hints =
             {
                 {tr("%1 pick third rim point"), {MouseLeft}},
                 switchModeHint,
             }},
    };
}

// --- Drawing / data update ---

void DrawSketchHandlerCircle::updateDataAndDrawToPosition(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            drawPositionAtCursorChecked(onSketchPos);

            if (mode() == Mode::Center) {
                centerPoint = onSketchPos;

                seekAndRenderAutoConstraint(sugConstraints[0], onSketchPos, Base::Vector2d());
            }
            else {
                firstPoint = onSketchPos;

                seekAndRenderAutoConstraint(
                    sugConstraints[0],
                    onSketchPos,
                    Base::Vector2d(),
                    AutoConstraint::CURVE
                );
            }
        } break;
        case 1: {
            if (mode() == Mode::ThreeRim) {
                centerPoint = (onSketchPos - firstPoint) / 2 + firstPoint;
            }
            secondPoint = onSketchPos;

            radius = (onSketchPos - centerPoint).Length();

            CreateAndDrawShapeGeometry();

            if (mode() == Mode::Center) {
                drawDoubleAtCursorChecked(onSketchPos, radius);
            }
            else {
                drawPositionAtCursorChecked(onSketchPos);
            }

            seekAndRenderAutoConstraint(
                sugConstraints[1],
                onSketchPos,
                mode() == Mode::Center ? onSketchPos - centerPoint : Base::Vector2d(),
                AutoConstraint::CURVE
            );
        } break;
        case 2: {  // ThreeRim only
            try {
                if (areCollinear(firstPoint, secondPoint, onSketchPos)) {
                    return;
                }

                centerPoint = Part::Geom2dCircle::getCircleCenter(firstPoint, secondPoint, onSketchPos);

                radius = (onSketchPos - centerPoint).Length();

                drawPositionAtCursorChecked(onSketchPos);

                CreateAndDrawShapeGeometry();

                seekAndRenderAutoConstraint(
                    sugConstraints[2],
                    onSketchPos,
                    Base::Vector2d(0.f, 0.f),
                    AutoConstraint::CURVE
                );
            }
            catch (Base::ValueError& e) {
                e.reportException();
            }
        } break;
        default:
            break;
    }
}

// --- Command execution ---

void DrawSketchHandlerCircle::executeCommands()
{
    try {
        createShape(false);

        openCommand(QT_TRANSLATE_NOOP("Command", "Add sketch circle"));

        commandAddShapeGeometryAndConstraints();

        commitCommand();
    }
    catch (const Base::Exception&) {
        Gui::NotifyError(
            sketchgui,
            QT_TRANSLATE_NOOP("Notifications", "Error"),
            QT_TRANSLATE_NOOP("Notifications", "Failed to add circle")
        );

        abortCommand();
        THROWM(
            Base::RuntimeError,
            QT_TRANSLATE_NOOP(
                "Notifications",
                "Tool execution aborted"
            ) "\n"
        )  // This prevents constraints from being
           // applied on non existing geometry
    }
}

// --- Auto-constraints ---

void DrawSketchHandlerCircle::createAutoConstraints()
{
    int circleGeoId = getHighestCurveIndex();

    if (mode() == Mode::Center) {
        generateAutoConstraintsOnElement(sugConstraints[0], circleGeoId, Sketcher::PointPos::mid);
        generateAutoConstraintsOnElement(sugConstraints[1], circleGeoId, Sketcher::PointPos::none);
    }
    else {
        generateAutoConstraintsOnElement(sugConstraints[0], circleGeoId, Sketcher::PointPos::none);
        generateAutoConstraintsOnElement(sugConstraints[1], circleGeoId, Sketcher::PointPos::none);
        generateAutoConstraintsOnElement(sugConstraints[2], circleGeoId, Sketcher::PointPos::none);
    }

    removeRedundantAutoConstraints();

    createGeneratedAutoConstraints(true);

    sugConstraints[0].clear();
    sugConstraints[1].clear();
    if (mode() == Mode::ThreeRim) {
        sugConstraints[2].clear();
    }
}

// --- OVP enforcement ---

void DrawSketchHandlerCircle::enforceOVP(Base::Vector2d& onSketchPos)
{
    switch (phase()) {
        case 0: {
            if (mode() == Mode::Center) {
                if (auto v = ovp().getValue(CenterOVP::X)) {
                    onSketchPos.x = *v;
                }
                if (auto v = ovp().getValue(CenterOVP::Y)) {
                    onSketchPos.y = *v;
                }
            }
            else {
                if (auto v = ovp().getValue(RimOVP::X1)) {
                    onSketchPos.x = *v;
                }
                if (auto v = ovp().getValue(RimOVP::Y1)) {
                    onSketchPos.y = *v;
                }
            }
        } break;
        case 1: {
            if (mode() == Mode::Center) {
                if (auto v = ovp().getValue(CenterOVP::Rad)) {
                    double r = (isDiameter ? 0.5 : 1) * *v;
                    if (r < Precision::Confusion()
                        && ovp().param(CenterOVP::Rad)->hasFinishedEditing) {
                        ovp().unsetParam(CenterOVP::Rad);
                        return;
                    }

                    auto dir = (onSketchPos - centerPoint);
                    if (dir.Length() < Precision::Confusion()) {
                        dir.x = 1.0;
                    }

                    onSketchPos = centerPoint + r * dir.Normalize();
                }
            }
            else {
                if (auto v = ovp().getValue(RimOVP::X2)) {
                    onSketchPos.x = *v;
                }
                if (auto v = ovp().getValue(RimOVP::Y2)) {
                    onSketchPos.y = *v;
                }

                if (ovp().param(RimOVP::X2)->hasFinishedEditing
                    && ovp().param(RimOVP::Y2)->hasFinishedEditing
                    && (onSketchPos - firstPoint).Length() < Precision::Confusion()) {
                    ovp().unsetParam(RimOVP::X2);
                    ovp().unsetParam(RimOVP::Y2);
                }
            }
        } break;
        case 2: {  // ThreeRim only
            if (auto v = ovp().getValue(RimOVP::X3)) {
                onSketchPos.x = *v;
            }
            if (auto v = ovp().getValue(RimOVP::Y3)) {
                onSketchPos.y = *v;
            }
            if (ovp().param(RimOVP::X3)->hasFinishedEditing
                && ovp().param(RimOVP::Y3)->hasFinishedEditing
                && areCollinear(firstPoint, secondPoint, onSketchPos)) {
                ovp().unsetParam(RimOVP::X3);
                ovp().unsetParam(RimOVP::Y3);
            }
        } break;
        default:
            break;
    }
}

// --- OVP adaptation ---

void DrawSketchHandlerCircle::adaptOVP(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            if (mode() == Mode::Center) {
                ovp().updateIfUnset(CenterOVP::X, onSketchPos.x);
                ovp().updateIfUnset(CenterOVP::Y, onSketchPos.y);

                bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
                ovp().param(CenterOVP::X)->setLabelAutoDistanceReverse(!sameSign);
                ovp().param(CenterOVP::Y)->setLabelAutoDistanceReverse(sameSign);
                ovp().param(CenterOVP::X)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
                ovp().param(CenterOVP::Y)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));

                if (ovp().param(CenterOVP::X)->hasFinishedEditing
                    && ovp().param(CenterOVP::Y)->hasFinishedEditing) {
                    setNextPhase(1);
                }
            }
            else {
                ovp().updateIfUnset(RimOVP::X1, onSketchPos.x);
                ovp().updateIfUnset(RimOVP::Y1, onSketchPos.y);

                bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
                ovp().param(RimOVP::X1)->setLabelAutoDistanceReverse(!sameSign);
                ovp().param(RimOVP::Y1)->setLabelAutoDistanceReverse(sameSign);
                ovp().param(RimOVP::X1)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
                ovp().param(RimOVP::Y1)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));

                if (ovp().param(RimOVP::X1)->hasFinishedEditing
                    && ovp().param(RimOVP::Y1)->hasFinishedEditing) {
                    setNextPhase(1);
                }
            }
        } break;
        case 1: {
            if (mode() == Mode::Center) {
                double val = radius * (isDiameter ? 2 : 1);
                ovp().updateIfUnset(CenterOVP::Rad, val);

                Base::Vector3d start = toVector3d(centerPoint);
                Base::Vector3d end = toVector3d(onSketchPos);
                if (isDiameter) {
                    start = toVector3d(centerPoint - (onSketchPos - centerPoint));
                }
                ovp().param(CenterOVP::Rad)->setPoints(start, end);

                if (ovp().param(CenterOVP::Rad)->hasFinishedEditing) {
                    setNextPhase(2);
                }
            }
            else {
                ovp().updateIfUnset(RimOVP::X2, onSketchPos.x);
                ovp().updateIfUnset(RimOVP::Y2, onSketchPos.y);

                bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
                ovp().param(RimOVP::X2)->setLabelAutoDistanceReverse(!sameSign);
                ovp().param(RimOVP::Y2)->setLabelAutoDistanceReverse(sameSign);
                ovp().param(RimOVP::X2)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
                ovp().param(RimOVP::Y2)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));

                // ThreeRim phase 1→2: *either* param finishes
                if (ovp().param(RimOVP::X2)->hasFinishedEditing
                    || ovp().param(RimOVP::Y2)->hasFinishedEditing) {
                    setNextPhase(2);
                }
            }
        } break;
        case 2: {  // ThreeRim only
            ovp().updateIfUnset(RimOVP::X3, onSketchPos.x);
            ovp().updateIfUnset(RimOVP::Y3, onSketchPos.y);

            bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
            ovp().param(RimOVP::X3)->setLabelAutoDistanceReverse(!sameSign);
            ovp().param(RimOVP::Y3)->setLabelAutoDistanceReverse(sameSign);
            ovp().param(RimOVP::X3)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
            ovp().param(RimOVP::Y3)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));

            if (ovp().param(RimOVP::X3)->hasFinishedEditing
                && ovp().param(RimOVP::Y3)->hasFinishedEditing) {
                setNextPhase(3);
            }
        } break;
        default:
            break;
    }
}

// --- OVP constraints ---

void DrawSketchHandlerCircle::addOVPConstraints()
{
    // No OVP constraints for ThreeRim mode
    if (mode() != Mode::Center) {
        return;
    }

    App::DocumentObject* obj = sketchgui->getObject();

    int firstCurve = getHighestCurveIndex();

    auto x0 = ovp().getValue(CenterOVP::X);
    auto y0 = ovp().getValue(CenterOVP::Y);
    auto rad = ovp().getValue(CenterOVP::Rad);

    using namespace Sketcher;

    auto constraintx0 = [&]() {
        ConstraintToAttachment(GeoElementId(firstCurve, PointPos::mid), GeoElementId::VAxis, *x0, obj);
    };

    auto constrainty0 = [&]() {
        ConstraintToAttachment(GeoElementId(firstCurve, PointPos::mid), GeoElementId::HAxis, *y0, obj);
    };

    auto constraintradius = [&]() {
        if (isDiameter) {
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Diameter',%d,%f)) ",
                firstCurve,
                radius * 2
            );
        }
        else {
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Radius',%d,%f)) ",
                firstCurve,
                radius
            );
        }

        const std::vector<Sketcher::Constraint*>& ConStr
            = sketchgui->getSketchObject()->Constraints.getValues();
        int index = static_cast<int>(ConStr.size()) - 1;
        moveConstraint(index, ovp().prevCursorPosition());
    };

    if (AutoConstraints.empty()) {
        if (x0) {
            constraintx0();
        }

        if (y0) {
            constrainty0();
        }

        if (rad) {
            constraintradius();
        }
    }
    else {
        auto startpointinfo = getPointInfo(GeoElementId(firstCurve, PointPos::mid));

        if (x0 && startpointinfo.isXDoF()) {
            constraintx0();

            diagnoseWithAutoConstraints();

            startpointinfo = getPointInfo(GeoElementId(firstCurve, PointPos::mid));
        }

        if (y0 && startpointinfo.isYDoF()) {
            constrainty0();

            diagnoseWithAutoConstraints();
        }

        auto edgeinfo = getEdgeInfo(firstCurve);
        auto circle = static_cast<SolverGeometryExtension::Circle&>(edgeinfo);

        if (rad && circle.isRadiusDoF()) {
            constraintradius();
        }
    }
}

// --- Phase gating ---

bool DrawSketchHandlerCircle::canGoToNextPhase()
{
    if (phase() == 1 && radius < Precision::Confusion()) {
        return false;
    }
    return true;
}

// --- OVP configuration (radius/diameter preference) ---

void DrawSketchHandlerCircle::configureOVP()
{
    if (mode() != Mode::Center) {
        return;
    }

    ParameterGrp::handle hGrp = App::GetApplication().GetParameterGroupByPath(
        "User parameter:BaseApp/Preferences/Mod/Sketcher/dimensioning"
    );
    bool dimDiameter = hGrp->GetBool("DimensioningDiameter", true);
    bool dimRadius = hGrp->GetBool("DimensioningRadius", true);

    if (dimRadius && !dimDiameter) {
        isDiameter = false;
        ovp().param(CenterOVP::Rad)->setLabelType(SoDatumLabel::RADIUS, Function::Dimensioning);
    }
}

// --- Shape creation ---

void DrawSketchHandlerCircle::createShape(bool onlyeditoutline)
{
    Q_UNUSED(onlyeditoutline);

    ShapeGeometry.clear();

    if (radius < Precision::Confusion()) {
        return;
    }

    addCircleToShapeGeometry(toVector3d(centerPoint), radius, isConstructionMode());
}
