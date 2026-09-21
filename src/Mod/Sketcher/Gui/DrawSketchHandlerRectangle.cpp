// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <cmath>

#include <Gui/BitmapFactory.h>
#include <Gui/CommandT.h>
#include <Gui/Notifications.h>

#include "DrawSketchHandlerRectangle.h"
#include "SketcherToolDefaultWidget.h"
#include "Utils.h"

using namespace SketcherGui;

namespace
{

enum Mode
{
    Diagonal,
    CenterAndCorner,
    ThreePoints,
    CenterAnd3Points
};

// OVP parameter indices per mode group.
// Diagonal / CenterAndCorner: 6 params
// ThreePoints / CenterAnd3Points: 8 params
namespace DiagOVP
{
enum
{
    X0,
    Y0,
    Length,
    Width,
    Radius,
    Thickness
};
}  // namespace DiagOVP

namespace ThreeOVP
{
enum
{
    X0,
    Y0,
    Dist1,
    Angle1,
    Dist2,
    Angle2,
    Radius,
    Thickness
};
}  // namespace ThreeOVP

// Cursor lookup table: mode × checkbox state → SVG name.
struct CursorEntry
{
    Mode mode;
    bool roundCorners;
    bool makeFrame;
    const char* cursorSVG;
};

// clang-format off
const CursorEntry cursorTable[] = {
    {Mode::Diagonal,         false, false, "Sketcher_Pointer_Create_Box"},
    {Mode::Diagonal,         true,  false, "Sketcher_Pointer_Oblong"},
    {Mode::Diagonal,         false, true,  "Sketcher_Pointer_Create_Frame"},
    {Mode::Diagonal,         true,  true,  "Sketcher_Pointer_Oblong_Frame"},

    {Mode::CenterAndCorner,  false, false, "Sketcher_Pointer_Create_Box_Center"},
    {Mode::CenterAndCorner,  true,  false, "Sketcher_Pointer_Oblong_Center"},
    {Mode::CenterAndCorner,  false, true,  "Sketcher_Pointer_Create_Frame_Center"},
    {Mode::CenterAndCorner,  true,  true,  "Sketcher_Pointer_Oblong_Frame_Center"},

    {Mode::ThreePoints,      false, false, "Sketcher_Pointer_Create_Box_3Points"},
    {Mode::ThreePoints,      true,  false, "Sketcher_Pointer_Oblong"},
    {Mode::ThreePoints,      false, true,  "Sketcher_Pointer_Create_Frame"},
    {Mode::ThreePoints,      true,  true,  "Sketcher_Pointer_Oblong_Frame"},

    {Mode::CenterAnd3Points, false, false, "Sketcher_Pointer_Create_Box_3Points_Center"},
    {Mode::CenterAnd3Points, true,  false, "Sketcher_Pointer_Oblong"},
    {Mode::CenterAnd3Points, false, true,  "Sketcher_Pointer_Create_Frame"},
    {Mode::CenterAnd3Points, true,  true,  "Sketcher_Pointer_Oblong_Frame"},
};
// clang-format on

using SoDatumLabel = Gui::SoDatumLabel;
using Function = Gui::EditableDatumLabel::Function;

// clang-format off
#define CTX "DSH_Rectangle"

const ToolSchema rectangleSchema {
    .name = CTX,
    .widgetText = QT_TRANSLATE_NOOP(CTX, "Rectangle Parameters"),
    .icon = "Sketcher_CreateRectangle",
    .cursorSVG = {},
    .widgetVisibility = ToolSchema::WidgetVisibility::Always,
    .continuousMode = true,
    .includeConstructionMethodCombobox = true,
    .modes = {
        {   // Mode 0: Diagonal
            .name = QT_TRANSLATE_NOOP(CTX, "Corner, width, height"),
            .autoConstraintSlots = 3,
            .cursorSVG = {},
            .icon = "Sketcher_CreateRectangle",
            .phases = {
                {{SoDatumLabel::DISTANCEX, Function::Positioning},
                 {SoDatumLabel::DISTANCEY, Function::Positioning}},
                {{SoDatumLabel::DISTANCEX, Function::Dimensioning},
                 {SoDatumLabel::DISTANCEY, Function::Dimensioning}},
                {{SoDatumLabel::RADIUS, Function::Dimensioning}},
                {{SoDatumLabel::DISTANCE, Function::Dimensioning}},
            },
            .widgetParams = {},
            .widgetCheckboxes = {
                {QT_TRANSLATE_NOOP(CTX, "Rounded corners (U)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Create a rectangle with rounded corners."), {},
                 "Sketcher_CreateOblong"},
                {QT_TRANSLATE_NOOP(CTX, "Frame (J)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Create two rectangles with a constant offset."), {},
                 "Sketcher_CreateFrame"},
            },
            .widgetComboboxes = {},
        },
        {   // Mode 1: CenterAndCorner
            .name = QT_TRANSLATE_NOOP(CTX, "Center, width, height"),
            .autoConstraintSlots = 3,
            .cursorSVG = {},
            .icon = "Sketcher_CreateRectangle_Center",
            .phases = {
                {{SoDatumLabel::DISTANCEX, Function::Positioning},
                 {SoDatumLabel::DISTANCEY, Function::Positioning}},
                {{SoDatumLabel::DISTANCEX, Function::Dimensioning},
                 {SoDatumLabel::DISTANCEY, Function::Dimensioning}},
                {{SoDatumLabel::RADIUS, Function::Dimensioning}},
                {{SoDatumLabel::DISTANCE, Function::Dimensioning}},
            },
            .widgetParams = {},
            .widgetCheckboxes = {
                {QT_TRANSLATE_NOOP(CTX, "Rounded corners (U)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Create a rectangle with rounded corners."), {},
                 "Sketcher_CreateOblong"},
                {QT_TRANSLATE_NOOP(CTX, "Frame (J)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Create two rectangles with a constant offset."), {},
                 "Sketcher_CreateFrame"},
            },
            .widgetComboboxes = {},
        },
        {   // Mode 2: ThreePoints
            .name = QT_TRANSLATE_NOOP(CTX, "3 corners"),
            .autoConstraintSlots = 3,
            .cursorSVG = {},
            .icon = "Sketcher_CreateRectangle3Points",
            .phases = {
                {{SoDatumLabel::DISTANCEX, Function::Positioning},
                 {SoDatumLabel::DISTANCEY, Function::Positioning}},
                {{SoDatumLabel::DISTANCE, Function::Dimensioning},
                 {SoDatumLabel::ANGLE, Function::Dimensioning}},
                {{SoDatumLabel::DISTANCE, Function::Dimensioning},
                 {SoDatumLabel::ANGLE, Function::Dimensioning}},
                {{SoDatumLabel::RADIUS, Function::Dimensioning}},
                {{SoDatumLabel::DISTANCE, Function::Dimensioning}},
            },
            .widgetParams = {},
            .widgetCheckboxes = {
                {QT_TRANSLATE_NOOP(CTX, "Rounded corners (U)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Create a rectangle with rounded corners."), {},
                 "Sketcher_CreateOblong"},
                {QT_TRANSLATE_NOOP(CTX, "Frame (J)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Create two rectangles with a constant offset."), {},
                 "Sketcher_CreateFrame"},
            },
            .widgetComboboxes = {},
        },
        {   // Mode 3: CenterAnd3Points
            .name = QT_TRANSLATE_NOOP(CTX, "Center, 2 corners"),
            .autoConstraintSlots = 3,
            .cursorSVG = {},
            .icon = "Sketcher_CreateRectangle3Points_Center",
            .phases = {
                {{SoDatumLabel::DISTANCEX, Function::Positioning},
                 {SoDatumLabel::DISTANCEY, Function::Positioning}},
                {{SoDatumLabel::DISTANCEX, Function::Positioning},
                 {SoDatumLabel::DISTANCEY, Function::Positioning}},
                {{SoDatumLabel::DISTANCE, Function::Dimensioning},
                 {SoDatumLabel::ANGLE, Function::Dimensioning}},
                {{SoDatumLabel::RADIUS, Function::Dimensioning}},
                {{SoDatumLabel::DISTANCE, Function::Dimensioning}},
            },
            .widgetParams = {},
            .widgetCheckboxes = {
                {QT_TRANSLATE_NOOP(CTX, "Rounded corners (U)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Create a rectangle with rounded corners."), {},
                 "Sketcher_CreateOblong"},
                {QT_TRANSLATE_NOOP(CTX, "Frame (J)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Create two rectangles with a constant offset."), {},
                 "Sketcher_CreateFrame"},
            },
            .widgetComboboxes = {},
        },
    },
};

#undef CTX
// clang-format on

}  // namespace

// --- Constructor ---

DrawSketchHandlerRectangle::DrawSketchHandlerRectangle(int initialMode, bool roundcorners, bool frame)
    : SketchToolHandler(initialMode)
    , roundCorners(roundcorners)
    , makeFrame(frame)
{}

// --- Schema ---

const ToolSchema& DrawSketchHandlerRectangle::getSchema() const
{
    return rectangleSchema;
}

// --- Hint Table ---

