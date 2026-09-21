// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <Gui/CommandT.h>
#include <Gui/Notifications.h>

#include "DrawSketchHandlerPoint.h"
#include "Utils.h"

using namespace SketcherGui;

namespace
{
using Gui::SoDatumLabel;
using Function = Gui::EditableDatumLabel::Function;

enum OVP
{
    X,
    Y
};

const ToolSchema pointSchema {
    .name = "DSH_Point",
    .widgetText = {},
    .icon = {},
    .cursorSVG = "Sketcher_Pointer_Create_Point",
    .widgetVisibility = ToolSchema::WidgetVisibility::Never,
    .continuousMode = true,
    .includeConstructionMethodCombobox = false,
    .modes = {{
        .name = "Default",
        .autoConstraintSlots = 1,
        .cursorSVG = {},
        .icon = {},
        .phases = {{
            {SoDatumLabel::DISTANCEX, Function::Positioning},
            {SoDatumLabel::DISTANCEY, Function::Positioning},
        }},
        .widgetParams = {},
        .widgetCheckboxes = {},
        .widgetComboboxes = {},
    }},
};
}  // namespace

const ToolSchema& DrawSketchHandlerPoint::getSchema() const
{
    return pointSchema;
}

Gui::HintTable<SketchToolHandler::HintState> DrawSketchHandlerPoint::getToolHintSchema() const
{
    using enum Gui::InputHint::UserInput;
    return {
        {.state = {0, 0},
         .hints = {
             {tr("%1 place a point", "Sketcher Point: hint"), {MouseLeft}},
         }},
    };
}

void DrawSketchHandlerPoint::updateDataAndDrawToPosition(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            seekAndRenderAutoConstraint(sugConstraints[0], onSketchPos, Base::Vector2d(0.f, 0.f));

            Base::Vector2d snapPoint;
            editPoint = getLineExtensionAutoConstraintSnapPoint(snapPoint) ? snapPoint : onSketchPos;

            drawPositionAtCursorChecked(editPoint);
        } break;
        default:
            break;
    }
}

void DrawSketchHandlerPoint::executeCommands()
{
    try {
        openCommand(QT_TRANSLATE_NOOP("Command", "Add sketch point"));
        Gui::cmdAppObjectArgs(
            sketchgui->getObject(),
            "addGeometry(Part.Point(App.Vector(%f,%f,0)), %s)",
            editPoint.x,
            editPoint.y,
            isConstructionMode() ? "True" : "False"
        );

        commitCommand();
    }
    catch (const Base::Exception&) {
        Gui::NotifyError(
            sketchgui,
            QT_TRANSLATE_NOOP("Notifications", "Error"),
            QT_TRANSLATE_NOOP("Notifications", "Failed to add point")
        );

        abortCommand();
    }
}

void DrawSketchHandlerPoint::createAutoConstraints()
{
    if (!sugConstraints[0].empty()) {
        DrawSketchHandler::createAutoConstraints(
            sugConstraints[0],
            getHighestCurveIndex(),
            Sketcher::PointPos::start
        );
        sugConstraints[0].clear();
    }
}

void DrawSketchHandlerPoint::enforceOVP(Base::Vector2d& onSketchPos)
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
        default:
            break;
    }
}

void DrawSketchHandlerPoint::adaptOVP(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            ovp().updateIfUnset(OVP::X, onSketchPos.x);
            ovp().updateIfUnset(OVP::Y, onSketchPos.y);

            bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
            ovp().param(OVP::X)->setLabelAutoDistanceReverse(!sameSign);
            ovp().param(OVP::Y)->setLabelAutoDistanceReverse(sameSign);
            ovp().param(OVP::X)->setPoints(
                Base::Vector3d(0., 0., 0.),
                Base::Vector3d(onSketchPos.x, onSketchPos.y, 0.)
            );
            ovp().param(OVP::Y)->setPoints(
                Base::Vector3d(0., 0., 0.),
                Base::Vector3d(onSketchPos.x, onSketchPos.y, 0.)
            );

            // Advance to End phase when both OVPs have finished editing
            if (ovp().param(OVP::X)->hasFinishedEditing && ovp().param(OVP::Y)->hasFinishedEditing) {
                setNextPhase(1);
            }
        } break;
        default:
            break;
    }
}

void DrawSketchHandlerPoint::adaptDrawingToOVPChange(int labelindex, double value)
{
    switch (labelindex) {
        case OVP::X:
            editPoint.x = value;
            break;
        case OVP::Y:
            editPoint.y = value;
            break;
    }
    ovp().param(OVP::X)->setPoints(
        Base::Vector3d(0., 0., 0.),
        Base::Vector3d(editPoint.x, editPoint.y, 0.)
    );
    ovp().param(OVP::Y)->setPoints(
        Base::Vector3d(0., 0., 0.),
        Base::Vector3d(editPoint.x, editPoint.y, 0.)
    );
}

void DrawSketchHandlerPoint::addOVPConstraints()
{
    int firstCurve = getHighestCurveIndex();

    auto x0 = ovp().getValue(OVP::X);
    auto y0 = ovp().getValue(OVP::Y);

    using namespace Sketcher;

    if (x0 && y0 && *x0 == 0. && *y0 == 0.) {
        ConstraintToAttachment(
            GeoElementId(firstCurve, PointPos::start),
            GeoElementId::RtPnt,
            *x0,
            sketchgui->getObject()
        );
    }
    else {
        if (x0) {
            ConstraintToAttachment(
                GeoElementId(firstCurve, PointPos::start),
                GeoElementId::VAxis,
                *x0,
                sketchgui->getObject()
            );
        }

        if (y0) {
            ConstraintToAttachment(
                GeoElementId(firstCurve, PointPos::start),
                GeoElementId::HAxis,
                *y0,
                sketchgui->getObject()
            );
        }
    }
}
