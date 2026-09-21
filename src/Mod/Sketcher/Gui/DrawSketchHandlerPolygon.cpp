// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <cmath>

#include <Gui/BitmapFactory.h>
#include <Gui/Command.h>
#include <Gui/CommandT.h>
#include <Gui/Notifications.h>

#include "DrawSketchHandlerPolygon.h"
#include "SketcherToolDefaultWidget.h"
#include "Utils.h"

using namespace SketcherGui;

namespace
{
using Gui::SoDatumLabel;
using Function = Gui::EditableDatumLabel::Function;

enum OVP
{
    X,
    Y,
    Radius,
    Angle
};

// clang-format off
#define CTX "DSH_Polygon"

const ToolSchema polygonSchema {
    .name = CTX,
    .widgetText = QT_TRANSLATE_NOOP(CTX, "Polygon Parameters"),
    .icon = "Sketcher_CreateRegularPolygon",
    .cursorSVG = "Sketcher_Pointer_Regular_Polygon",
    .widgetVisibility = ToolSchema::WidgetVisibility::Always,
    .continuousMode = true,
    .includeConstructionMethodCombobox = false,
    .modes = {
        {   // Mode 0: Default
            .name = "Default",
            .autoConstraintSlots = 2,
            .cursorSVG = {},
            .icon = {},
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
            .widgetParams = {
                {
                    .label = QT_TRANSLATE_NOOP(CTX, "Sides"),
                    .unit = Base::Unit::One,
                    .def = 6, .min = 3, .max = 9999, .decimals = 0,
                },
            },
            .widgetCheckboxes = {},
            .widgetComboboxes = {},
        },
    },
};

#undef CTX
// clang-format on
}  // namespace

// --- Construction ---

DrawSketchHandlerPolygon::DrawSketchHandlerPolygon(int corners)
    : numberOfCorners(corners)
{}

// --- Schema ---

const ToolSchema& DrawSketchHandlerPolygon::getSchema() const
{
    return polygonSchema;
}

// --- Input hints ---

Gui::HintTable<SketchToolHandler::HintState> DrawSketchHandlerPolygon::getToolHintSchema() const
{
    using enum Gui::InputHint::UserInput;

    return {
        {.state = {0, 0},
         .hints =
             {
                 {tr("%1 pick polygon center"), {MouseLeft}},
                 {tr("%1/%2 increase/decrease number of sides"), {KeyU, KeyJ}},
             }},
        {.state = {0, 1},
         .hints =
             {
                 {tr("%1 pick rotation and size"), {MouseMove}},
                 {tr("%1 confirm"), {MouseLeft}},
                 {tr("%1/%2 increase/decrease number of sides"), {KeyU, KeyJ}},
             }},
    };
}

// --- Drawing / data update ---

void DrawSketchHandlerPolygon::updateDataAndDrawToPosition(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            drawPositionAtCursorChecked(onSketchPos);

            centerPoint = onSketchPos;

            seekAndRenderAutoConstraint(sugConstraints[0], onSketchPos, Base::Vector2d(0.f, 0.f));
        } break;
        case 1: {
            drawDirectionAtCursorChecked(onSketchPos, centerPoint);

            firstCorner = onSketchPos;

            CreateAndDrawShapeGeometry();

            seekAndRenderAutoConstraint(sugConstraints[1], onSketchPos, Base::Vector2d(0.f, 0.f));
        } break;
        default:
            break;
    }
}

// --- Command execution ---