Gui::HintTable<SketchToolHandler::HintState> DrawSketchHandlerRectangle::getToolHintSchema() const
{
    using enum Gui::InputHint::UserInput;

    const Gui::InputHint switchHint {tr("%1 switch mode"), {KeyM}};
    const Gui::InputHint roundedCornersHint {tr("%1 toggle rounded corners"), {KeyU}};
    const Gui::InputHint frameHint {tr("%1 toggle frame"), {KeyJ}};

    return {
        // Diagonal
        {.state = {Mode::Diagonal, 0},
         .hints
         = {{tr("%1 pick first corner"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::Diagonal, 1},
         .hints
         = {{tr("%1 pick opposite corner"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::Diagonal, 2},
         .hints
         = {{tr("%1 set corner radius"), {MouseMove}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::Diagonal, 3},
         .hints
         = {{tr("%1 set frame thickness"), {MouseMove}}, switchHint, roundedCornersHint, frameHint}},

        // CenterAndCorner
        {.state = {Mode::CenterAndCorner, 0},
         .hints = {{tr("%1 pick center"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::CenterAndCorner, 1},
         .hints = {{tr("%1 pick corner"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::CenterAndCorner, 2},
         .hints
         = {{tr("%1 set corner radius"), {MouseMove}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::CenterAndCorner, 3},
         .hints
         = {{tr("%1 set frame thickness"), {MouseMove}}, switchHint, roundedCornersHint, frameHint}},

        // ThreePoints
        {.state = {Mode::ThreePoints, 0},
         .hints
         = {{tr("%1 pick first corner"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::ThreePoints, 1},
         .hints
         = {{tr("%1 pick second corner"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::ThreePoints, 2},
         .hints
         = {{tr("%1 pick third corner"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::ThreePoints, 3},
         .hints
         = {{tr("%1 set corner radius"), {MouseMove}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::ThreePoints, 4},
         .hints
         = {{tr("%1 set frame thickness"), {MouseMove}}, switchHint, roundedCornersHint, frameHint}},

        // CenterAnd3Points
        {.state = {Mode::CenterAnd3Points, 0},
         .hints = {{tr("%1 pick center"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::CenterAnd3Points, 1},
         .hints
         = {{tr("%1 pick first corner"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::CenterAnd3Points, 2},
         .hints
         = {{tr("%1 pick second corner"), {MouseLeft}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::CenterAnd3Points, 3},
         .hints
         = {{tr("%1 set corner radius"), {MouseMove}}, switchHint, roundedCornersHint, frameHint}},
        {.state = {Mode::CenterAnd3Points, 4},
         .hints
         = {{tr("%1 set frame thickness"), {MouseMove}}, switchHint, roundedCornersHint, frameHint}},
    };
}

// --- Cursor ---

QString DrawSketchHandlerRectangle::getCrosshairCursorSVGName() const
{
    auto m = static_cast<Mode>(mode());
    for (const auto& entry : cursorTable) {
        if (entry.mode == m && entry.roundCorners == roundCorners && entry.makeFrame == makeFrame) {
            return QString::fromUtf8(entry.cursorSVG);
        }
    }
    return QStringLiteral("Sketcher_Pointer_Create_Box");
}

// --- Phase activation (conditional phase progression) ---

bool DrawSketchHandlerRectangle::isPhaseActive(int p) const
{
    // Diagonal/CenterAndCorner: phases are 0=corner1, 1=corner2, 2=radius, 3=thickness
    // ThreePoints/CenterAnd3Points: phases are 0=p1, 1=p2, 2=p3, 3=radius, 4=thickness
    int radiusPhase = (mode() <= Mode::CenterAndCorner) ? 2 : 3;
    int thicknessPhase = radiusPhase + 1;
    if (p == radiusPhase) {
        return roundCorners;
    }
    if (p == thicknessPhase) {
        return makeFrame;
    }
    return true;
}

// --- Key shortcuts ---

void DrawSketchHandlerRectangle::onToolKeyPressed(bool pressed, int key)
{
    if (pressed || isEndPhase()) {
        return;
    }

    auto* widget = static_cast<SketcherToolDefaultWidget*>(toolwidget);
    if (!widget) {
        return;
    }
    if (key == SoKeyboardEvent::U) {
        widget->setCheckboxChecked(0, !widget->getCheckboxChecked(0));
    }
    else if (key == SoKeyboardEvent::J) {
        widget->setCheckboxChecked(1, !widget->getCheckboxChecked(1));
    }
}

// --- Checkbox handling ---

void DrawSketchHandlerRectangle::adaptDrawingToCheckboxChange(int index, bool value)
{
    if (index == 0) {
        roundCorners = value;
    }
    else if (index == 1) {
        makeFrame = value;
    }
    updateCursor();
}

// --- Angle snapping ---

void DrawSketchHandlerRectangle::angleSnappingControl()
{
    switch (phase()) {
        case 1:
            if (mode() == Mode::ThreePoints) {
                setAngleSnapping(true, corner1);
                return;
            }
            if (mode() == Mode::CenterAnd3Points) {
                setAngleSnapping(true, center);
                return;
            }
            break;
        case 2:
            if (mode() == Mode::ThreePoints) {
                setAngleSnapping(true, cornersReversed ? corner4 : corner2);
                return;
            }
            if (mode() == Mode::CenterAnd3Points) {
                setAngleSnapping(true, corner1);
                return;
            }
            break;
    }
    setAngleSnapping(false);
}

// --- Can go to next phase ---

bool DrawSketchHandlerRectangle::canGoToNextPhase()
{
    switch (phase()) {
        case 1:
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner
                || mode() == Mode::ThreePoints) {
                return updateRectangleMetrics();
            }
            break;
        case 2:
            if (mode() == Mode::ThreePoints || mode() == Mode::CenterAnd3Points) {
                return updateRectangleMetrics();
            }
            break;
    }
    return true;
}

// --- onReset ---

void DrawSketchHandlerRectangle::onReset()
{
    thickness = 0.;
    lengthSign = 0;
    widthSign = 0;
}

// --- Configure widget ---

void DrawSketchHandlerRectangle::configureWidget()
{
    auto* widget = static_cast<SketcherToolDefaultWidget*>(toolwidget);
    if (!widget) {
        return;
    }

    // Labels, tooltips, icons, and combobox items are set by ToolEngine from the schema.
    // Override checkbox state with runtime values (constructor args).
    widget->setCheckboxChecked(0, roundCorners);
    widget->setCheckboxChecked(1, makeFrame);
}

// --- updateDataAndDrawToPosition ---

void DrawSketchHandlerRectangle::updateDataAndDrawToPosition(Base::Vector2d onSketchPos)
{
    using std::numbers::pi;

    switch (phase()) {
        case 0: {
            drawPositionAtCursorChecked(onSketchPos);

            if (mode() == Mode::Diagonal || mode() == Mode::ThreePoints) {
                corner1 = onSketchPos;
            }
            else {
                center = onSketchPos;
            }

            seekAndRenderAutoConstraint(sugConstraints[0], onSketchPos, Base::Vector2d(0.f, 0.f));
        } break;
        case 1: {
            if (mode() == Mode::Diagonal) {
                drawDirectionAtCursorChecked(onSketchPos, corner1);

                corner3 = onSketchPos;
                if ((corner3.x - corner1.x) * (corner3.y - corner1.y) > 0) {
                    corner2 = Base::Vector2d(onSketchPos.x, corner1.y);
                    corner4 = Base::Vector2d(corner1.x, onSketchPos.y);
                    cornersReversed = false;
                }
                else {
                    corner4 = Base::Vector2d(onSketchPos.x, corner1.y);
                    corner2 = Base::Vector2d(corner1.x, onSketchPos.y);
                    cornersReversed = true;
                }
                angle123 = pi / 2;
                angle412 = pi / 2;
            }
            else if (mode() == Mode::CenterAndCorner) {
                drawDirectionAtCursorChecked(onSketchPos, center);

                corner1 = center - (onSketchPos - center);
                corner3 = onSketchPos;
                if (Base::sgn(corner3.x - corner1.x) * Base::sgn(corner3.y - corner1.y) > 0) {
                    corner2 = Base::Vector2d(onSketchPos.x, corner1.y);
                    corner4 = Base::Vector2d(corner1.x, onSketchPos.y);
                    cornersReversed = false;
                }
                else {
                    corner4 = Base::Vector2d(onSketchPos.x, corner1.y);
                    corner2 = Base::Vector2d(corner1.x, onSketchPos.y);
                    cornersReversed = true;
                }
                angle123 = pi / 2;
                angle412 = pi / 2;
            }
            else if (mode() == Mode::ThreePoints) {
                drawDirectionAtCursorChecked(onSketchPos, corner1);

                corner2 = onSketchPos;
                Base::Vector2d perpendicular;
                perpendicular.x = -(corner2 - corner1).y;
                perpendicular.y = (corner2 - corner1).x;
                corner3 = corner2 + perpendicular;
                corner4 = corner1 + perpendicular;
                angle123 = pi / 2;
                angle412 = pi / 2;
                corner2Initial = corner2;
                side = getPointSideOfVector(corner3, corner2 - corner1, corner1);
            }
            else {
                drawDirectionAtCursorChecked(onSketchPos, center);

                corner1 = onSketchPos;
                corner3 = center - (onSketchPos - center);
                Base::Vector2d perpendicular;
                perpendicular.x = -(onSketchPos - center).y;
                perpendicular.y = (onSketchPos - center).x;
                corner2 = center + perpendicular;
                corner4 = center - perpendicular;
                angle123 = pi / 2;
                angle412 = pi / 2;
                side = getPointSideOfVector(corner2, corner3 - corner1, corner1);
            }

            if (roundCorners) {
                length = (corner2 - corner1).Length();
                width = (corner4 - corner1).Length();
                radius = std::min(length, width) / 6;  // NOLINT
            }
            else {
                radius = 0.;
            }

            try {
                CreateAndDrawShapeGeometry();
                drawWidthHeightAtCursorChecked(onSketchPos, length, width);
            }
            catch (const Base::ValueError&) {
            }

            seekAndRenderAutoConstraint(sugConstraints[1], onSketchPos, Base::Vector2d(0.0, 0.0));
        } break;
        case 2: {
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
                if (roundCorners) {
                    calculateRadius(onSketchPos);
                    drawDoubleAtCursorChecked(onSketchPos, radius);
                }
                else {
                    calculateThickness(onSketchPos);
                    drawDoubleAtCursorChecked(onSketchPos, thickness);
                }
            }
            else if (mode() == Mode::ThreePoints) {
                corner2 = corner2Initial;
                corner3 = onSketchPos;
                if (side == getPointSideOfVector(corner3, corner2 - corner1, corner1)) {
                    corner4 = corner1 + (corner3 - corner2);
                    cornersReversed = false;
                }
                else {
                    corner4 = corner2;
                    corner2 = corner1 + (corner3 - corner4);
                    cornersReversed = true;
                }
                Base::Vector2d a = corner1 - corner2;
                Base::Vector2d b = corner3 - corner2;
                if (fabs(sqrt(a.x * a.x + a.y * a.y) * sqrt(b.x * b.x + b.y * b.y))
                    > Precision::Confusion()) {
                    angle123 = acos(
                        (a.x * b.x + a.y * b.y)
                        / (sqrt(a.x * a.x + a.y * a.y) * sqrt(b.x * b.x + b.y * b.y))
                    );
                }
                angle412 = pi - angle123;
                if (roundCorners) {
                    radius = std::min(length, width) / 6  // NOLINT
                        * std::min(
                                 sqrt(1 - cos(angle412) * cos(angle412)),
                                 sqrt(1 - cos(angle123) * cos(angle123))
                        );
                }
                else {
                    radius = 0.;
                }

                drawWidthHeightAtCursorChecked(onSketchPos, length, width);
            }
            else {
                corner2 = onSketchPos;
                corner4 = center - (onSketchPos - center);
                cornersReversed = false;
                if (side != getPointSideOfVector(corner2, corner3 - corner1, corner1)) {
                    corner4 = onSketchPos;
                    corner2 = center - (onSketchPos - center);
                    cornersReversed = true;
                }
                Base::Vector2d a = corner4 - corner1;
                Base::Vector2d b = corner2 - corner1;
                if (fabs(sqrt(a.x * a.x + a.y * a.y) * sqrt(b.x * b.x + b.y * b.y))
                    > Precision::Confusion()) {
                    angle412 = acos(
                        (a.x * b.x + a.y * b.y)
                        / (sqrt(a.x * a.x + a.y * a.y) * sqrt(b.x * b.x + b.y * b.y))
                    );
                }
                angle123 = pi - angle412;
                if (roundCorners) {
                    radius = std::min(length, width) / 6  // NOLINT
                        * std::min(
                                 sqrt(1 - cos(angle412) * cos(angle412)),
                                 sqrt(1 - cos(angle123) * cos(angle123))
                        );
                }
                else {
                    radius = 0.;
                }

                drawWidthHeightAtCursorChecked(onSketchPos, length, width);
            }

            try {
                CreateAndDrawShapeGeometry();
            }
            catch (const Base::ValueError&) {
            }

            if (mode() == Mode::ThreePoints || mode() == Mode::CenterAnd3Points) {
                seekAndRenderAutoConstraint(sugConstraints[2], onSketchPos, Base::Vector2d(0.0, 0.0));
            }
        } break;
        case 3: {
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
                // Only reachable if roundCorners was true (radius phase done), now thickness phase
                calculateThickness(onSketchPos);
                drawDoubleAtCursorChecked(onSketchPos, thickness);
            }
            else {
                // ThreePoints/CenterAnd3Points: radius phase
                if (roundCorners) {
                    calculateRadius(onSketchPos);
                    drawDoubleAtCursorChecked(onSketchPos, radius);
                }
                else {
                    calculateThickness(onSketchPos);
                    drawDoubleAtCursorChecked(onSketchPos, thickness);
                }
            }

            CreateAndDrawShapeGeometry();
        } break;
        case 4: {
            // ThreePoints/CenterAnd3Points: thickness phase
            calculateThickness(onSketchPos);
            drawDoubleAtCursorChecked(onSketchPos, thickness);

            CreateAndDrawShapeGeometry();
        } break;
        default:
            break;
    }
}

// --- enforceOVP ---

void DrawSketchHandlerRectangle::enforceOVP(Base::Vector2d& onSketchPos)
{
    switch (phase()) {
        case 0: {
            if (auto v = ovp().getValue(0)) {
                onSketchPos.x = *v;
            }
            if (auto v = ovp().getValue(1)) {
                onSketchPos.y = *v;
            }
        } break;
        case 1: {
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
                if (auto v = ovp().getValue(DiagOVP::Length)) {
                    double len = *v;
                    if (fabs(len) < Precision::Confusion()
                        && ovp().param(DiagOVP::Length)->hasFinishedEditing) {
                        ovp().unsetParam(DiagOVP::Length);
                        lengthSign = 0;
                        return;
                    }

                    if (mode() == Mode::Diagonal) {
                        if (lengthSign == 0) {
                            lengthSign = (onSketchPos.x - corner1.x) >= 0 ? 1 : -1;
                        }
                        onSketchPos.x = corner1.x + lengthSign * len;
                    }
                    else {
                        onSketchPos.x = center.x + len / 2;
                    }
                }
                if (auto v = ovp().getValue(DiagOVP::Width)) {
                    double w = *v;
                    if (fabs(w) < Precision::Confusion()
                        && ovp().param(DiagOVP::Width)->hasFinishedEditing) {
                        ovp().unsetParam(DiagOVP::Width);
                        widthSign = 0;
                        return;
                    }

                    if (mode() == Mode::Diagonal) {
                        if (widthSign == 0) {
                            widthSign = (onSketchPos.y - corner1.y) >= 0 ? 1 : -1;
                        }
                        onSketchPos.y = corner1.y + widthSign * w;
                    }
                    else {
                        onSketchPos.y = center.y + w / 2;
                    }
                }
            }
            else if (mode() == Mode::ThreePoints) {
                Base::Vector2d dir = onSketchPos - corner1;
                if (dir.Length() < Precision::Confusion()) {
                    dir.x = 1.0;
                }
                double len = dir.Length();

                if (auto v = ovp().getValue(ThreeOVP::Dist1)) {
                    len = *v;
                    if (len < Precision::Confusion()
                        && ovp().param(ThreeOVP::Dist1)->hasFinishedEditing) {
                        ovp().unsetParam(ThreeOVP::Dist1);
                        return;
                    }
                    onSketchPos = corner1 + len * dir.Normalize();
                }

                if (auto v = ovp().getValue(ThreeOVP::Angle1)) {
                    double a = Base::toRadians(*v);
                    onSketchPos.x = corner1.x + cos(a) * len;
                    onSketchPos.y = corner1.y + sin(a) * len;
                }
            }
            else {
                // CenterAnd3Points - phase 1 is picking corner1
                if (auto v = ovp().getValue(2)) {
                    onSketchPos.x = *v;
                }
                if (auto v = ovp().getValue(3)) {
                    onSketchPos.y = *v;
                }
                if (ovp().param(2)->hasFinishedEditing && ovp().param(3)->hasFinishedEditing
                    && (onSketchPos - center).Length() < Precision::Confusion()) {
                    ovp().unsetParam(2);
                    ovp().unsetParam(3);
                }
            }
        } break;
        case 2: {
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
                if (roundCorners) {
                    if (auto v = ovp().getValue(DiagOVP::Radius)) {
                        Base::Vector2d vecL = (corner2 - corner1).Normalize();
                        onSketchPos = corner1 + vecL * *v;
                    }
                }
                else {
                    if (auto v = ovp().getValue(DiagOVP::Thickness)) {
                        double t = *v;
                        if (t <= -std::min(width, length) / 2
                            && ovp().param(DiagOVP::Thickness)->hasFinishedEditing) {
                            ovp().unsetParam(DiagOVP::Thickness);
                            return;
                        }
                        Base::Vector2d u = (corner2 - corner1).Normalize();
                        Base::Vector2d v2 = (corner4 - corner1).Normalize();
                        onSketchPos = corner1 - u * t - v2 * t;
                    }
                }
            }
            else if (mode() == Mode::ThreePoints) {
                Base::Vector2d dir = onSketchPos - corner2Initial;
                if (dir.Length() < Precision::Confusion()) {
                    dir.x = 1.0;
                }
                double w = dir.Length();

                if (auto v = ovp().getValue(ThreeOVP::Dist2)) {
                    w = *v;
                    if (w < Precision::Confusion()
                        && ovp().param(ThreeOVP::Dist2)->hasFinishedEditing) {
                        ovp().unsetParam(ThreeOVP::Dist2);
                        return;
                    }
                    onSketchPos = corner2Initial + w * dir.Normalize();
                }
                if (auto v = ovp().getValue(ThreeOVP::Angle2)) {
                    double a = Base::toRadians(*v);
                    if (fmod(a, std::numbers::pi) < Precision::Confusion()
                        && ovp().param(ThreeOVP::Angle2)->hasFinishedEditing) {
                        ovp().unsetParam(ThreeOVP::Angle2);
                        return;
                    }

                    int sign1 = getPointSideOfVector(onSketchPos, corner2Initial - corner1, corner1);
                    int sign = side != sign1 ? 1 : -1;
                    double angle123dir = (corner2Initial - corner1).Angle() + std::numbers::pi
                        + sign * a;
                    onSketchPos.x = corner2Initial.x + cos(angle123dir) * w;
                    onSketchPos.y = corner2Initial.y + sin(angle123dir) * w;
                }
            }
            else {
                // CenterAnd3Points - phase 2 is picking corner2
                Base::Vector2d dir = onSketchPos - corner1;
                if (dir.Length() < Precision::Confusion()) {
                    dir.x = 1.0;
                }
                double w = dir.Length();
                if (auto v = ovp().getValue(ThreeOVP::Dist2)) {
                    w = *v;
                    if (w < Precision::Confusion()
                        && ovp().param(ThreeOVP::Dist2)->hasFinishedEditing) {
                        ovp().unsetParam(ThreeOVP::Dist2);
                        return;
                    }
                    onSketchPos = corner1 + w * dir.Normalize();
                }
                if (auto v = ovp().getValue(ThreeOVP::Angle2)) {
                    double c = Base::toRadians(*v);
                    if (fmod(c, std::numbers::pi) < Precision::Confusion()
                        && ovp().param(ThreeOVP::Angle2)->hasFinishedEditing) {
                        ovp().unsetParam(ThreeOVP::Angle2);
                        return;
                    }

                    double a = asin(w * sin(std::numbers::pi - c) / (corner3 - corner1).Length());
                    int sign1 = getPointSideOfVector(onSketchPos, corner3 - corner1, corner1);
                    int sign = side != sign1 ? 1 : -1;
                    double ang = (center - corner1).Angle() + sign * (c - a);
                    onSketchPos.x = corner1.x + cos(ang) * w;
                    onSketchPos.y = corner1.y + sin(ang) * w;
                }
            }
        } break;
        case 3: {
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
                // Thickness phase for Diagonal/Center (after radius)
                if (auto v = ovp().getValue(DiagOVP::Thickness)) {
                    double t = *v;
                    if (t <= -std::min(width, length) / 2
                        && ovp().param(DiagOVP::Thickness)->hasFinishedEditing) {
                        ovp().unsetParam(DiagOVP::Thickness);
                        return;
                    }
                    Base::Vector2d u = (corner2 - corner1).Normalize();
                    Base::Vector2d v2 = (corner4 - corner1).Normalize();
                    onSketchPos = corner1 - u * t - v2 * t;
                }
            }
            else {
                // Radius phase for ThreePoints/CenterAnd3Points
                if (roundCorners) {
                    if (auto v = ovp().getValue(ThreeOVP::Radius)) {
                        double angleToUse = angle412 / 2;
                        if (mode() == Mode::CenterAnd3Points) {
                            angleToUse = angle123 / 2;
                        }
                        Base::Vector2d vecL = (corner2Initial - corner1).Normalize();
                        double L2 = *v / sqrt(1 - cos(angleToUse) * cos(angleToUse));
                        onSketchPos = corner1 + vecL * L2 * cos(angleToUse);
                    }
                }
                else {
                    // Thickness phase (no rounded corners)
                    if (auto v = ovp().getValue(ThreeOVP::Thickness)) {
                        double t = *v;
                        if (t <= -std::min(width, length) / 2
                            && ovp().param(ThreeOVP::Thickness)->hasFinishedEditing) {
                            ovp().unsetParam(ThreeOVP::Thickness);
                            return;
                        }
                        Base::Vector2d u = (corner2 - corner1).Normalize();
                        Base::Vector2d v2 = (corner4 - corner1).Normalize();
                        Base::Vector2d dir = (u + v2).Normalize();
                        double halfAngle = u.GetAngle(v2) / 2;
                        double sinAngle = fabs(sin(halfAngle));
                        if (sinAngle < Precision::Confusion()) {
                            sinAngle = 1;
                        }
                        double tr = t / sinAngle;
                        onSketchPos = corner1 - dir * tr;
                    }
                }
            }
        } break;
        case 4: {
            // Thickness phase for ThreePoints/CenterAnd3Points (after radius)
            if (auto v = ovp().getValue(ThreeOVP::Thickness)) {
                double t = *v;
                if (t <= -std::min(width, length) / 2
                    && ovp().param(ThreeOVP::Thickness)->hasFinishedEditing) {
                    ovp().unsetParam(ThreeOVP::Thickness);
                    return;
                }
                Base::Vector2d u = (corner2 - corner1).Normalize();
                Base::Vector2d v2 = (corner4 - corner1).Normalize();
                Base::Vector2d dir = (u + v2).Normalize();
                double halfAngle = u.GetAngle(v2) / 2;
                double sinAngle = fabs(sin(halfAngle));
                if (sinAngle < Precision::Confusion()) {
                    sinAngle = 1;
                }
                double tr = t / sinAngle;
                onSketchPos = corner1 - dir * tr;
            }
        } break;
        default:
            break;
    }
}

// --- adaptOVP ---

void DrawSketchHandlerRectangle::adaptOVP(Base::Vector2d onSketchPos)
{
    switch (phase()) {
        case 0: {
            ovp().updateIfUnset(0, onSketchPos.x);
            ovp().updateIfUnset(1, onSketchPos.y);

            bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
            ovp().param(0)->setLabelAutoDistanceReverse(!sameSign);
            ovp().param(1)->setLabelAutoDistanceReverse(sameSign);
            ovp().param(0)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
            ovp().param(1)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));

            if (ovp().param(0)->hasFinishedEditing && ovp().param(1)->hasFinishedEditing) {
                setNextPhase(1);
            }
        } break;
        case 1: {
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
                double lenVal = cornersReversed ? width : length;
                double widVal = cornersReversed ? length : width;
                ovp().updateIfUnset(DiagOVP::Length, lenVal);
                ovp().updateIfUnset(DiagOVP::Width, widVal);

                Base::Vector3d start = toVector3d(corner1);
                Base::Vector3d vec = toVector3d(onSketchPos) - start;
                bool sameSign = vec.x * vec.y > 0.;

                ovp().param(DiagOVP::Length)->setLabelAutoDistanceReverse(sameSign);
                ovp().param(DiagOVP::Width)->setLabelAutoDistanceReverse(!sameSign);
                ovp()
                    .param(DiagOVP::Length)
                    ->setPoints(start, toVector3d(cornersReversed ? corner4 : corner2));
                ovp()
                    .param(DiagOVP::Width)
                    ->setPoints(start, toVector3d(cornersReversed ? corner2 : corner4));

                if (ovp().param(DiagOVP::Length)->hasFinishedEditing
                    && ovp().param(DiagOVP::Width)->hasFinishedEditing && canGoToNextPhase()) {
                    setNextPhase(2);
                }
            }
            else if (mode() == Mode::ThreePoints) {
                ovp().updateIfUnset(ThreeOVP::Dist1, length);
                ovp().param(ThreeOVP::Dist1)->setPoints(toVector3d(corner4), toVector3d(corner3));

                ovp().updateIfUnset(ThreeOVP::Angle1, Base::toDegrees(angle), Base::Unit::Angle);
                ovp().param(ThreeOVP::Angle1)->setPoints(toVector3d(corner1), Base::Vector3d());
                ovp().param(ThreeOVP::Angle1)->setLabelRange((corner2 - corner1).Angle());

                if (ovp().param(ThreeOVP::Dist1)->hasFinishedEditing
                    && ovp().param(ThreeOVP::Angle1)->hasFinishedEditing && canGoToNextPhase()) {
                    setNextPhase(2);
                }
            }
            else {
                // CenterAnd3Points - phase 1 picks corner1
                ovp().updateIfUnset(2, onSketchPos.x);
                ovp().updateIfUnset(3, onSketchPos.y);

                bool sameSign = onSketchPos.x * onSketchPos.y > 0.;
                ovp().param(2)->setLabelAutoDistanceReverse(!sameSign);
                ovp().param(3)->setLabelAutoDistanceReverse(sameSign);
                ovp().param(2)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));
                ovp().param(3)->setPoints(Base::Vector3d(), toVector3d(onSketchPos));

                if (ovp().param(2)->hasFinishedEditing && ovp().param(3)->hasFinishedEditing) {
                    setNextPhase(2);
                }
            }
        } break;
        case 2: {
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
                if (roundCorners) {
                    ovp().updateIfUnset(DiagOVP::Radius, radius);

                    Base::Vector3d c = center3;
                    Base::Vector3d end = toVector3d(corner3);
                    if (radius != 0.0) {
                        Base::Vector3d vec = (end - c).Normalize();
                        end = c + vec * radius;
                    }
                    ovp().param(DiagOVP::Radius)->setPoints(c, end);

                    if (ovp().param(DiagOVP::Radius)->hasFinishedEditing) {
                        setNextPhase(3);
                    }
                }
                else {
                    ovp().updateIfUnset(DiagOVP::Thickness, thickness);

                    Base::Vector3d start = toVector3d(corner3);
                    Base::Vector3d end = Base::Vector3d(corner3.x, frameCorner3.y, 0.0);
                    ovp().param(DiagOVP::Thickness)->setPoints(start, end);

                    if (ovp().param(DiagOVP::Thickness)->hasFinishedEditing) {
                        setNextPhase(3);
                    }
                }
            }
            else if (mode() == Mode::ThreePoints) {
                ovp().param(ThreeOVP::Dist1)->setPoints(toVector3d(corner4), toVector3d(corner3));

                bool reversed = cornersReversed;
                ovp().updateIfUnset(ThreeOVP::Dist2, reversed ? length : width);
                ovp().param(ThreeOVP::Dist2)->setLabelAutoDistanceReverse(reversed);
                ovp()
                    .param(ThreeOVP::Dist2)
                    ->setPoints(toVector3d(corner1), toVector3d(reversed ? corner2 : corner4));

                ovp().updateIfUnset(ThreeOVP::Angle2, Base::toDegrees(angle123), Base::Unit::Angle);
                ovp()
                    .param(ThreeOVP::Angle2)
                    ->setPoints(toVector3d(reversed ? corner4 : corner2), Base::Vector3d());
                double startAngle = reversed ? (corner1 - corner4).Angle()
                                             : (corner3 - corner2).Angle();
                ovp().param(ThreeOVP::Angle2)->setLabelStartAngle(startAngle);
                ovp().param(ThreeOVP::Angle2)->setLabelRange(angle123);

                if (ovp().param(ThreeOVP::Dist2)->hasFinishedEditing
                    && ovp().param(ThreeOVP::Angle2)->hasFinishedEditing) {
                    setNextPhase(3);
                }
            }
            else {
                // CenterAnd3Points - phase 2 picks corner2
                bool reversed = cornersReversed;
                ovp().updateIfUnset(ThreeOVP::Dist2, reversed ? width : length);
                ovp().param(ThreeOVP::Dist2)->setLabelAutoDistanceReverse(true);
                ovp()
                    .param(ThreeOVP::Dist2)
                    ->setPoints(toVector3d(corner1), toVector3d(reversed ? corner4 : corner2));

                ovp().updateIfUnset(ThreeOVP::Angle2, Base::toDegrees(angle412), Base::Unit::Angle);
                ovp().param(ThreeOVP::Angle2)->setPoints(toVector3d(corner1), Base::Vector3d());
                double startAngle = (corner2 - corner1).Angle();
                ovp().param(ThreeOVP::Angle2)->setLabelStartAngle(startAngle);
                ovp().param(ThreeOVP::Angle2)->setLabelRange(angle412);

                if (ovp().param(ThreeOVP::Dist2)->hasFinishedEditing
                    && ovp().param(ThreeOVP::Angle2)->hasFinishedEditing) {
                    setNextPhase(3);
                }
            }
        } break;
        case 3: {
            if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
                // Thickness phase
                ovp().updateIfUnset(DiagOVP::Thickness, thickness);

                Base::Vector3d start = toVector3d(corner3);
                Base::Vector3d end = Base::Vector3d(corner3.x, frameCorner3.y, 0.0);
                ovp().param(DiagOVP::Thickness)->setPoints(start, end);

                if (ovp().param(DiagOVP::Thickness)->hasFinishedEditing) {
                    setNextPhase(4);
                }
            }
            else {
                // Radius phase for ThreePoints/CenterAnd3Points
                if (roundCorners) {
                    ovp().updateIfUnset(ThreeOVP::Radius, radius);

                    Base::Vector3d c = center3;
                    Base::Vector3d end = toVector3d(corner3);
                    if (radius != 0.0) {
                        Base::Vector3d vec = (end - c).Normalize();
                        end = c + vec * radius;
                    }
                    ovp().param(ThreeOVP::Radius)->setPoints(c, end);

                    if (ovp().param(ThreeOVP::Radius)->hasFinishedEditing) {
                        setNextPhase(4);
                    }
                }
                else {
                    // Thickness phase (no rounded corners)
                    ovp().updateIfUnset(ThreeOVP::Thickness, thickness);

                    Base::Vector3d start = toVector3d(corner3);
                    Base::Vector3d vec = toVector3d((corner3 - corner2).Normalize());
                    Base::Vector3d end = start + thickness * vec;
                    ovp().param(ThreeOVP::Thickness)->setPoints(start, end);

                    if (ovp().param(ThreeOVP::Thickness)->hasFinishedEditing) {
                        setNextPhase(4);
                    }
                }
            }
        } break;
        case 4: {
            // Thickness phase for ThreePoints/CenterAnd3Points
            ovp().updateIfUnset(ThreeOVP::Thickness, thickness);

            Base::Vector3d start = toVector3d(corner3);
            Base::Vector3d vec = toVector3d((corner3 - corner2).Normalize());
            Base::Vector3d end = start + thickness * vec;
            ovp().param(ThreeOVP::Thickness)->setPoints(start, end);

            if (ovp().param(ThreeOVP::Thickness)->hasFinishedEditing) {
                setNextPhase(5);
            }
        } break;
        default:
            break;
    }
}

// --- executeCommands ---

void DrawSketchHandlerRectangle::executeCommands()
{
    try {
        firstCurve = getHighestCurveIndex() + 1;

        createShape(false);
        if (ShapeGeometry.empty()) {
            THROWM(
                Base::ValueError,
                QT_TRANSLATE_NOOP("Notifications", "Cannot create a rectangle with zero length or width") "\n"
            );
        }

        openCommand(QT_TRANSLATE_NOOP("Command", "Add sketch box"));

        commandAddShapeGeometryAndConstraints();

        commitCommand();
    }
    catch (const Base::Exception&) {
        Gui::NotifyError(
            sketchgui,
            QT_TRANSLATE_NOOP("Notifications", "Error"),
            QT_TRANSLATE_NOOP("Notifications", "Failed to add box")
        );

        abortCommand();
        THROWM(Base::RuntimeError, QT_TRANSLATE_NOOP("Notifications", "Tool execution aborted") "\n")
    }

    thickness = 0.;
}

// --- createAutoConstraints ---

void DrawSketchHandlerRectangle::createAutoConstraints()
{
    if (mode() == Mode::Diagonal) {
        if (radius > Precision::Confusion()) {
            if (!sugConstraints[0].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[0],
                    constructionPointOneId,
                    Sketcher::PointPos::start
                );
            }
            if (!sugConstraints[1].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[1],
                    constructionPointTwoId,
                    Sketcher::PointPos::start
                );
            }
        }
        else {
            if (!sugConstraints[0].empty()) {
                generateAutoConstraintsOnElement(sugConstraints[0], firstCurve, Sketcher::PointPos::start);
            }
            if (!sugConstraints[1].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[1],
                    firstCurve + 1,
                    Sketcher::PointPos::end
                );
            }
        }
    }
    else if (mode() == Mode::CenterAndCorner) {
        if (!sugConstraints[0].empty()) {
            generateAutoConstraintsOnElement(sugConstraints[0], centerPointId, Sketcher::PointPos::start);
        }
        if (!sugConstraints[1].empty()) {
            if (radius > Precision::Confusion()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[1],
                    constructionPointOneId,
                    Sketcher::PointPos::start
                );
            }
            else {
                generateAutoConstraintsOnElement(
                    sugConstraints[1],
                    firstCurve + 1,
                    Sketcher::PointPos::end
                );
            }
        }
    }
    else if (mode() == Mode::ThreePoints) {
        if (radius > Precision::Confusion()) {
            if (!sugConstraints[0].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[0],
                    constructionPointOneId,
                    Sketcher::PointPos::start
                );
            }
            if (!sugConstraints[1].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[1],
                    constructionPointTwoId,
                    Sketcher::PointPos::start
                );
            }
            if (!sugConstraints[2].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[2],
                    constructionPointThreeId,
                    Sketcher::PointPos::start
                );
            }
        }
        else {
            if (!sugConstraints[0].empty()) {
                generateAutoConstraintsOnElement(sugConstraints[0], firstCurve, Sketcher::PointPos::start);
            }
            if (!sugConstraints[1].empty()) {
                if (!cornersReversed) {
                    generateAutoConstraintsOnElement(
                        sugConstraints[1],
                        firstCurve + 1,
                        Sketcher::PointPos::start
                    );
                }
                else {
                    generateAutoConstraintsOnElement(
                        sugConstraints[1],
                        firstCurve + 3,
                        Sketcher::PointPos::start
                    );
                }
            }
            if (!sugConstraints[2].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[2],
                    firstCurve + 2,
                    Sketcher::PointPos::start
                );
            }
        }
    }
    else if (mode() == Mode::CenterAnd3Points) {
        if (!sugConstraints[0].empty()) {
            generateAutoConstraintsOnElement(sugConstraints[0], centerPointId, Sketcher::PointPos::start);
        }
        if (radius > Precision::Confusion()) {
            if (!sugConstraints[1].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[1],
                    constructionPointOneId,
                    Sketcher::PointPos::start
                );
            }
            if (!sugConstraints[2].empty()) {
                generateAutoConstraintsOnElement(
                    sugConstraints[2],
                    constructionPointTwoId,
                    Sketcher::PointPos::start
                );
            }
        }
        else {
            if (!sugConstraints[1].empty()) {
                generateAutoConstraintsOnElement(sugConstraints[1], firstCurve, Sketcher::PointPos::start);
            }
            if (!sugConstraints[2].empty()) {
                if (!cornersReversed) {
                    generateAutoConstraintsOnElement(
                        sugConstraints[2],
                        firstCurve + 1,
                        Sketcher::PointPos::start
                    );
                }
                else {
                    generateAutoConstraintsOnElement(
                        sugConstraints[2],
                        firstCurve + 3,
                        Sketcher::PointPos::start
                    );
                }
            }
        }
    }

    removeRedundantAutoConstraints();

    createGeneratedAutoConstraints(true);

    sugConstraints[0].clear();
    sugConstraints[1].clear();
    if (sugConstraints.size() > 2) {
        sugConstraints[2].clear();
    }
}

