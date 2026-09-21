// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <algorithm>

#include <Gui/BitmapFactory.h>
#include <Gui/CommandT.h>
#include <Gui/Notifications.h>

#include <Mod/Part/App/Geometry2d.h>

#include "DrawSketchHandlerArc.h"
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
    Rad,
    StartAngle,
    ArcAngle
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
#define CTX "DSH_Arc"

const ToolSchema arcSchema {
    .name = CTX,
    .widgetText = QT_TRANSLATE_NOOP(CTX, "Arc Parameters"),
    .icon = "Sketcher_CreateArc",
    .cursorSVG = "Sketcher_Pointer_Create_Arc",
    .widgetVisibility = ToolSchema::WidgetVisibility::Always,
    .continuousMode = true,
    .includeConstructionMethodCombobox = true,
    .modes = {
        {   // Mode 0: Center
            .name = QT_TRANSLATE_NOOP(CTX, "Center"),
            .autoConstraintSlots = 3,
            .cursorSVG = {},
            .icon = "Sketcher_CreateArc",
            .phases = {
                {
                    {SoDatumLabel::DISTANCEX, Function::Positioning},
                    {SoDatumLabel::DISTANCEY, Function::Positioning},
                },
                {
                    {SoDatumLabel::RADIUS, Function::Dimensioning},
                    {SoDatumLabel::ANGLE, Function::Dimensioning},
                },
                {
                    {SoDatumLabel::ANGLE, Function::Dimensioning},
                },
            },
            .widgetParams = {},
            .widgetCheckboxes = {},
            .widgetComboboxes = {},
        },
        {   // Mode 1: 3 rim points
            .name = QT_TRANSLATE_NOOP(CTX, "3 rim points"),
            .autoConstraintSlots = 3,
            .cursorSVG = "Sketcher_Pointer_Create_3PointArc",
            .icon = "Sketcher_Create3PointArc",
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

DrawSketchHandlerArc::DrawSketchHandlerArc(int initialMode)
    : SketchToolHandler(initialMode)
{}

// --- Schema ---

const ToolSchema& DrawSketchHandlerArc::getSchema() const
{
    return arcSchema;
}

// --- Input hints ---

Gui::HintTable<SketchToolHandler::HintState> DrawSketchHandlerArc::getToolHintSchema() const
{
    using enum Gui::InputHint::UserInput;

    const Gui::InputHint switchModeHint {tr("%1 switch mode"), {KeyM}};

    return {
        // Center method
        {.state = {Mode::Center, 0},
         .hints =
             {
                 {tr("%1 pick arc center"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::Center, 1},
         .hints =
             {
                 {tr("%1 pick arc start point"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::Center, 2},
         .hints =
             {
                 {tr("%1 pick arc end point"), {MouseLeft}},
                 switchModeHint,
             }},

        // ThreeRim method
        {.state = {Mode::ThreeRim, 0},
         .hints =
             {
                 {tr("%1 pick first arc point"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::ThreeRim, 1},
         .hints =
             {
                 {tr("%1 pick second arc point"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::ThreeRim, 2},
         .hints =
             {
                 {tr("%1 pick third arc point"), {MouseLeft}},
                 switchModeHint,
             }},
    };
}

// --- Drawing / data update ---

void DrawSketchHandlerArc::updateDataAndDrawToPosition(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            drawPositionAtCursorChecked(onSketchPos);

            if (mode() == Mode::Center) {
                centerPoint = onSketchPos;
            }
            else {
                firstPoint = onSketchPos;
            }

            seekAndRenderAutoConstraint(sugConstraints[0], onSketchPos, Base::Vector2d());
        } break;
        case 1: {
            if (mode() == Mode::Center) {
                firstPoint = onSketchPos;
                startAngle = (firstPoint - centerPoint).Angle();
            }
            else {
                centerPoint = (onSketchPos - firstPoint) / 2 + firstPoint;
                secondPoint = onSketchPos;
            }

            radius = (onSketchPos - centerPoint).Length();

            CreateAndDrawShapeGeometry();

            if (mode() == Mode::Center) {
                drawDirectionAtCursorChecked(onSketchPos, centerPoint);
            }
            else {
                drawPositionAtCursorChecked(onSketchPos);
            }

            seekAndRenderAutoConstraint(sugConstraints[1], onSketchPos, Base::Vector2d());
        } break;
        case 2: {
            double startAngleBackup = startAngle;

            if (mode() == Mode::Center) {
                secondPoint = onSketchPos;
                double angle1 = (onSketchPos - centerPoint).Angle() - startAngle;
                double angle2 = angle1 + (angle1 < 0. ? 2 : -2) * std::numbers::pi;
                arcAngle = abs(angle1 - arcAngle) < abs(angle2 - arcAngle) ? angle1 : angle2;

                if (arcAngle > 0) {
                    endAngle = startAngle + arcAngle;
                }
                else {
                    endAngle = startAngle;
                    startAngle = startAngle + arcAngle;
                }
            }
            else {
                if (areCollinear(firstPoint, secondPoint, onSketchPos)) {
                    return;
                }
                centerPoint = Part::Geom2dCircle::getCircleCenter(firstPoint, secondPoint, onSketchPos);
                radius = (onSketchPos - centerPoint).Length();

                double angle1 = (firstPoint - centerPoint).Angle();
                double angle2 = (secondPoint - centerPoint).Angle();
                double angle3 = (onSketchPos - centerPoint).Angle();

                // Always build arc counter-clockwise
                // Point 3 is between Point 1 and 2
                if (angle3 > std::min(angle1, angle2) && angle3 < std::max(angle1, angle2)) {
                    if (angle2 > angle1) {
                        arcPos1 = Sketcher::PointPos::start;
                        arcPos2 = Sketcher::PointPos::end;
                    }
                    else {
                        arcPos1 = Sketcher::PointPos::end;
                        arcPos2 = Sketcher::PointPos::start;
                    }
                    startAngle = std::min(angle1, angle2);
                    endAngle = std::max(angle1, angle2);
                    arcAngle = endAngle - startAngle;
                }
                // Point 3 is not between Point 1 and 2
                else {
                    if (angle2 > angle1) {
                        arcPos1 = Sketcher::PointPos::end;
                        arcPos2 = Sketcher::PointPos::start;
                    }
                    else {
                        arcPos1 = Sketcher::PointPos::start;
                        arcPos2 = Sketcher::PointPos::end;
                    }
                    startAngle = std::max(angle1, angle2);
                    endAngle = std::min(angle1, angle2);
                    arcAngle = 2 * std::numbers::pi - (startAngle - endAngle);
                }
            }

            CreateAndDrawShapeGeometry();

            if (mode() == Mode::Center) {
                startAngle = startAngleBackup;
                drawDoubleAtCursorChecked(onSketchPos, arcAngle, Base::Unit::Angle);
                seekAndRenderAutoConstraint(sugConstraints[2], onSketchPos, Base::Vector2d(0.0, 0.0));
            }
            else {
                drawPositionAtCursorChecked(onSketchPos);
                seekAndRenderAutoConstraint(
                    sugConstraints[2],
                    onSketchPos,
                    Base::Vector2d(0.f, 0.f),
                    AutoConstraint::CURVE
                );
            }
        } break;
        default:
            break;
    }
}

// --- Command execution ---

void DrawSketchHandlerArc::executeCommands()
{
    if (mode() == Mode::Center) {
        if (arcAngle > 0) {
            endAngle = startAngle + arcAngle;
        }
        else {
            endAngle = startAngle;
            startAngle += arcAngle;
        }
    }

    try {
        createShape(false);

        openCommand(QT_TRANSLATE_NOOP("Command", "Add sketch arc"));

        commandAddShapeGeometryAndConstraints();

        commitCommand();
    }
    catch (const Base::Exception&) {
        abortCommand();
        THROWM(Base::RuntimeError, QT_TRANSLATE_NOOP("Notifications", "Tool execution aborted") "\n")
    }
}

// --- Auto-constraints ---

void DrawSketchHandlerArc::createAutoConstraints()
{
    int arcGeoId = getHighestCurveIndex();

    if (mode() == Mode::Center) {
        // Prevent overconstraining when the arc center is placed symmetrically (at the midpoint)
        // of a line and the arc endpoints are coincident with the endpoints of the same line.
        Sketcher::SketchObject* sketchObj = sketchgui->getSketchObject();
        for (auto& centerAC : sugConstraints[0]) {
            if (centerAC.Type == Sketcher::ConstraintType::Symmetric) {
                int lineGeoId = centerAC.GeoId;

                auto isCoincidentToLineEndpoint = [sketchObj, lineGeoId](const auto& ac) {
                    if (ac.Type != Sketcher::ConstraintType::Coincident) {
                        return false;
                    }
                    return sketchObj->arePointsCoincident(
                               ac.GeoId,
                               ac.PosId,
                               lineGeoId,
                               Sketcher::PointPos::start
                           )
                        || sketchObj->arePointsCoincident(
                            ac.GeoId,
                            ac.PosId,
                            lineGeoId,
                            Sketcher::PointPos::end
                        );
                };

                bool startCoincident
                    = std::ranges::any_of(sugConstraints[1], isCoincidentToLineEndpoint);
                bool endCoincident = std::ranges::any_of(sugConstraints[2], isCoincidentToLineEndpoint);

                if (startCoincident && endCoincident) {
                    // Change symmetry to PointOnObject to maintain center on line without
                    // overconstraining
                    centerAC.Type = Sketcher::ConstraintType::PointOnObject;
                }
            }
        }

        generateAutoConstraintsOnElement(sugConstraints[0], arcGeoId, Sketcher::PointPos::mid);
        generateAutoConstraintsOnElement(
            sugConstraints[1],
            arcGeoId,
            (arcAngle > 0) ? Sketcher::PointPos::start : Sketcher::PointPos::end
        );
        generateAutoConstraintsOnElement(
            sugConstraints[2],
            arcGeoId,
            (arcAngle > 0) ? Sketcher::PointPos::end : Sketcher::PointPos::start
        );
    }
    else {
        generateAutoConstraintsOnElement(sugConstraints[0], arcGeoId, arcPos1);
        generateAutoConstraintsOnElement(sugConstraints[1], arcGeoId, arcPos2);
        generateAutoConstraintsOnElement(sugConstraints[2], arcGeoId, Sketcher::PointPos::none);
    }

    removeRedundantAutoConstraints();

    createGeneratedAutoConstraints(true);

    sugConstraints[0].clear();
    sugConstraints[1].clear();
    sugConstraints[2].clear();
}

// --- OVP enforcement ---

void DrawSketchHandlerArc::enforceOVP(Base::Vector2d& onSketchPos)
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
                Base::Vector2d dir = onSketchPos - centerPoint;
                if (dir.Length() < Precision::Confusion()) {
                    dir.x = 1.0;
                }
                double rad = dir.Length();

                if (auto v = ovp().getValue(CenterOVP::Rad)) {
                    rad = *v;
                    if (rad < Precision::Confusion()
                        && ovp().param(CenterOVP::Rad)->hasFinishedEditing) {
                        ovp().unsetParam(CenterOVP::Rad);
                        return;
                    }

                    onSketchPos = centerPoint + rad * dir.Normalize();
                }

                if (auto v = ovp().getValue(CenterOVP::StartAngle)) {
                    double angle = Base::toRadians(*v);
                    onSketchPos.x = centerPoint.x + cos(angle) * rad;
                    onSketchPos.y = centerPoint.y + sin(angle) * rad;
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
        case 2: {
            if (mode() == Mode::Center) {
                if (auto v = ovp().getValue(CenterOVP::ArcAngle)) {
                    double angle = Base::toRadians(*v);
                    if (fmod(fabs(angle), 2 * std::numbers::pi) < Precision::Confusion()
                        && ovp().param(CenterOVP::ArcAngle)->hasFinishedEditing) {
                        ovp().unsetParam(CenterOVP::ArcAngle);
                        return;
                    }

                    arcAngle = angle;

                    double endAng = startAngle + angle;
                    onSketchPos.x = centerPoint.x + cos(endAng) * radius;
                    onSketchPos.y = centerPoint.y + sin(endAng) * radius;
                }
            }
            else {
                if (auto v = ovp().getValue(RimOVP::X3)) {
                    onSketchPos.x = *v;
                }
                if (auto v = ovp().getValue(RimOVP::Y3)) {
                    onSketchPos.y = *v;
                }
            }
        } break;
        default:
            break;
    }
}

// --- OVP adaptation ---

void DrawSketchHandlerArc::adaptOVP(Base::Vector2d onSketchPos)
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
                ovp().updateIfUnset(CenterOVP::Rad, radius);

                double range = Base::toDegrees(startAngle);
                ovp().updateIfUnset(CenterOVP::StartAngle, range, Base::Unit::Angle);

                Base::Vector3d start = toVector3d(centerPoint);
                Base::Vector3d end = toVector3d(onSketchPos);

                ovp().param(CenterOVP::Rad)->setPoints(start, end);
                ovp().param(CenterOVP::StartAngle)->setPoints(start, Base::Vector3d());
                ovp().param(CenterOVP::StartAngle)->setLabelRange(startAngle);

                if (ovp().param(CenterOVP::Rad)->hasFinishedEditing
                    && ovp().param(CenterOVP::StartAngle)->hasFinishedEditing) {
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

                if (ovp().param(RimOVP::X2)->hasFinishedEditing
                    && ovp().param(RimOVP::Y2)->hasFinishedEditing) {
                    setNextPhase(2);
                }
            }
        } break;
        case 2: {
            if (mode() == Mode::Center) {
                double range = Base::toDegrees(arcAngle);
                ovp().updateIfUnset(CenterOVP::ArcAngle, range, Base::Unit::Angle);

                Base::Vector3d start = toVector3d(centerPoint);
                ovp().param(CenterOVP::ArcAngle)->setPoints(start, Base::Vector3d());
                ovp().param(CenterOVP::ArcAngle)->setLabelStartAngle(startAngle);
                ovp().param(CenterOVP::ArcAngle)->setLabelRange(arcAngle);

                if (ovp().param(CenterOVP::ArcAngle)->hasFinishedEditing) {
                    setNextPhase(3);
                }
            }
            else {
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
            }
        } break;
        default:
            break;
    }
}

// --- OVP constraints ---

void DrawSketchHandlerArc::addOVPConstraints()
{
    App::DocumentObject* obj = sketchgui->getObject();

    int firstCurve = getHighestCurveIndex();

    using namespace Sketcher;

    if (mode() == Mode::Center) {
        auto x0 = ovp().getValue(CenterOVP::X);
        auto y0 = ovp().getValue(CenterOVP::Y);
        auto rad = ovp().getValue(CenterOVP::Rad);
        auto arcAng = ovp().getValue(CenterOVP::ArcAngle);

        auto constraintx0 = [&]() {
            ConstraintToAttachment(GeoElementId(firstCurve, PointPos::mid), GeoElementId::VAxis, *x0, obj);
        };

        auto constrainty0 = [&]() {
            ConstraintToAttachment(GeoElementId(firstCurve, PointPos::mid), GeoElementId::HAxis, *y0, obj);
        };

        auto constraintradius = [&]() {
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Radius',%d,%f)) ",
                firstCurve,
                fabs(radius)
            );
        };

        auto constraintangle = [&]() {
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Angle',%d,%f)) ",
                firstCurve,
                fabs(arcAngle)
            );
        };

        if (AutoConstraints.empty()) {
            if (x0 && y0 && *x0 == 0. && *y0 == 0.) {
                ConstraintToAttachment(
                    GeoElementId(firstCurve, PointPos::mid),
                    GeoElementId::RtPnt,
                    0.,
                    obj
                );
            }
            else {
                if (x0) {
                    constraintx0();
                }
                if (y0) {
                    constrainty0();
                }
            }

            if (rad) {
                constraintradius();
            }

            if (arcAng) {
                constraintangle();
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

            auto edgeStartInfo = getPointInfo(GeoElementId(firstCurve, PointPos::start));
            auto edgeEndInfo = getPointInfo(GeoElementId(firstCurve, PointPos::end));
            auto edgeMidInfo = getPointInfo(GeoElementId(firstCurve, PointPos::mid));

            int DoFs = edgeStartInfo.getDoFs() + edgeEndInfo.getDoFs() + edgeMidInfo.getDoFs();

            if (rad && DoFs > 0) {
                constraintradius();
                DoFs--;
            }

            if (arcAng && DoFs > 0) {
                constraintangle();
            }
        }
    }
    else {
        auto x0 = ovp().getValue(RimOVP::X1);
        auto y0 = ovp().getValue(RimOVP::Y1);
        auto p3 = ovp().getValue(RimOVP::X2);
        auto p4 = ovp().getValue(RimOVP::Y2);

        auto constraintx0 = [&]() {
            ConstraintToAttachment(GeoElementId(firstCurve, arcPos1), GeoElementId::VAxis, *x0, obj);
        };

        auto constrainty0 = [&]() {
            ConstraintToAttachment(GeoElementId(firstCurve, arcPos1), GeoElementId::HAxis, *y0, obj);
        };

        auto constraintp3x = [&]() {
            ConstraintToAttachment(GeoElementId(firstCurve, arcPos2), GeoElementId::VAxis, *p3, obj);
        };

        auto constraintp4y = [&]() {
            ConstraintToAttachment(GeoElementId(firstCurve, arcPos2), GeoElementId::HAxis, *p4, obj);
        };

        if (AutoConstraints.empty()) {
            if (x0 && y0 && *x0 == 0. && *y0 == 0.) {
                ConstraintToAttachment(GeoElementId(firstCurve, arcPos1), GeoElementId::RtPnt, 0., obj);
            }
            else {
                if (x0) {
                    constraintx0();
                }
                if (y0) {
                    constrainty0();
                }
            }

            if (p3 && p4 && *p3 == 0. && *p4 == 0.) {
                ConstraintToAttachment(GeoElementId(firstCurve, arcPos2), GeoElementId::RtPnt, 0., obj);
            }
            else {
                if (p3) {
                    constraintp3x();
                }
                if (p4) {
                    constraintp4y();
                }
            }
        }
        else {
            auto startpointinfo = getPointInfo(GeoElementId(firstCurve, arcPos1));

            if (x0 && startpointinfo.isXDoF()) {
                constraintx0();
                diagnoseWithAutoConstraints();
                startpointinfo = getPointInfo(GeoElementId(firstCurve, arcPos1));
            }

            if (y0 && startpointinfo.isYDoF()) {
                constrainty0();
                diagnoseWithAutoConstraints();
            }

            auto endpointinfo = getPointInfo(GeoElementId(firstCurve, arcPos2));

            if (p3 && endpointinfo.isXDoF()) {
                constraintp3x();
                diagnoseWithAutoConstraints();
                endpointinfo = getPointInfo(GeoElementId(firstCurve, arcPos2));
            }

            if (p4 && endpointinfo.isYDoF()) {
                constraintp4y();
            }
        }
    }
}

// --- Phase gating ---

bool DrawSketchHandlerArc::canGoToNextPhase()
{
    if (phase() == 1 && radius < Precision::Confusion()) {
        return false;
    }
    if (phase() == 2 && fabs(arcAngle) < Precision::Confusion()) {
        return false;
    }
    return true;
}

// --- Angle snapping ---

void DrawSketchHandlerArc::angleSnappingControl()
{
    if (mode() == Mode::Center && (phase() == 1 || phase() == 2)) {
        setAngleSnapping(true, centerPoint);
    }
    else {
        setAngleSnapping(false);
    }
}

// --- Shape creation ---

void DrawSketchHandlerArc::createShape(bool onlyeditoutline)
{
    ShapeGeometry.clear();

    if (radius < Precision::Confusion()) {
        return;
    }

    if (phase() == 1) {
        addCircleToShapeGeometry(toVector3d(centerPoint), radius, isConstructionMode());
    }
    else {
        if (fabs(arcAngle) < Precision::Confusion()) {
            return;
        }

        addArcToShapeGeometry(toVector3d(centerPoint), startAngle, endAngle, radius, isConstructionMode());
    }

    if (onlyeditoutline) {
        if (mode() == Mode::Center) {
            if (phase() == 2) {
                const double scale = 0.8;
                addLineToShapeGeometry(
                    toVector3d(centerPoint),
                    Base::Vector3d(
                        centerPoint.x + cos(startAngle) * scale * radius,
                        centerPoint.y + sin(startAngle) * scale * radius,
                        0.
                    ),
                    isConstructionMode()
                );

                addLineToShapeGeometry(
                    toVector3d(centerPoint),
                    Base::Vector3d(
                        centerPoint.x + cos(endAngle) * scale * radius,
                        centerPoint.y + sin(endAngle) * scale * radius,
                        0.
                    ),
                    isConstructionMode()
                );
            }
        }
        else {
            if (phase() == 1) {
                addLineToShapeGeometry(
                    toVector3d(firstPoint),
                    toVector3d(secondPoint),
                    isConstructionMode()
                );
            }
            else if (phase() == 2) {
                const double scale = 0.8;
                addLineToShapeGeometry(
                    toVector3d(centerPoint),
                    toVector3d(centerPoint)
                        + (toVector3d(secondPoint) - toVector3d(centerPoint)) * scale,
                    isConstructionMode()
                );

                addLineToShapeGeometry(
                    toVector3d(centerPoint),
                    toVector3d(centerPoint)
                        + (toVector3d(firstPoint) - toVector3d(centerPoint)) * scale,
                    isConstructionMode()
                );
            }
        }
    }
}