void DrawSketchHandlerPolygon::executeCommands()
{
    unsetCursor();
    resetPositionText();
    openCommand(QT_TRANSLATE_NOOP("Command", "Add polygon"));

    try {
        Gui::Command::doCommand(
            Gui::Command::Doc,
            "import ProfileLib.RegularPolygon\n"
            "ProfileLib.RegularPolygon.makeRegularPolygon(%s,%i,App.Vector("
            "%f,%f,0),App.Vector(%f,%f,0),%s)",
            Gui::Command::getObjectCmd(sketchgui->getObject()).c_str(),
            numberOfCorners,
            centerPoint.x,
            centerPoint.y,
            firstCorner.x,
            firstCorner.y,
            constructionModeAsBooleanText()
        );

        commitCommand();

        tryAutoRecomputeIfNotSolve(sketchgui->getObject<Sketcher::SketchObject>());
    }
    catch (const Base::Exception&) {
        Gui::NotifyError(
            sketchgui,
            QT_TRANSLATE_NOOP("Notifications", "Error"),
            QT_TRANSLATE_NOOP("Notifications", "Failed to add polygon")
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

void DrawSketchHandlerPolygon::createAutoConstraints()
{
    auto* obj = sketchgui->getObject<Sketcher::SketchObject>();
    for (int geoId = getHighestCurveIndex(); geoId >= 0; geoId--) {
        const Part::Geometry* geo = obj->getGeometry(geoId);
        if (geo->is<Part::GeomCircle>()) {
            int circlegeoid = geoId;
            int lastsidegeoid = geoId - 1;

            // add auto constraints at the center of the polygon
            if (sugConstraints[0].size() > 0) {
                generateAutoConstraintsOnElement(sugConstraints[0], circlegeoid, Sketcher::PointPos::mid);
            }

            // add auto constraints to the last side of the polygon
            if (sugConstraints[1].size() > 0) {
                generateAutoConstraintsOnElement(
                    sugConstraints[1],
                    lastsidegeoid,
                    Sketcher::PointPos::end
                );
            }
            break;
        }
    }

    removeRedundantAutoConstraints();

    createGeneratedAutoConstraints(true);

    sugConstraints[0].clear();
    sugConstraints[1].clear();
}

// --- OVP enforcement ---

void DrawSketchHandlerPolygon::enforceOVP(Base::Vector2d& onSketchPos)
{
    switch (phase()) {
        case 0: {
            if (auto v = ovp().getValue(OVP::X)) {
                onSketchPos.x = *v;
            }

            if (auto v = ovp().getValue(OVP::Y)) {
                onSketchPos.y = *v;
            }
        } break;
        case 1: {
            Base::Vector2d dir = onSketchPos - centerPoint;
            if (dir.Length() < Precision::Confusion()) {
                dir.x = 1.0;  // if direction null, default to (1,0)
            }
            double length = dir.Length();

            if (auto v = ovp().getValue(OVP::Radius)) {
                length = *v;
                if (length < Precision::Confusion() && ovp().param(OVP::Radius)->hasFinishedEditing) {
                    ovp().unsetParam(OVP::Radius);
                    return;
                }

                onSketchPos = centerPoint + length * dir.Normalize();
            }

            if (auto v = ovp().getValue(OVP::Angle)) {
                double angle = Base::toRadians(*v);
                onSketchPos.x = centerPoint.x + cos(angle) * length;
                onSketchPos.y = centerPoint.y + sin(angle) * length;
            }
        } break;
        default:
            break;
    }
}

// --- OVP adaptation ---

void DrawSketchHandlerPolygon::adaptOVP(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            ovp().updateIfUnset(OVP::X, onSketchPos.x);
            ovp().updateIfUnset(OVP::Y, onSketchPos.y);

            bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
            ovp().param(OVP::X)->setLabelAutoDistanceReverse(!sameSign);
            ovp().param(OVP::Y)->setLabelAutoDistanceReverse(sameSign);
            ovp().param(OVP::X)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
            ovp().param(OVP::Y)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));

            if (ovp().param(OVP::X)->hasFinishedEditing && ovp().param(OVP::Y)->hasFinishedEditing) {
                setNextPhase(1);
            }
        } break;
        case 1: {
            Base::Vector3d start = toVector3d(centerPoint);
            Base::Vector3d end = toVector3d(firstCorner);
            Base::Vector3d vec = end - start;

            ovp().updateIfUnset(OVP::Radius, vec.Length());

            double range = (firstCorner - centerPoint).Angle();
            ovp().updateIfUnset(OVP::Angle, Base::toDegrees(range), Base::Unit::Angle);

            ovp().param(OVP::Radius)->setPoints(start, end);
            ovp().param(OVP::Angle)->setPoints(start, Base::Vector3d());
            ovp().param(OVP::Angle)->setLabelRange(range);

            if (ovp().param(OVP::Radius)->hasFinishedEditing
                && ovp().param(OVP::Angle)->hasFinishedEditing) {
                setNextPhase(2);
            }
        } break;
        default:
            break;
    }
}