// --- addOVPConstraints ---

void DrawSketchHandlerRectangle::addOVPConstraints()
{
    using std::numbers::pi;

    App::DocumentObject* obj = sketchgui->getObject();

    bool reverse = cornersReversed;
    if (mode() == Mode::CenterAnd3Points) {
        reverse = !reverse;
    }

    // Get parameter values based on mode
    double x0val = 0, y0val = 0, lengthVal = 0, widthVal = 0, radiusVal = 0, thicknessVal = 0;
    bool x0set = false, y0set = false, lengthSet = false, widthSet = false;
    bool radiusSet = false, thicknessSet = false;

    double corner1xVal = 0, corner1yVal = 0, angleVal = 0, innerAngleVal = 0;
    bool corner1xSet = false, corner1ySet = false, angleSet = false, innerAngleSet = false;

    if (mode() == Mode::Diagonal || mode() == Mode::CenterAndCorner) {
        if (ovp().isSet(DiagOVP::X0)) {
            x0val = *ovp().getValue(DiagOVP::X0);
            x0set = true;
        }
        if (ovp().isSet(DiagOVP::Y0)) {
            y0val = *ovp().getValue(DiagOVP::Y0);
            y0set = true;
        }
        if (ovp().isSet(DiagOVP::Length)) {
            lengthVal = *ovp().getValue(DiagOVP::Length);
            lengthSet = true;
        }
        if (ovp().isSet(DiagOVP::Width)) {
            widthVal = *ovp().getValue(DiagOVP::Width);
            widthSet = true;
        }
        if (ovp().isSet(DiagOVP::Radius)) {
            radiusVal = *ovp().getValue(DiagOVP::Radius);
            radiusSet = true;
        }
        if (ovp().isSet(DiagOVP::Thickness)) {
            thicknessVal = *ovp().getValue(DiagOVP::Thickness);
            thicknessSet = true;
        }
    }
    else {
        if (ovp().isSet(ThreeOVP::X0)) {
            x0val = *ovp().getValue(ThreeOVP::X0);
            x0set = true;
        }
        if (ovp().isSet(ThreeOVP::Y0)) {
            y0val = *ovp().getValue(ThreeOVP::Y0);
            y0set = true;
        }

        if (mode() == Mode::ThreePoints) {
            if (ovp().isSet(ThreeOVP::Dist1)) {
                lengthVal = *ovp().getValue(ThreeOVP::Dist1);
                lengthSet = true;
            }
            if (ovp().isSet(ThreeOVP::Angle1)) {
                angleVal = Base::toRadians(*ovp().getValue(ThreeOVP::Angle1));
                angleSet = true;
            }
        }
        else {
            // CenterAnd3Points: params 2,3 are corner1 position
            if (ovp().isSet(2)) {
                corner1xVal = *ovp().getValue(2);
                corner1xSet = true;
            }
            if (ovp().isSet(3)) {
                corner1yVal = *ovp().getValue(3);
                corner1ySet = true;
            }
            lengthSet = false;  // no length param for CenterAnd3Points
        }

        if (ovp().isSet(ThreeOVP::Dist2)) {
            widthVal = *ovp().getValue(ThreeOVP::Dist2);
            widthSet = true;
        }
        if (ovp().isSet(ThreeOVP::Angle2)) {
            innerAngleVal = Base::toRadians(*ovp().getValue(ThreeOVP::Angle2));
            innerAngleSet = true;
        }
        if (ovp().isSet(ThreeOVP::Radius)) {
            radiusVal = *ovp().getValue(ThreeOVP::Radius);
            radiusSet = true;
        }
        if (ovp().isSet(ThreeOVP::Thickness)) {
            thicknessVal = *ovp().getValue(ThreeOVP::Thickness);
            thicknessSet = true;
        }
    }

    using namespace Sketcher;

    int firstPointId = firstCurve;
    if (mode() == Mode::Diagonal || mode() == Mode::ThreePoints) {
        if (radius > Precision::Confusion()) {
            firstPointId = constructionPointOneId;
        }
    }
    else {
        firstPointId = centerPointId;
    }

    auto constraintx0 = [&]() {
        ConstraintToAttachment(
            GeoElementId(firstPointId, PointPos::start),
            GeoElementId::VAxis,
            x0val,
            obj
        );
    };

    auto constrainty0 = [&]() {
        ConstraintToAttachment(
            GeoElementId(firstPointId, PointPos::start),
            GeoElementId::HAxis,
            y0val,
            obj
        );
    };

    auto constraintlength = [&]() {
        int curveId = reverse ? firstCurve : firstCurve + 1;
        Gui::cmdAppObjectArgs(
            obj,
            "addConstraint(Sketcher.Constraint('Distance',%d,%d,%d,%d,%f)) ",
            curveId,
            1,
            curveId + 2,
            2,
            fabs(lengthVal)
        );
    };

    auto constraintwidth = [&]() {
        int curveId = reverse ? firstCurve + 1 : firstCurve;
        Gui::cmdAppObjectArgs(
            obj,
            "addConstraint(Sketcher.Constraint('Distance',%d,%d,%d,%d,%f)) ",
            curveId,
            1,
            curveId + 2,
            2,
            fabs(widthVal)
        );
    };

    if (AutoConstraints.empty()) {
        if (x0set) {
            constraintx0();
        }
        if (y0set) {
            constrainty0();
        }
        if (lengthSet) {
            constraintlength();
        }
        if (widthSet) {
            constraintwidth();
        }
    }
    else {
        auto firstpointinfo = getPointInfo(GeoElementId(firstPointId, PointPos::start));

        if (x0set && firstpointinfo.isXDoF()) {
            constraintx0();
            diagnoseWithAutoConstraints();
            firstpointinfo = getPointInfo(GeoElementId(firstPointId, PointPos::start));
        }

        if (y0set && firstpointinfo.isYDoF()) {
            constrainty0();
            diagnoseWithAutoConstraints();
        }

        if (lengthSet) {
            int curveId = reverse ? firstCurve : firstCurve + 1;
            auto startpointinfo = getPointInfo(GeoElementId(curveId, PointPos::start));
            auto endpointinfo = getPointInfo(GeoElementId(curveId + 2, PointPos::end));
            if (startpointinfo.getDoFs() + endpointinfo.getDoFs() > 0) {
                constraintlength();
            }
            diagnoseWithAutoConstraints();
        }

        if (widthSet) {
            int curveId = reverse ? firstCurve + 1 : firstCurve;
            auto startpointinfo = getPointInfo(GeoElementId(curveId, PointPos::start));
            auto endpointinfo = getPointInfo(GeoElementId(curveId + 2, PointPos::end));
            if (startpointinfo.getDoFs() + endpointinfo.getDoFs() > 0) {
                constraintwidth();
            }
        }
    }

    // ThreePoints angle constraints
    if (mode() == Mode::ThreePoints) {
        if (angleSet) {
            ConstraintLineByAngle(firstCurve, angleVal, obj);
        }
        if (innerAngleSet) {
            if (fabs(fmod(fabs(innerAngleVal), pi) - pi / 2) > Precision::Confusion()) {
                Gui::cmdAppObjectArgs(
                    obj,
                    "addConstraint(Sketcher.Constraint('Angle',%d,%d,%d,%d,%f)) ",
                    firstCurve + 1,
                    1,
                    firstCurve,
                    2,
                    innerAngleVal
                );
            }
        }
    }
    else if (mode() == Mode::CenterAnd3Points) {
        if (corner1xSet) {
            ConstraintToAttachment(
                GeoElementId(firstCurve, PointPos::start),
                GeoElementId::VAxis,
                corner1xVal,
                obj
            );
        }
        if (corner1ySet) {
            ConstraintToAttachment(
                GeoElementId(firstCurve, PointPos::start),
                GeoElementId::HAxis,
                corner1yVal,
                obj
            );
        }
        if (innerAngleSet) {
            if (fabs(fmod(fabs(innerAngleVal), pi) - pi / 2) > Precision::Confusion()) {
                Gui::cmdAppObjectArgs(
                    obj,
                    "addConstraint(Sketcher.Constraint('Angle',%d,%d,%d,%d,%f)) ",
                    firstCurve,
                    1,
                    firstCurve + 3,
                    2,
                    innerAngleVal
                );
            }
        }
    }

    if (radiusSet && radiusVal > Precision::Confusion()) {
        Gui::cmdAppObjectArgs(
            obj,
            "addConstraint(Sketcher.Constraint('Radius',%d,%f)) ",
            firstCurve + 5,  // NOLINT
            radiusVal
        );
    }

    bool negThicknessEqualRadius = fabs(radiusVal + thicknessVal) < Precision::Confusion();
    if (thicknessSet && !negThicknessEqualRadius) {
        Gui::cmdAppObjectArgs(
            obj,
            "addConstraint(Sketcher.Constraint('Distance',%d,%d,%d,%f)) ",
            firstCurve + (roundCorners ? 8 : 4),  // NOLINT
            1,
            firstCurve,
            fabs(thicknessVal)
        );
    }
}

