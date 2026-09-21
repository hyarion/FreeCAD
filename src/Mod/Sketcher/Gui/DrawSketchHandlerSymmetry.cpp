// SPDX-License-Identifier: LGPL-2.1-or-later

#include "PreCompiled.h"

#include <map>
#include <sstream>

#include <Base/Console.h>
#include <Gui/CommandT.h>
#include <Gui/Notifications.h>

#include <Mod/Sketcher/App/SketchObject.h>

#include "DrawSketchHandlerSymmetry.h"
#include "SketcherToolDefaultWidget.h"
#include "Utils.h"

using namespace SketcherGui;

namespace
{

enum Checkbox
{
    DeleteOriginal,
    CreateSymConstraints
};

// clang-format off
#define CTX "DSH_Symmetry"

const ToolSchema symmetrySchema {
    .name = CTX,
    .widgetText = QT_TRANSLATE_NOOP(CTX, "Symmetry Parameters"),
    .icon = "Sketcher_Symmetry",
    .cursorSVG = "Sketcher_Pointer_Create_Symmetry",
    .widgetVisibility = ToolSchema::WidgetVisibility::Always,
    .continuousMode = false,
    .includeConstructionMethodCombobox = false,
    .modes = {
        {   // Mode 0: Default
            .name = "Default",
            .autoConstraintSlots = 0,
            .cursorSVG = {},
            .icon = "Sketcher_Symmetry",
            .phases = {
                {},  // Phase 0: pick the symmetry reference (no OVPs)
            },
            .widgetParams = {},
            .widgetCheckboxes = {
                {QT_TRANSLATE_NOOP(CTX, "Delete original geometries (U)"), false,
                 QT_TRANSLATE_NOOP(CTX, "Removes the original geometry and keeps only the mirrored result."),
                 {}, {}},
                {QT_TRANSLATE_NOOP(CTX, "Create symmetry constraints (J)"), true,
                 QT_TRANSLATE_NOOP(CTX, "Create symmetry constraints between the original and mirrored geometries"),
                 {}, {}},
            },
            .widgetComboboxes = {},
        },
    },
};

#undef CTX
// clang-format on
}  // namespace

// --- Construction ---

DrawSketchHandlerSymmetry::DrawSketchHandlerSymmetry(std::vector<int> listOfGeoIds)
    : listOfGeoIds(listOfGeoIds)
{}

// --- Schema ---

const ToolSchema& DrawSketchHandlerSymmetry::getSchema() const
{
    return symmetrySchema;
}

// --- Input hints ---

Gui::HintTable<SketchToolHandler::HintState> DrawSketchHandlerSymmetry::getToolHintSchema() const
{
    using enum Gui::InputHint::UserInput;
    return {
        {.state = {0, 0},
         .hints = {
             {tr("%1 pick axis, edge, or point", "Sketcher Symmetry: hint"), {MouseLeft}},
         }},
    };
}

// --- Drawing / data update ---

void DrawSketchHandlerSymmetry::updateDataAndDrawToPosition(Base::Vector2d onSketchPos)
{
    Q_UNUSED(onSketchPos);

    switch (phase()) {
        case 0: {
            int VtId = getPreselectPoint();
            int CrvId = getPreselectCurve();
            int CrsId = getPreselectCross();
            Sketcher::SketchObject* obj = sketchgui->getSketchObject();

            if (VtId >= 0) {  // Vertex
                obj->getGeoVertexIndex(VtId, refGeoId, refPosId);
            }
            else if (CrsId == 0) {  // RootPoint
                refGeoId = Sketcher::GeoEnum::RtPnt;
                refPosId = Sketcher::PointPos::start;
            }
            else if (CrsId == 1) {  // H_Axis
                refGeoId = Sketcher::GeoEnum::HAxis;
                refPosId = Sketcher::PointPos::none;
            }
            else if (CrsId == 2) {  // V_Axis
                refGeoId = Sketcher::GeoEnum::VAxis;
                refPosId = Sketcher::PointPos::none;
            }
            else if (
                (CrvId >= 0 || CrvId <= Sketcher::GeoEnum::RefExt)
                && Sketcher::isLineSegment(*obj->getGeometry(CrvId))
            ) {  // Curves
                refGeoId = CrvId;
                refPosId = Sketcher::PointPos::none;
            }
            else {
                refGeoId = Sketcher::GeoEnum::GeoUndef;
                refPosId = Sketcher::PointPos::none;
            }

            CreateAndDrawShapeGeometry();
        } break;
        default:
            break;
    }
}

// --- Command execution ---

