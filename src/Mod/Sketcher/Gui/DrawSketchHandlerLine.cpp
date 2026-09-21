// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <Gui/BitmapFactory.h>
#include <Gui/CommandT.h>
#include <Gui/Notifications.h>

#include "DrawSketchHandlerLine.h"
#include "Utils.h"

using namespace SketcherGui;

namespace
{
using Gui::SoDatumLabel;
using Function = Gui::EditableDatumLabel::Function;

enum OVP
{
    X0,
    Y0,
    P3,
    P4
};

enum Mode
{
    LengthAngle,
    WidthHeight,
    TwoPoints
};

// clang-format off
#define CTX "DSH_Line"

const ToolSchema lineSchema {
    .name = CTX,
    .widgetText = QT_TRANSLATE_NOOP(CTX, "Line Parameters"),
    .icon = "Sketcher_CreateLine",
    .cursorSVG = "Sketcher_Pointer_Create_Line.svg",
    .widgetVisibility = ToolSchema::WidgetVisibility::WithOnViewParameters,
    .continuousMode = true,
    .includeConstructionMethodCombobox = true,
    .modes = {
        {   // Mode 0: OnePointLengthAngle (polar)
            .name = QT_TRANSLATE_NOOP(CTX, "Point, length, angle"),
            .autoConstraintSlots = 2,
            .cursorSVG = "Sketcher_Pointer_Create_Line_Polar",
            .icon = "Sketcher_CreateLineAngleLength",
            .phases = {
                {
                    {SoDatumLabel::DISTANCEX, Function::Positioning},
                    {SoDatumLabel::DISTANCEY, Function::Positioning},
                },
                {
                    {SoDatumLabel::DISTANCE, Function::Dimensioning},
                    {SoDatumLabel::ANGLE, Function::Dimensioning},
                },
            },
            .widgetParams = {},
            .widgetCheckboxes = {},
            .widgetComboboxes = {},
        },
        {   // Mode 1: OnePointWidthHeight (cartesian delta)
            .name = QT_TRANSLATE_NOOP(CTX, "Point, width, height"),
            .autoConstraintSlots = 2,
            .cursorSVG = {},
            .icon = "Sketcher_CreateLineLengthWidth",
            .phases = {
                {
                    {SoDatumLabel::DISTANCEX, Function::Positioning},
                    {SoDatumLabel::DISTANCEY, Function::Positioning},
                },
                {
                    {SoDatumLabel::DISTANCEX, Function::Dimensioning},
                    {SoDatumLabel::DISTANCEY, Function::Dimensioning},
                },
            },
            .widgetParams = {},
            .widgetCheckboxes = {},
            .widgetComboboxes = {},
        },
        {   // Mode 2: TwoPoints (absolute coordinates)
            .name = QT_TRANSLATE_NOOP(CTX, "2 points"),
            .autoConstraintSlots = 2,
            .cursorSVG = {},
            .icon = "Sketcher_CreateLine",
            .phases = {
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

DrawSketchHandlerLine::DrawSketchHandlerLine(int initialMode)
    : SketchToolHandler(initialMode)
{}

// --- Schema ---

const ToolSchema& DrawSketchHandlerLine::getSchema() const
{
    return lineSchema;
}

// --- Input hints ---

Gui::HintTable<SketchToolHandler::HintState> DrawSketchHandlerLine::getToolHintSchema() const
{
    using enum Gui::InputHint::UserInput;

    const Gui::InputHint switchModeHint {tr("%1 switch mode"), {KeyM}};

    return {
        // LengthAngle method
        {.state = {Mode::LengthAngle, 0},
         .hints =
             {
                 {tr("%1 pick first point"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::LengthAngle, 1},
         .hints =
             {
                 {tr("%1 pick second point"), {MouseLeft}},
                 switchModeHint,
             }},

        // WidthHeight method
        {.state = {Mode::WidthHeight, 0},
         .hints =
             {
                 {tr("%1 pick first point"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::WidthHeight, 1},
         .hints =
             {
                 {tr("%1 pick second point"), {MouseLeft}},
                 switchModeHint,
             }},

        // TwoPoints method
        {.state = {Mode::TwoPoints, 0},
         .hints =
             {
                 {tr("%1 pick first point"), {MouseLeft}},
                 switchModeHint,
             }},
        {.state = {Mode::TwoPoints, 1},
         .hints =
             {
                 {tr("%1 pick second point"), {MouseLeft}},
                 switchModeHint,
             }},
    };
}

// --- Drawing / data update ---

void DrawSketchHandlerLine::updateDataAndDrawToPosition(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            seekAndRenderAutoConstraint(sugConstraints[0], onSketchPos, Base::Vector2d(0.f, 0.f));

            Base::Vector2d snapPoint;
            startPoint = getLineExtensionAutoConstraintSnapPoint(snapPoint) ? snapPoint : onSketchPos;

            drawPositionAtCursorChecked(startPoint);
        } break;
        case 1: {
            seekAndRenderAutoConstraint(sugConstraints[1], onSketchPos, onSketchPos - startPoint);

            Base::Vector2d snapPoint;
            endPoint = getLineExtensionAutoConstraintSnapPoint(snapPoint) ? snapPoint : onSketchPos;

            drawDirectionAtCursorChecked(endPoint, startPoint);

            try {
                CreateAndDrawShapeGeometry();
            }
            catch (const Base::ValueError&) {
            }  // equal points while hovering raise an objection that can be safely ignored
        } break;
        default:
            break;
    }
}

// --- Command execution ---

void DrawSketchHandlerLine::executeCommands()
{
    try {
        createShape(false);

        openCommand(QT_TRANSLATE_NOOP("Command", "Add sketch line"));

        commandAddShapeGeometryAndConstraints();

        commitCommand();
    }
    catch (const Base::Exception&) {
        Gui::NotifyError(
            sketchgui,
            QT_TRANSLATE_NOOP("Notifications", "Error"),
            QT_TRANSLATE_NOOP("Notifications", "Failed to add line")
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

void DrawSketchHandlerLine::createAutoConstraints()
{
    int lineGeoId = getHighestCurveIndex();

    if (avoidRedundants) {
        removeRedundantHorizontalVertical(getSketchObject(), sugConstraints[0], sugConstraints[1]);
    }

    generateAutoConstraintsOnElement(sugConstraints[0], lineGeoId, Sketcher::PointPos::start);
    generateAutoConstraintsOnElement(sugConstraints[1], lineGeoId, Sketcher::PointPos::end);

    removeRedundantAutoConstraints();

    createGeneratedAutoConstraints(true);

    sugConstraints[0].clear();
    sugConstraints[1].clear();
}

// --- OVP enforcement ---

void DrawSketchHandlerLine::enforceOVP(Base::Vector2d& onSketchPos)
{
    switch (phase()) {
        case 0: {
            if (auto v = ovp().getValue(OVP::X0)) {
                onSketchPos.x = *v;
            }
            if (auto v = ovp().getValue(OVP::Y0)) {
                onSketchPos.y = *v;
            }
        } break;
        case 1: {
            if (mode() == Mode::WidthHeight) {
                if (auto len = ovp().getValue(OVP::P3)) {
                    if (fabs(*len) < Precision::Confusion()) {
                        // Both cannot be 0
                        if (auto width = ovp().getValue(OVP::P4)) {
                            if (fabs(*width) < Precision::Confusion()
                                && ovp().param(OVP::P4)->hasFinishedEditing) {
                                ovp().unsetParam(OVP::P3);
                                lengthSign = 0;
                                return;
                            }
                        }
                    }
                    if (lengthSign == 0) {
                        lengthSign = (onSketchPos.x - startPoint.x) >= 0 ? 1 : -1;
                    }
                    onSketchPos.x = startPoint.x + lengthSign * *len;
                }

                if (auto width = ovp().getValue(OVP::P4)) {
                    if (fabs(*width) < Precision::Confusion()) {
                        // Both cannot be 0
                        if (auto len = ovp().getValue(OVP::P3)) {
                            if (fabs(*len) < Precision::Confusion()
                                && ovp().param(OVP::P3)->hasFinishedEditing) {
                                ovp().unsetParam(OVP::P4);
                                widthSign = 0;
                                return;
                            }
                        }
                    }
                    if (widthSign == 0) {
                        widthSign = (onSketchPos.y - startPoint.y) >= 0 ? 1 : -1;
                    }
                    onSketchPos.y = startPoint.y + widthSign * *width;
                }
            }
            else if (mode() == Mode::LengthAngle) {
                Base::Vector2d dir = onSketchPos - startPoint;
                if (dir.Length() < Precision::Confusion()) {
                    dir.x = 1.0;  // if direction null, default to (1,0)
                }
                double len = dir.Length();

                if (auto angle = ovp().getValue(OVP::P4)) {
                    const double rad = Base::toRadians(*angle);
                    const Base::Vector2d ovpDir(cos(rad), sin(rad));
                    capturedDirection = ovpDir;
                }
                else {
                    capturedDirection = dir.Normalize();
                }

                if (auto ovpLen = ovp().getValue(OVP::P3)) {
                    len = *ovpLen;
                    if (len < Precision::Confusion() && ovp().param(OVP::P3)->hasFinishedEditing) {
                        ovp().unsetParam(OVP::P3);
                        capturedDirection = Base::Vector2d(0.0, 0.0);
                        return;
                    }

                    onSketchPos = startPoint + len * capturedDirection;
                }
                else if (ovp().isSet(OVP::P4)) {
                    // only angle is set, project current position onto that angle
                    onSketchPos.ProjectToLine(onSketchPos - startPoint, capturedDirection);
                    onSketchPos += startPoint;
                }
            }
            else {
                // TwoPoints mode
                if (auto v = ovp().getValue(OVP::P3)) {
                    onSketchPos.x = *v;
                }
                if (auto v = ovp().getValue(OVP::P4)) {
                    onSketchPos.y = *v;
                }
            }

            if (ovp().param(OVP::P3)->hasFinishedEditing && ovp().param(OVP::P4)->hasFinishedEditing
                && (onSketchPos - startPoint).Length() < Precision::Confusion()) {
                ovp().unsetParam(OVP::P3);
                ovp().unsetParam(OVP::P4);
                lengthSign = 0;
                widthSign = 0;
            }
        } break;
        default:
            break;
    }
}

// --- OVP adaptation ---

void DrawSketchHandlerLine::adaptOVP(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            ovp().updateIfUnset(OVP::X0, onSketchPos.x);
            ovp().updateIfUnset(OVP::Y0, onSketchPos.y);

            bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
            ovp().param(OVP::X0)->setLabelAutoDistanceReverse(!sameSign);
            ovp().param(OVP::Y0)->setLabelAutoDistanceReverse(sameSign);
            ovp().param(OVP::X0)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
            ovp().param(OVP::Y0)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));

            // Phase 0 → 1
            if (ovp().param(OVP::X0)->hasFinishedEditing && ovp().param(OVP::Y0)->hasFinishedEditing) {
                setNextPhase(1);
            }
        } break;
        case 1: {
            if (mode() == Mode::WidthHeight) {
                Base::Vector3d start = toVector3d(startPoint);
                Base::Vector3d end = toVector3d(endPoint);
                Base::Vector3d vec = end - start;

                ovp().updateIfUnset(OVP::P3, fabs(vec.x));
                ovp().updateIfUnset(OVP::P4, fabs(vec.y));

                bool sameSign = vec.x * vec.y > 0.;
                ovp().param(OVP::P3)->setLabelAutoDistanceReverse(!sameSign);
                ovp().param(OVP::P4)->setLabelAutoDistanceReverse(sameSign);

                ovp().param(OVP::P3)->setPoints(start, end);
                ovp().param(OVP::P4)->setPoints(start, end);
            }
            else if (mode() == Mode::LengthAngle) {
                Base::Vector3d start = toVector3d(startPoint);
                Base::Vector3d end = toVector3d(endPoint);
                Base::Vector3d vec = end - start;

                ovp().updateIfUnset(OVP::P3, vec.Length());

                double range = (endPoint - startPoint).Angle();
                ovp().updateIfUnset(OVP::P4, Base::toDegrees(range), Base::Unit::Angle);
                if (auto ovpAngle = ovp().getValue(OVP::P4); ovpAngle
                    && ovp().param(OVP::P4)->hasFinishedEditing
                    && vec.Length() > Precision::Confusion()) {
                    double ovpRange = Base::toRadians(*ovpAngle);
                    if (fabs(range - ovpRange) > Precision::Confusion()) {
                        ovp().update(OVP::P4, Base::toDegrees(range), Base::Unit::Angle);
                    }
                }

                ovp().param(OVP::P3)->setPoints(start, end);
                ovp().param(OVP::P4)->setPoints(start, Base::Vector3d());
                ovp().param(OVP::P4)->setLabelRange(range);
            }
            else {
                // TwoPoints mode
                ovp().updateIfUnset(OVP::P3, onSketchPos.x);
                ovp().updateIfUnset(OVP::P4, onSketchPos.y);

                bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
                ovp().param(OVP::P3)->setLabelAutoDistanceReverse(!sameSign);
                ovp().param(OVP::P4)->setLabelAutoDistanceReverse(sameSign);
                ovp().param(OVP::P3)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
                ovp().param(OVP::P4)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
            }

            // Phase 1 → End
            if (ovp().param(OVP::P3)->hasFinishedEditing && ovp().param(OVP::P4)->hasFinishedEditing) {
                setNextPhase(2);
            }
        } break;
        default:
            break;
    }
}

// --- OVP constraints ---

void DrawSketchHandlerLine::addOVPConstraints()
{
    App::DocumentObject* obj = sketchgui->getObject();

    int firstCurve = getHighestCurveIndex();

    auto x0 = ovp().getValue(OVP::X0);
    auto y0 = ovp().getValue(OVP::Y0);
    auto p3 = ovp().getValue(OVP::P3);
    auto p4 = ovp().getValue(OVP::P4);

    using namespace Sketcher;

    auto constraintToOrigin = [&]() {
        ConstraintToAttachment(GeoElementId(firstCurve, PointPos::start), GeoElementId::RtPnt, *x0, obj);
    };

    auto constraintx0 = [&]() {
        ConstraintToAttachment(GeoElementId(firstCurve, PointPos::start), GeoElementId::VAxis, *x0, obj);
    };

    auto constrainty0 = [&]() {
        ConstraintToAttachment(GeoElementId(firstCurve, PointPos::start), GeoElementId::HAxis, *y0, obj);
    };

    auto constraintp3DistanceX = [&]() {
        if (fabs(*p3) < Precision::Confusion()) {
            Gui::cmdAppObjectArgs(obj, "addConstraint(Sketcher.Constraint('Vertical',%d)) ", firstCurve);
        }
        else {
            bool reverse = (endPoint.x - startPoint.x) < 0;
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('DistanceX',%d,%d,%d,%d,%f)) ",
                firstCurve,
                reverse ? 2 : 1,
                firstCurve,
                reverse ? 1 : 2,
                fabs(*p3)
            );
        }
    };

    auto constraintp3length = [&]() {
        Gui::cmdAppObjectArgs(
            obj,
            "addConstraint(Sketcher.Constraint('Distance',%d,%f)) ",
            firstCurve,
            fabs(*p3)
        );
    };

    auto constraintp3x = [&]() {
        ConstraintToAttachment(GeoElementId(firstCurve, PointPos::end), GeoElementId::VAxis, *p3, obj);
    };

    auto constraintp4DistanceY = [&]() {
        if (fabs(*p4) < Precision::Confusion()) {
            Gui::cmdAppObjectArgs(obj, "addConstraint(Sketcher.Constraint('Horizontal',%d)) ", firstCurve);
        }
        else {
            bool reverse = (endPoint.y - startPoint.y) < 0;
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('DistanceY',%d,%d,%d,%d,%f)) ",
                firstCurve,
                reverse ? 2 : 1,
                firstCurve,
                reverse ? 1 : 2,
                fabs(*p4)
            );
        }
    };

    auto constraintp4angle = [&]() {
        ConstraintLineByAngle(firstCurve, Base::toRadians(*p4), obj);
    };

    auto constraintp4y = [&]() {
        ConstraintToAttachment(GeoElementId(firstCurve, PointPos::end), GeoElementId::HAxis, *p4, obj);
    };

    if (AutoConstraints.empty()) {  // No valid diagnosis. Every constraint can be added.

        if (x0 && y0 && *x0 == 0. && *y0 == 0.) {
            constraintToOrigin();
        }
        else {
            if (x0) {
                constraintx0();
            }

            if (y0) {
                constrainty0();
            }
        }

        if (mode() == Mode::WidthHeight) {
            if (p3) {
                constraintp3DistanceX();
            }

            if (p4) {
                constraintp4DistanceY();
            }
        }
        else if (mode() == Mode::LengthAngle) {
            if (p3) {
                constraintp3length();
            }

            if (p4) {
                constraintp4angle();
            }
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
    else {  // Valid diagnosis. Must check which constraints may be added.
        auto startpointinfo = getPointInfo(GeoElementId(firstCurve, PointPos::start));

        if (x0 && startpointinfo.isXDoF()) {
            constraintx0();

            diagnoseWithAutoConstraints();

            startpointinfo = getPointInfo(GeoElementId(firstCurve, PointPos::start));
        }

        if (y0 && startpointinfo.isYDoF()) {
            constrainty0();

            diagnoseWithAutoConstraints();

            startpointinfo = getPointInfo(GeoElementId(firstCurve, PointPos::start));
        }

        auto endpointinfo = getPointInfo(GeoElementId(firstCurve, PointPos::end));

        if (mode() == Mode::WidthHeight) {
            int DoFs = startpointinfo.getDoFs();
            DoFs += endpointinfo.getDoFs();

            if (p3 && DoFs > 0) {
                constraintp3DistanceX();
                DoFs--;
            }

            if (p4 && DoFs > 0) {
                constraintp4DistanceY();
            }
        }
        else if (mode() == Mode::LengthAngle) {
            int DoFs = startpointinfo.getDoFs();
            DoFs += endpointinfo.getDoFs();

            if (p3 && DoFs > 0) {
                constraintp3length();
                DoFs--;
            }

            if (p4 && DoFs > 0) {
                constraintp4angle();
            }
        }
        else {
            if (p3 && endpointinfo.isXDoF()) {
                constraintp3x();

                diagnoseWithAutoConstraints();

                startpointinfo = getPointInfo(GeoElementId(firstCurve, PointPos::start));
                endpointinfo = getPointInfo(GeoElementId(firstCurve, PointPos::end));
            }

            if (p4 && endpointinfo.isYDoF()) {
                constraintp4y();
            }
        }
    }
}

// --- Phase gating ---

bool DrawSketchHandlerLine::canGoToNextPhase()
{
    if (phase() == 1 && length < Precision::Confusion()) {
        return false;
    }
    return true;
}

// --- Angle snapping ---

void DrawSketchHandlerLine::angleSnappingControl()
{
    if (phase() == 1) {
        setAngleSnapping(true, startPoint);
    }
    else {
        setAngleSnapping(false);
    }
}

// --- Reset ---

void DrawSketchHandlerLine::onReset()
{
    lengthSign = 0;
    widthSign = 0;
    capturedDirection = Base::Vector2d(0.0, 0.0);
}

// --- Line-extension auto-constraint ---

bool DrawSketchHandlerLine::getStartPointOfCurrentSegment(Base::Vector2d& point) const
{
    if (phase() == 1) {
        point = startPoint;
        return true;
    }
    return false;
}

// --- Shape creation ---

void DrawSketchHandlerLine::createShape(bool onlyeditoutline)
{
    Q_UNUSED(onlyeditoutline);
    ShapeGeometry.clear();

    Base::Vector2d vecL = endPoint - startPoint;
    length = vecL.Length();
    if (length > Precision::Confusion()) {
        addLineToShapeGeometry(toVector3d(startPoint), toVector3d(endPoint), isConstructionMode());
    }
}