// --- createShape ---

void DrawSketchHandlerRectangle::createShape(bool onlyeditoutline)
{
    ShapeGeometry.clear();

    Base::Vector2d vecL = corner2 - corner1;
    Base::Vector2d vecW = corner4 - corner1;
    if (!updateRectangleMetrics()) {
        return;
    }

    vecL = vecL / length;
    vecW = vecW / width;
    double L1 = radius;
    double L2 = radius;
    if (cos(angle123 / 2) != 1 && cos(angle412 / 2) != 1) {
        L1 = radius / sqrt(1 - cos(angle123 / 2) * cos(angle123 / 2));
        L2 = radius / sqrt(1 - cos(angle412 / 2) * cos(angle412 / 2));
    }

    createFirstRectangleGeometries(vecL, vecW, L1, L2);

    bool thicknessNotZero = fabs(thickness) > Precision::Confusion();
    bool negThicknessEqualRadius = fabs(radius + thickness) < Precision::Confusion();

    // Determine the phase when shape creation with frame is possible
    // For Diagonal/CenterAndCorner the first main phase is 1 (SeekSecond)
    // For ThreePoints/CenterAnd3Points it's 2 (SeekThird)
    int mainPhase = (mode() <= Mode::CenterAndCorner) ? 1 : 2;
    if (makeFrame && phase() != mainPhase && thicknessNotZero) {
        createSecondRectangleGeometries(vecL, vecW, L1, L2);
    }

    if (!onlyeditoutline) {
        ShapeConstraints.clear();

        if (radius > Precision::Confusion()) {
            finishOblongCreation(thicknessNotZero, negThicknessEqualRadius);
        }
        else {
            finishRectangleCreation(thicknessNotZero);
        }
    }
}