void DrawSketchHandlerSymmetry::executeCommands()
{
    try {
        openCommand(QT_TRANSLATE_NOOP("Command", "Symmetry geometries"));

        Sketcher::SketchObject* obj = sketchgui->getSketchObject();
        createSymConstraints = !deleteOriginal && createSymConstraints;
        obj->addSymmetric(listOfGeoIds, refGeoId, refPosId, createSymConstraints);

        if (deleteOriginal) {
            deleteOriginalGeos();
        }
        tryAutoRecomputeIfNotSolve(obj);

        commitCommand();
    }
    catch (const Base::Exception& e) {
        e.reportException();
        Gui::NotifyError(
            sketchgui,
            QT_TRANSLATE_NOOP("Notifications", "Error"),
            QT_TRANSLATE_NOOP("Notifications", "Failed to create symmetry")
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

void DrawSketchHandlerSymmetry::deleteOriginalGeos()
{
    std::stringstream stream;
    for (size_t j = 0; j < listOfGeoIds.size() - 1; j++) {
        stream << listOfGeoIds[j] << ",";
    }
    stream << listOfGeoIds[listOfGeoIds.size() - 1];
    try {
        Gui::cmdAppObjectArgs(sketchgui->getObject(), "delGeometries([%s])", stream.str().c_str());
    }
    catch (const Base::Exception& e) {
        Base::Console().error("%s\n", e.what());
    }
}

// --- Auto-constraints / OVPs (none for this tool) ---

void DrawSketchHandlerSymmetry::createAutoConstraints()
{
    // none
}

void DrawSketchHandlerSymmetry::enforceOVP(Base::Vector2d& onSketchPos)
{
    Q_UNUSED(onSketchPos);
}

void DrawSketchHandlerSymmetry::adaptOVP(Base::Vector2d onSketchPos)
{
    Q_UNUSED(onSketchPos);
}

// --- Phase gating ---

bool DrawSketchHandlerSymmetry::canGoToNextPhase()
{
    // Prevent validation if no reference selected.
    return !(phase() == 0 && refGeoId == Sketcher::GeoEnum::GeoUndef);
}

// --- Widget ---

bool DrawSketchHandlerSymmetry::isWidgetVisible() const
{
    // The checkboxes are the only way to configure this tool, so show them regardless of the
    // on-view parameter visibility preference.
    return true;
}

void DrawSketchHandlerSymmetry::configureWidget()
{
    auto* widget = static_cast<SketcherToolDefaultWidget*>(toolwidget);
    if (!widget) {
        return;
    }

    widget->setCheckboxChecked(Checkbox::DeleteOriginal, deleteOriginal);
    widget->setCheckboxChecked(Checkbox::CreateSymConstraints, createSymConstraints);
}

void DrawSketchHandlerSymmetry::adaptDrawingToCheckboxChange(int index, bool value)
{
    auto* widget = static_cast<SketcherToolDefaultWidget*>(toolwidget);

    // The two options are mutually exclusive: symmetry constraints can't reference deleted
    // originals.
    switch (index) {
        case Checkbox::DeleteOriginal: {
            deleteOriginal = value;
            if (value && widget && widget->getCheckboxChecked(Checkbox::CreateSymConstraints)) {
                widget->setCheckboxChecked(Checkbox::CreateSymConstraints, false);
            }
        } break;
        case Checkbox::CreateSymConstraints: {
            createSymConstraints = value;
            if (value && widget && widget->getCheckboxChecked(Checkbox::DeleteOriginal)) {
                widget->setCheckboxChecked(Checkbox::DeleteOriginal, false);
            }
        } break;
        default:
            break;
    }
}

void DrawSketchHandlerSymmetry::onToolKeyPressed(bool pressed, int key)
{
    if (pressed || isEndPhase()) {
        return;
    }

    auto* widget = static_cast<SketcherToolDefaultWidget*>(toolwidget);
    if (!widget) {
        return;
    }
    if (key == SoKeyboardEvent::U) {
        widget->setCheckboxChecked(
            Checkbox::DeleteOriginal,
            !widget->getCheckboxChecked(Checkbox::DeleteOriginal)
        );
    }
    else if (key == SoKeyboardEvent::J) {
        widget->setCheckboxChecked(
            Checkbox::CreateSymConstraints,
            !widget->getCheckboxChecked(Checkbox::CreateSymConstraints)
        );
    }
}

// --- Shape creation (preview) ---

void DrawSketchHandlerSymmetry::createShape(bool onlyeditoutline)
{
    ShapeGeometry.clear();

    if (refGeoId == Sketcher::GeoEnum::GeoUndef) {
        return;
    }

    if (onlyeditoutline) {
        Sketcher::SketchObject* obj = sketchgui->getSketchObject();
        std::map<int, int> dummy1;
        std::map<int, bool> dummy2;
        std::vector<Part::Geometry*> symGeos
            = obj->getSymmetric(listOfGeoIds, dummy1, dummy2, refGeoId, refPosId);

        for (auto* geo : symGeos) {
            ShapeGeometry.emplace_back(geo);
        }
    }
}