// --- OVP constraints ---

void DrawSketchHandlerPolygon::addOVPConstraints()
{
    int lastCurve = getHighestCurveIndex();

    auto x0 = ovp().getValue(OVP::X);
    auto y0 = ovp().getValue(OVP::Y);
    auto rad = ovp().getValue(OVP::Radius);
    auto angleDeg = ovp().getValue(OVP::Angle);

    using namespace Sketcher;

    auto constraintx0 = [&]() {
        ConstraintToAttachment(
            GeoElementId(lastCurve, PointPos::mid),
            GeoElementId::VAxis,
            *x0,
            sketchgui->getObject()
        );
    };

    auto constrainty0 = [&]() {
        ConstraintToAttachment(
            GeoElementId(lastCurve, PointPos::mid),
            GeoElementId::HAxis,
            *y0,
            sketchgui->getObject()
        );
    };

    auto constraintradius = [&]() {
        Gui::cmdAppObjectArgs(
            sketchgui->getObject(),
            "addConstraint(Sketcher.Constraint('Radius',%d,%f)) ",
            lastCurve,
            *rad
        );
    };

    auto constraintAngle = [&]() {
        App::DocumentObject* obj = sketchgui->getObject();
        double angle = Base::toRadians(*angleDeg);
        int circleGeoId = lastCurve;
        int lastSideGeoId = lastCurve - 1;

        using std::numbers::pi;
        // for horizontal/vertical angles add according constraint instead of angle constraint
        if (fabs(std::remainder(angle, pi)) < Precision::Confusion()) {
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Horizontal',%d,%d,%d,%d)) ",
                circleGeoId,
                static_cast<int>(PointPos::mid),
                lastSideGeoId,
                static_cast<int>(PointPos::end)
            );
        }
        else if (fabs(std::remainder(angle, pi / 2)) < Precision::Confusion()) {
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Vertical',%d,%d,%d,%d)) ",
                circleGeoId,
                static_cast<int>(PointPos::mid),
                lastSideGeoId,
                static_cast<int>(PointPos::end)
            );
        }
        else {
            Gui::cmdAppObjectArgs(
                obj,
                "addGeometry(Part.LineSegment(App.Vector(%f,%f,0),App.Vector(%f,%f,0)),True)",
                centerPoint.x,
                centerPoint.y,
                firstCorner.x,
                firstCorner.y
            );

            int radialGeoId = getHighestCurveIndex();
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Coincident',%d,%d,%d,%d))",
                radialGeoId,
                static_cast<int>(PointPos::start),
                circleGeoId,
                static_cast<int>(PointPos::mid)
            );
            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Coincident',%d,%d,%d,%d))",
                radialGeoId,
                static_cast<int>(PointPos::end),
                lastSideGeoId,
                static_cast<int>(PointPos::end)
            );

            Gui::cmdAppObjectArgs(
                obj,
                "addConstraint(Sketcher.Constraint('Angle',%d,%f))",
                radialGeoId,
                angle
            );
        }
    };

    // NOTE: if AutoConstraints is empty, we can add constraints directly without any diagnose. No
    // diagnose was run.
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

        if (angleDeg) {
            constraintAngle();
        }
    }
    else {  // There is a valid diagnose.
        auto startpointinfo = getPointInfo(GeoElementId(lastCurve, PointPos::mid));

        if (x0 && startpointinfo.isXDoF()) {
            constraintx0();

            diagnoseWithAutoConstraints();

            startpointinfo = getPointInfo(GeoElementId(lastCurve, PointPos::mid));
        }

        if (y0 && startpointinfo.isYDoF()) {
            constrainty0();

            diagnoseWithAutoConstraints();
        }

        auto edgeinfo = getEdgeInfo(lastCurve);
        auto circle = static_cast<SolverGeometryExtension::Circle&>(edgeinfo);

        if (rad && circle.isRadiusDoF()) {
            constraintradius();
        }

        if (angleDeg) {
            constraintAngle();
        }
    }
}