// --- Geometry creation helpers ---

void DrawSketchHandlerRectangle::createFirstRectangleGeometries(
    Base::Vector2d vecL,
    Base::Vector2d vecW,
    double L1,
    double L2
)
{
    createFirstRectangleLines(vecL, vecW, L1, L2);

    if (roundCorners && radius > Precision::Confusion()) {
        createFirstRectangleFillets(vecL, vecW, L1, L2);
    }
}

void DrawSketchHandlerRectangle::createFirstRectangleLines(
    Base::Vector2d vecL,
    Base::Vector2d vecW,
    double L1,
    double L2
)
{
    addLineToShapeGeometry(
        toVector3d(corner1 + vecL * L2 * cos(angle412 / 2)),
        toVector3d(corner2 - vecL * L1 * cos(angle123 / 2)),
        isConstructionMode()
    );
    addLineToShapeGeometry(
        toVector3d(corner2 + vecW * L1 * cos(angle123 / 2)),
        toVector3d(corner3 - vecW * L2 * cos(angle412 / 2)),
        isConstructionMode()
    );
    addLineToShapeGeometry(
        toVector3d(corner3 - vecL * L2 * cos(angle412 / 2)),
        toVector3d(corner4 + vecL * L1 * cos(angle123 / 2)),
        isConstructionMode()
    );
    addLineToShapeGeometry(
        toVector3d(corner4 - vecW * L1 * cos(angle123 / 2)),
        toVector3d(corner1 + vecW * L2 * cos(angle412 / 2)),
        isConstructionMode()
    );
}

void DrawSketchHandlerRectangle::createFirstRectangleFillets(
    Base::Vector2d vecL,
    Base::Vector2d vecW,
    double L1,
    double L2
)
{
    using std::numbers::pi;

    double end = angle - pi / 2;

    Base::Vector2d b1 = (vecL + vecW) / (vecL + vecW).Length();
    Base::Vector2d b2 = (vecL - vecW) / (vecL - vecW).Length();
    center1 = toVector3d(corner1 + b1 * L2);
    center2 = toVector3d(corner2 - b2 * L1);
    center3 = toVector3d(corner3 - b1 * L2);
    center4 = toVector3d(corner4 + b2 * L1);

    addArcToShapeGeometry(center1, end - pi + angle412, end, radius, isConstructionMode());
    addArcToShapeGeometry(center2, end, end - pi - angle123, radius, isConstructionMode());
    addArcToShapeGeometry(center3, end + angle412, end - pi, radius, isConstructionMode());
    addArcToShapeGeometry(center4, end - pi, end - angle123, radius, isConstructionMode());
}

void DrawSketchHandlerRectangle::createSecondRectangleGeometries(
    Base::Vector2d vecL,
    Base::Vector2d vecW,
    double L1,
    double L2
)
{
    using std::numbers::pi;

    double end = angle - pi / 2;

    if (radius < Precision::Confusion()) {
        radiusFrame = 0.;
    }
    else {
        radiusFrame = radius + thickness;
        if (radiusFrame < 0.) {
            radiusFrame = 0.;
        }
    }

    Base::Vector2d vecLF = frameCorner2 - frameCorner1;
    Base::Vector2d vecWF = frameCorner4 - frameCorner1;
    double lengthF = vecLF.Length();
    double widthF = vecWF.Length();

    double L1F = 0.;
    double L2F = 0.;
    if (radius > Precision::Confusion()) {
        L1F = L1 * radiusFrame / radius;
        L2F = L2 * radiusFrame / radius;
    }

    addLineToShapeGeometry(
        toVector3d(frameCorner1 + vecLF / lengthF * L2F * cos(angle412 / 2)),
        toVector3d(frameCorner2 - vecLF / lengthF * L1F * cos(angle123 / 2)),
        isConstructionMode()
    );
    addLineToShapeGeometry(
        toVector3d(frameCorner2 + vecWF / widthF * L1F * cos(angle123 / 2)),
        toVector3d(frameCorner3 - vecWF / widthF * L2F * cos(angle412 / 2)),
        isConstructionMode()
    );
    addLineToShapeGeometry(
        toVector3d(frameCorner3 - vecLF / lengthF * L2F * cos(angle412 / 2)),
        toVector3d(frameCorner4 + vecLF / lengthF * L1F * cos(angle123 / 2)),
        isConstructionMode()
    );
    addLineToShapeGeometry(
        toVector3d(frameCorner4 - vecWF / widthF * L1F * cos(angle123 / 2)),
        toVector3d(frameCorner1 + vecWF / widthF * L2F * cos(angle412 / 2)),
        isConstructionMode()
    );

    if (roundCorners && radiusFrame > Precision::Confusion()) {
        Base::Vector2d b1 = (vecL + vecW) / (vecL + vecW).Length();
        Base::Vector2d b2 = (vecL - vecW) / (vecL - vecW).Length();

        addArcToShapeGeometry(
            toVector3d(frameCorner1 + b1 * L2F),
            end - pi + angle412,
            end,
            radiusFrame,
            isConstructionMode()
        );
        addArcToShapeGeometry(
            toVector3d(frameCorner2 - b2 * L1F),
            end,
            end - pi - angle123,
            radiusFrame,
            isConstructionMode()
        );
        addArcToShapeGeometry(
            toVector3d(frameCorner3 - b1 * L2F),
            end + angle412,
            end - pi,
            radiusFrame,
            isConstructionMode()
        );
        addArcToShapeGeometry(
            toVector3d(frameCorner4 + b2 * L1F),
            end - pi,
            end - angle123,
            radiusFrame,
            isConstructionMode()
        );
    }
}

// --- Constraint creation methods ---

void DrawSketchHandlerRectangle::finishOblongCreation(bool thicknessNotZero, bool negThicknessEqualRadius)
{
    addTangentCoincidences(firstCurve);
    addAlignmentConstraints();
    addArcEqualities();

    if (thicknessNotZero) {
        if (radiusFrame < Precision::Confusion()) {
            addRectangleCoincidences(firstCurve + 8);  // NOLINT
            if (negThicknessEqualRadius) {
                finishOblongFrameCase1();
            }
            else {
                finishOblongFrameCase2();
            }
        }
        else {
            finishOblongFrameCase3();
        }
    }

    if (mode() == Mode::ThreePoints) {
        finishOblongThreePoints(thicknessNotZero, negThicknessEqualRadius);
    }
    else if (mode() == Mode::CenterAnd3Points) {
        finishOblongCenterAnd3Points(thicknessNotZero, negThicknessEqualRadius);
    }
    else if (mode() == Mode::CenterAndCorner) {
        finishOblongCenterAndCorner(thicknessNotZero, negThicknessEqualRadius);
    }
    else {
        finishOblongDiagonal(thicknessNotZero, negThicknessEqualRadius);
    }
}

void DrawSketchHandlerRectangle::finishOblongFrameCase1()
{
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 8,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 4,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 9,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 5,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 10,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 6,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 11,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 7,
        Sketcher::PointPos::mid
    );  // NOLINT
}

void DrawSketchHandlerRectangle::finishOblongFrameCase2()
{
    addFrameAlignmentConstraints(firstCurve + 8);  // NOLINT

    addLineToShapeGeometry(center1, Base::Vector3d(frameCorner1.x, frameCorner1.y, 0.), true);
    addLineToShapeGeometry(center2, Base::Vector3d(frameCorner2.x, frameCorner2.y, 0.), true);
    addLineToShapeGeometry(center3, Base::Vector3d(frameCorner3.x, frameCorner3.y, 0.), true);
    addLineToShapeGeometry(center4, Base::Vector3d(frameCorner4.x, frameCorner4.y, 0.), true);

    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 12,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 4,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 12,
        Sketcher::PointPos::end,  // NOLINT
        firstCurve + 8,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 13,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 5,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 13,
        Sketcher::PointPos::end,  // NOLINT
        firstCurve + 9,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 14,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 6,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 14,
        Sketcher::PointPos::end,  // NOLINT
        firstCurve + 10,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 15,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 7,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 15,
        Sketcher::PointPos::end,  // NOLINT
        firstCurve + 11,
        Sketcher::PointPos::start
    );  // NOLINT

    addToShapeConstraints(
        Sketcher::Perpendicular,
        firstCurve + 12,
        Sketcher::PointPos::none,
        firstCurve + 13
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Perpendicular,
        firstCurve + 13,
        Sketcher::PointPos::none,
        firstCurve + 14
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Perpendicular,
        firstCurve + 14,
        Sketcher::PointPos::none,
        firstCurve + 15
    );  // NOLINT
}