// --- Widget parameter change ---

void DrawSketchHandlerPolygon::adaptDrawingToWidgetParamChange(int parameterindex, double value)
{
    switch (parameterindex) {
        case 0:
            numberOfCorners = std::max(3, static_cast<int>(value));
            break;
    }
}

// --- Phase gating ---

bool DrawSketchHandlerPolygon::canGoToNextPhase()
{
    if (phase() == 1 && radius < Precision::Confusion()) {
        return false;
    }
    return true;
}

// --- Shape creation ---

void DrawSketchHandlerPolygon::createShape(bool onlyeditoutline)
{
    Q_UNUSED(onlyeditoutline)

    ShapeGeometry.clear();

    Base::Vector2d dV = firstCorner - centerPoint;
    radius = dV.Length();

    if (radius < Precision::Confusion()) {
        return;
    }

    double angleOfSeparation = 2.0 * std::numbers::pi / static_cast<double>(numberOfCorners);  // NOLINT
    double cos_v = cos(angleOfSeparation);
    double sin_v = sin(angleOfSeparation);

    double rx = dV.x;
    double ry = dV.y;

    Base::Vector2d prevCorner = firstCorner;

    for (int i = 1; i <= static_cast<int>(numberOfCorners); i++) {
        const double old_rx = rx;
        rx = cos_v * rx - sin_v * ry;
        ry = cos_v * ry + sin_v * old_rx;
        Base::Vector2d newCorner = Base::Vector2d(centerPoint.x + rx, centerPoint.y + ry);
        addLineToShapeGeometry(toVector3d(prevCorner), toVector3d(newCorner), isConstructionMode());
        prevCorner = newCorner;
    }
}

// --- Configure widget ---

void DrawSketchHandlerPolygon::configureWidget()
{
    auto* widget = static_cast<SketcherToolDefaultWidget*>(toolwidget);
    if (!widget) {
        return;
    }

    // Override initial value from constructor arg (schema default is 6).
    // Decimals are re-applied by ToolEngine after configureWidget() returns.
    widget->setParameter(0, numberOfCorners);
}

// --- Angle snapping ---

void DrawSketchHandlerPolygon::angleSnappingControl()
{
    if (phase() == 1) {
        setAngleSnapping(true, centerPoint);
    }
    else {
        setAngleSnapping(false);
    }
}

// --- Key shortcuts ---

void DrawSketchHandlerPolygon::onToolKeyPressed(bool pressed, int key)
{
    if (pressed || isEndPhase()) {
        return;
    }

    auto* widget = static_cast<SketcherToolDefaultWidget*>(toolwidget);
    if (!widget) {
        return;
    }

    if (key == SoKeyboardEvent::U) {
        auto value = widget->getParameter(0);
        widget->setParameterWithoutPassingFocus(0, value + 1);
    }
    else if (key == SoKeyboardEvent::J) {
        auto value = widget->getParameter(0);
        if (value > 3.0) {  // NOLINT
            widget->setParameterWithoutPassingFocus(0, value - 1);
        }
    }
}