void DrawSketchHandlerRectangle::finishOblongFrameCase3()
{
    addTangentCoincidences(firstCurve + 8);  // NOLINT

    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 4,
        Sketcher::PointPos::mid,  // NOLINT
        firstCurve + 12,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 5,
        Sketcher::PointPos::mid,  // NOLINT
        firstCurve + 13,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 6,
        Sketcher::PointPos::mid,  // NOLINT
        firstCurve + 14,
        Sketcher::PointPos::mid
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 7,
        Sketcher::PointPos::mid,  // NOLINT
        firstCurve + 15,
        Sketcher::PointPos::mid
    );  // NOLINT

    addFrameAlignmentConstraints(firstCurve + 8, false);  // NOLINT
}

void DrawSketchHandlerRectangle::finishOblongThreePoints(
    bool thicknessNotZero,
    bool negThicknessEqualRadius
)
{
    if (thicknessNotZero) {
        if (negThicknessEqualRadius) {
            constructionPointOneId = firstCurve + 12;    // NOLINT
            constructionPointTwoId = firstCurve + 13;    // NOLINT
            constructionPointThreeId = firstCurve + 14;  // NOLINT
        }
        else {
            constructionPointOneId = firstCurve + 16;    // NOLINT
            constructionPointTwoId = firstCurve + 17;    // NOLINT
            constructionPointThreeId = firstCurve + 18;  // NOLINT
        }
    }
    else {
        constructionPointOneId = firstCurve + 8;     // NOLINT
        constructionPointTwoId = firstCurve + 9;     // NOLINT
        constructionPointThreeId = firstCurve + 10;  // NOLINT
    }

    addPointToShapeGeometry(Base::Vector3d(corner1.x, corner1.y, 0.), true);
    if (!cornersReversed) {
        addPointToShapeGeometry(Base::Vector3d(corner2.x, corner2.y, 0.), true);
        addToShapeConstraints(
            Sketcher::PointOnObject,
            constructionPointTwoId,
            Sketcher::PointPos::start,
            firstCurve
        );
        addToShapeConstraints(
            Sketcher::PointOnObject,
            constructionPointTwoId,
            Sketcher::PointPos::start,
            firstCurve + 1
        );
    }
    else {
        addPointToShapeGeometry(Base::Vector3d(corner4.x, corner4.y, 0.), true);
        addToShapeConstraints(
            Sketcher::PointOnObject,
            constructionPointTwoId,
            Sketcher::PointPos::start,
            firstCurve + 2
        );
        addToShapeConstraints(
            Sketcher::PointOnObject,
            constructionPointTwoId,
            Sketcher::PointPos::start,
            firstCurve + 3
        );
    }
    addPointToShapeGeometry(Base::Vector3d(corner3.x, corner3.y, 0.), true);
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointOneId,
        Sketcher::PointPos::start,
        firstCurve
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointOneId,
        Sketcher::PointPos::start,
        firstCurve + 3
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointThreeId,
        Sketcher::PointPos::start,
        firstCurve + 1
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointThreeId,
        Sketcher::PointPos::start,
        firstCurve + 2
    );
}

void DrawSketchHandlerRectangle::finishOblongCenterAnd3Points(
    bool thicknessNotZero,
    bool negThicknessEqualRadius
)
{
    if (thicknessNotZero) {
        if (negThicknessEqualRadius) {
            constructionPointOneId = firstCurve + 12;  // NOLINT
            constructionPointTwoId = firstCurve + 13;  // NOLINT
            centerPointId = firstCurve + 14;           // NOLINT
        }
        else {
            constructionPointOneId = firstCurve + 16;  // NOLINT
            constructionPointTwoId = firstCurve + 17;  // NOLINT
            centerPointId = firstCurve + 18;           // NOLINT
        }
    }
    else {
        constructionPointOneId = firstCurve + 8;  // NOLINT
        constructionPointTwoId = firstCurve + 9;  // NOLINT
        centerPointId = firstCurve + 10;          // NOLINT
    }

    addPointToShapeGeometry(Base::Vector3d(corner1.x, corner1.y, 0.), true);
    if (!cornersReversed) {
        addPointToShapeGeometry(Base::Vector3d(corner2.x, corner2.y, 0.), true);
        addToShapeConstraints(
            Sketcher::PointOnObject,
            constructionPointTwoId,
            Sketcher::PointPos::start,
            firstCurve
        );
        addToShapeConstraints(
            Sketcher::PointOnObject,
            constructionPointTwoId,
            Sketcher::PointPos::start,
            firstCurve + 1
        );
    }
    else {
        addPointToShapeGeometry(Base::Vector3d(corner4.x, corner4.y, 0.), true);
        addToShapeConstraints(
            Sketcher::PointOnObject,
            constructionPointTwoId,
            Sketcher::PointPos::start,
            firstCurve + 2
        );
        addToShapeConstraints(
            Sketcher::PointOnObject,
            constructionPointTwoId,
            Sketcher::PointPos::start,
            firstCurve + 3
        );
    }
    addPointToShapeGeometry(Base::Vector3d(center.x, center.y, 0.), true);
    addToShapeConstraints(
        Sketcher::Symmetric,
        firstCurve + 2,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve,
        Sketcher::PointPos::start,
        centerPointId,
        Sketcher::PointPos::start
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointOneId,
        Sketcher::PointPos::start,
        firstCurve
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointOneId,
        Sketcher::PointPos::start,
        firstCurve + 3
    );
}

void DrawSketchHandlerRectangle::finishOblongCenterAndCorner(
    bool thicknessNotZero,
    bool negThicknessEqualRadius
)
{
    if (thicknessNotZero) {
        if (negThicknessEqualRadius) {
            constructionPointOneId = firstCurve + 12;  // NOLINT
            centerPointId = firstCurve + 13;           // NOLINT
        }
        else {
            constructionPointOneId = firstCurve + 16;  // NOLINT
            centerPointId = firstCurve + 17;           // NOLINT
        }
    }
    else {
        constructionPointOneId = firstCurve + 8;  // NOLINT
        centerPointId = firstCurve + 9;           // NOLINT
    }

    addPointToShapeGeometry(Base::Vector3d(corner3.x, corner3.y, 0.), true);
    addPointToShapeGeometry(Base::Vector3d(center.x, center.y, 0.), true);
    addToShapeConstraints(
        Sketcher::Symmetric,
        firstCurve + 2,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve,
        Sketcher::PointPos::start,
        centerPointId,
        Sketcher::PointPos::start
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointOneId,
        Sketcher::PointPos::start,
        firstCurve + 1
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointOneId,
        Sketcher::PointPos::start,
        firstCurve + 2
    );
}

void DrawSketchHandlerRectangle::finishOblongDiagonal(bool thicknessNotZero, bool negThicknessEqualRadius)
{
    if (thicknessNotZero) {
        if (negThicknessEqualRadius) {
            constructionPointOneId = firstCurve + 12;  // NOLINT
            constructionPointTwoId = firstCurve + 13;  // NOLINT
        }
        else {
            constructionPointOneId = firstCurve + 16;  // NOLINT
            constructionPointTwoId = firstCurve + 17;  // NOLINT
        }
    }
    else {
        constructionPointOneId = firstCurve + 8;  // NOLINT
        constructionPointTwoId = firstCurve + 9;  // NOLINT
    }

    addPointToShapeGeometry(Base::Vector3d(corner1.x, corner1.y, 0.), true);
    addPointToShapeGeometry(Base::Vector3d(corner3.x, corner3.y, 0.), true);
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointOneId,
        Sketcher::PointPos::start,
        firstCurve
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointOneId,
        Sketcher::PointPos::start,
        firstCurve + 3
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointTwoId,
        Sketcher::PointPos::start,
        firstCurve + 1
    );
    addToShapeConstraints(
        Sketcher::PointOnObject,
        constructionPointTwoId,
        Sketcher::PointPos::start,
        firstCurve + 2
    );
}

void DrawSketchHandlerRectangle::addTangentCoincidences(int geoId)
{
    addToShapeConstraints(
        Sketcher::Tangent,
        geoId,
        Sketcher::PointPos::start,
        geoId + 4,
        Sketcher::PointPos::end
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Tangent,
        geoId,
        Sketcher::PointPos::end,
        geoId + 5,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Tangent,
        geoId + 1,
        Sketcher::PointPos::start,  // NOLINT
        geoId + 5,
        Sketcher::PointPos::end
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Tangent,
        geoId + 1,
        Sketcher::PointPos::end,  // NOLINT
        geoId + 6,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Tangent,
        geoId + 2,
        Sketcher::PointPos::start,  // NOLINT
        geoId + 6,
        Sketcher::PointPos::end
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Tangent,
        geoId + 2,
        Sketcher::PointPos::end,  // NOLINT
        geoId + 7,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Tangent,
        geoId + 3,
        Sketcher::PointPos::start,  // NOLINT
        geoId + 7,
        Sketcher::PointPos::end
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Tangent,
        geoId + 3,
        Sketcher::PointPos::end,  // NOLINT
        geoId + 4,
        Sketcher::PointPos::start
    );  // NOLINT
}

void DrawSketchHandlerRectangle::addArcEqualities()
{
    addToShapeConstraints(Sketcher::Equal, firstCurve + 4, Sketcher::PointPos::none, firstCurve + 5);  // NOLINT
    addToShapeConstraints(Sketcher::Equal, firstCurve + 5, Sketcher::PointPos::none, firstCurve + 6);  // NOLINT
    addToShapeConstraints(Sketcher::Equal, firstCurve + 6, Sketcher::PointPos::none, firstCurve + 7);  // NOLINT
}

void DrawSketchHandlerRectangle::addRectangleCoincidences(int geoId)
{
    addToShapeConstraints(
        Sketcher::Coincident,
        geoId,
        Sketcher::PointPos::end,
        geoId + 1,
        Sketcher::PointPos::start
    );
    addToShapeConstraints(
        Sketcher::Coincident,
        geoId + 1,
        Sketcher::PointPos::end,
        geoId + 2,
        Sketcher::PointPos::start
    );
    addToShapeConstraints(
        Sketcher::Coincident,
        geoId + 2,
        Sketcher::PointPos::end,
        geoId + 3,
        Sketcher::PointPos::start
    );
    addToShapeConstraints(
        Sketcher::Coincident,
        geoId + 3,
        Sketcher::PointPos::end,
        geoId,
        Sketcher::PointPos::start
    );
}

void DrawSketchHandlerRectangle::addAlignmentConstraints()
{
    Sketcher::ConstraintType typeA = Sketcher::Horizontal;
    Sketcher::ConstraintType typeB = Sketcher::Vertical;
    if (Base::sgn(corner3.x - corner1.x) * Base::sgn(corner3.y - corner1.y) < 0) {
        typeA = Sketcher::Vertical;
        typeB = Sketcher::Horizontal;
    }

    if (fabs(angle) < Precision::Confusion() || mode() == Mode::Diagonal
        || mode() == Mode::CenterAndCorner) {
        addToShapeConstraints(typeA, firstCurve);
        addToShapeConstraints(typeA, firstCurve + 2);
        addToShapeConstraints(typeB, firstCurve + 1);
        addToShapeConstraints(typeB, firstCurve + 3);
    }
    else {
        addToShapeConstraints(Sketcher::Parallel, firstCurve, Sketcher::PointPos::none, firstCurve + 2);
        addToShapeConstraints(
            Sketcher::Parallel,
            firstCurve + 1,
            Sketcher::PointPos::none,
            firstCurve + 3
        );
        if (fabs(angle123 - std::numbers::pi / 2) < Precision::Confusion()) {
            addToShapeConstraints(
                Sketcher::Perpendicular,
                firstCurve,
                Sketcher::PointPos::none,
                firstCurve + 1
            );
        }
    }
}

void DrawSketchHandlerRectangle::addFrameAlignmentConstraints(int geoId, bool addLast)
{
    Sketcher::ConstraintType typeA = Sketcher::Horizontal;
    Sketcher::ConstraintType typeB = Sketcher::Vertical;
    if (Base::sgn(corner3.x - corner1.x) * Base::sgn(corner3.y - corner1.y) < 0) {
        typeA = Sketcher::Vertical;
        typeB = Sketcher::Horizontal;
    }

    if (fabs(angle) < Precision::Confusion() || mode() == Mode::Diagonal
        || mode() == Mode::CenterAndCorner) {
        addToShapeConstraints(typeA, geoId);
        addToShapeConstraints(typeA, geoId + 2);
        addToShapeConstraints(typeB, geoId + 1);
        if (addLast) {
            addToShapeConstraints(typeB, geoId + 3);
        }
    }
    else {
        addToShapeConstraints(Sketcher::Parallel, geoId, Sketcher::PointPos::none, geoId + 2);
        addToShapeConstraints(Sketcher::Parallel, geoId + 1, Sketcher::PointPos::none, geoId + 3);
        addToShapeConstraints(Sketcher::Parallel, firstCurve, Sketcher::PointPos::none, geoId);
        if (addLast) {
            addToShapeConstraints(Sketcher::Parallel, firstCurve + 1, Sketcher::PointPos::none, geoId + 1);
        }
    }
}

void DrawSketchHandlerRectangle::finishRectangleCreation(bool thicknessNotZero)
{
    addRectangleCoincidences(firstCurve);
    addAlignmentConstraints();

    if (thicknessNotZero) {
        finishRectangleFrameCreation();
    }

    if (mode() == Mode::CenterAndCorner || mode() == Mode::CenterAnd3Points) {
        finishCenteredRectangleCreation(thicknessNotZero);
    }
}

void DrawSketchHandlerRectangle::finishRectangleFrameCreation()
{
    addRectangleCoincidences(firstCurve + 4);      // NOLINT
    addFrameAlignmentConstraints(firstCurve + 4);  // NOLINT
    addRectangleFrameConstructionLines();
}

void DrawSketchHandlerRectangle::addRectangleFrameConstructionLines()
{
    addLineToShapeGeometry(
        Base::Vector3d(corner1.x, corner1.y, 0.),
        Base::Vector3d(frameCorner1.x, frameCorner1.y, 0.),
        true
    );
    addLineToShapeGeometry(
        Base::Vector3d(corner2.x, corner2.y, 0.),
        Base::Vector3d(frameCorner2.x, frameCorner2.y, 0.),
        true
    );
    addLineToShapeGeometry(
        Base::Vector3d(corner3.x, corner3.y, 0.),
        Base::Vector3d(frameCorner3.x, frameCorner3.y, 0.),
        true
    );
    addLineToShapeGeometry(
        Base::Vector3d(corner4.x, corner4.y, 0.),
        Base::Vector3d(frameCorner4.x, frameCorner4.y, 0.),
        true
    );

    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 8,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve,
        Sketcher::PointPos::start
    );
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 8,
        Sketcher::PointPos::end,  // NOLINT
        firstCurve + 4,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 9,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 1,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 9,
        Sketcher::PointPos::end,  // NOLINT
        firstCurve + 5,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 10,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 2,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 10,
        Sketcher::PointPos::end,  // NOLINT
        firstCurve + 6,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 11,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve + 3,
        Sketcher::PointPos::start
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Coincident,
        firstCurve + 11,
        Sketcher::PointPos::end,  // NOLINT
        firstCurve + 7,
        Sketcher::PointPos::start
    );  // NOLINT

    addToShapeConstraints(
        Sketcher::Perpendicular,
        firstCurve + 8,
        Sketcher::PointPos::none,
        firstCurve + 9
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Perpendicular,
        firstCurve + 9,
        Sketcher::PointPos::none,
        firstCurve + 10
    );  // NOLINT
    addToShapeConstraints(
        Sketcher::Perpendicular,
        firstCurve + 10,
        Sketcher::PointPos::none,
        firstCurve + 11
    );  // NOLINT
}

void DrawSketchHandlerRectangle::finishCenteredRectangleCreation(bool thicknessNotZero)
{
    if (thicknessNotZero) {
        centerPointId = firstCurve + 12;  // NOLINT
    }
    else {
        centerPointId = firstCurve + 4;  // NOLINT
    }

    addPointToShapeGeometry(Base::Vector3d(center.x, center.y, 0.), true);
    addToShapeConstraints(
        Sketcher::Symmetric,
        firstCurve + 2,
        Sketcher::PointPos::start,  // NOLINT
        firstCurve,
        Sketcher::PointPos::start,
        centerPointId,
        Sketcher::PointPos::start
    );
}

// --- Calculation helpers ---

int DrawSketchHandlerRectangle::getPointSideOfVector(
    Base::Vector2d pointToCheck,
    Base::Vector2d separatingVector,
    Base::Vector2d pointOnVector
)
{
    Base::Vector2d secondPointOnVec = pointOnVector + separatingVector;
    double d = (pointToCheck.x - pointOnVector.x) * (secondPointOnVec.y - pointOnVector.y)
        - (pointToCheck.y - pointOnVector.y) * (secondPointOnVec.x - pointOnVector.x);
    if (abs(d) < Precision::Confusion()) {
        return 0;
    }
    else if (d < 0) {
        return -1;
    }
    else {
        return 1;
    }
}

void DrawSketchHandlerRectangle::calculateRadius(Base::Vector2d onSketchPos)
{
    Base::Vector2d u = (corner2 - corner1) / (corner2 - corner1).Length();
    Base::Vector2d v = (corner4 - corner1) / (corner4 - corner1).Length();
    Base::Vector2d e = onSketchPos - corner1;
    double du = (v.y * e.x - v.x * e.y) / (u.x * v.y - u.y * v.x);
    double dv = (-u.y * e.x + u.x * e.y) / (u.x * v.y - u.y * v.x);

    if (-Precision::Confusion() < du && du < 0) {
        du = 0.0;
    }
    if (-Precision::Confusion() < dv && dv < 0) {
        dv = 0.0;
    }

    if (du < 0.0 || du > length || dv < 0.0 || dv > width) {
        radius = 0.;
    }
    else {
        if (du < length - du && dv < width - dv) {
            radius = (du + dv
                      + std::max(
                          2 * sqrt(du * dv) * sin(angle412 / 2),
                          -2 * sqrt(du * dv) * sin(angle412 / 2)
                      ))
                * tan(angle412 / 2);
        }
        else if (du > length - du && dv < width - dv) {
            du = length - du;
            radius = (du + dv
                      + std::max(
                          2 * sqrt(du * dv) * sin(angle123 / 2),
                          -2 * sqrt(du * dv) * sin(angle123 / 2)
                      ))
                * tan(angle123 / 2);
        }
        else if (du < length - du && dv > width - dv) {
            dv = width - dv;
            radius = (du + dv
                      + std::max(
                          2 * sqrt(du * dv) * sin(angle123 / 2),
                          -2 * sqrt(du * dv) * sin(angle123 / 2)
                      ))
                * tan(angle123 / 2);
        }
        else {
            du = length - du;
            dv = width - dv;
            radius = (du + dv
                      + std::max(
                          2 * sqrt(du * dv) * sin(angle412 / 2),
                          -2 * sqrt(du * dv) * sin(angle412 / 2)
                      ))
                * tan(angle412 / 2);
        }
        radius = std::min(
            radius,
            std::min(length * 0.999, width * 0.999)  // NOLINT
                / (cos(angle412 / 2) / sqrt(1 - cos(angle412 / 2) * cos(angle412 / 2))
                   + cos(angle123 / 2) / sqrt(1 - cos(angle123 / 2) * cos(angle123 / 2)))
        );
    }
}

void DrawSketchHandlerRectangle::calculateThickness(Base::Vector2d onSketchPos)
{
    Base::Vector2d u = (corner2 - corner1) / (corner2 - corner1).Length();
    Base::Vector2d v = (corner4 - corner1) / (corner4 - corner1).Length();
    Base::Vector2d e = onSketchPos - corner1;
    double obliqueThickness = 0.;
    double du = (v.y * e.x - v.x * e.y) / (u.x * v.y - u.y * v.x);
    double dv = (-u.y * e.x + u.x * e.y) / (u.x * v.y - u.y * v.x);
    if (du > 0 && du < length && !(dv > 0 && dv < width)) {
        obliqueThickness = std::min(fabs(dv), fabs(width - dv));
    }
    else if (dv > 0 && dv < width && !(du > 0 && du < length)) {
        obliqueThickness = std::min(fabs(du), fabs(length - du));
    }
    else if (du > 0 && du < length && dv > 0 && dv < width) {
        obliqueThickness
            = -std::min(std::min(fabs(du), fabs(length - du)), std::min(fabs(dv), fabs(width - dv)));
    }
    else {
        obliqueThickness
            = std::max(std::min(fabs(du), fabs(length - du)), std::min(fabs(dv), fabs(width - dv)));
    }

    frameCorner1 = corner1 - u * obliqueThickness - v * obliqueThickness;
    frameCorner2 = corner2 + u * obliqueThickness - v * obliqueThickness;
    frameCorner3 = corner3 + u * obliqueThickness + v * obliqueThickness;
    frameCorner4 = corner4 - u * obliqueThickness + v * obliqueThickness;

    thickness = obliqueThickness * sin(angle412);
}

bool DrawSketchHandlerRectangle::updateRectangleMetrics()
{
    Base::Vector2d vecL = corner2 - corner1;
    Base::Vector2d vecW = corner4 - corner1;

    length = vecL.Length();
    width = vecW.Length();
    angle = vecL.Angle();

    auto isFinite = [](const Base::Vector2d& point) {
        return std::isfinite(point.x) && std::isfinite(point.y);
    };
    auto hasNonDegenerateAngle = [](double angle) {
        return std::isfinite(angle) && fmod(fabs(angle), std::numbers::pi) >= Precision::Confusion();
    };

    return isFinite(corner1) && isFinite(corner2) && isFinite(corner3) && isFinite(corner4)
        && std::isfinite(length) && std::isfinite(width) && std::isfinite(angle)
        && length >= Precision::Confusion() && width >= Precision::Confusion()
        && hasNonDegenerateAngle(angle123) && hasNonDegenerateAngle(angle412);
}
