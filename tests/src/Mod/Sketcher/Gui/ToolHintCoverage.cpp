// SPDX-License-Identifier: LGPL-2.1-or-later

#include <gtest/gtest.h>

#include <QApplication>

#include <set>

#include <Mod/Sketcher/Gui/DrawSketchHandlerArc.h>
#include <Mod/Sketcher/Gui/DrawSketchHandlerCircle.h>
#include <Mod/Sketcher/Gui/DrawSketchHandlerLine.h>
#include <Mod/Sketcher/Gui/DrawSketchHandlerPoint.h>
#include <Mod/Sketcher/Gui/DrawSketchHandlerPolygon.h>
#include <Mod/Sketcher/Gui/DrawSketchHandlerRectangle.h>
#include <Mod/Sketcher/Gui/DrawSketchHandlerSymmetry.h>

#include <src/App/InitApplication.h>

using namespace SketcherGui;

namespace
{

/// Extracts the set of (mode, phase) pairs from a ToolSchema.
std::set<std::pair<int, int>> schemaStates(const ToolSchema& schema)
{
    std::set<std::pair<int, int>> states;
    for (int m = 0; m < static_cast<int>(schema.modes.size()); ++m) {
        for (int p = 0; p < static_cast<int>(schema.modes[m].phases.size()); ++p) {
            states.emplace(m, p);
        }
    }
    return states;
}

/// Extracts the set of (mode, phase) pairs from a hint table.
std::set<std::pair<int, int>> hintStates(const Gui::HintTable<SketchToolHandler::HintState>& table)
{
    std::set<std::pair<int, int>> states;
    for (const auto& entry : table) {
        states.insert(entry.state);
    }
    return states;
}

/// Validates that every schema state has hints and every hint state exists in the schema.
void validateHintCoverage(SketchToolHandler& handler)
{
    auto schema = schemaStates(handler.getSchema());
    auto hints = hintStates(handler.getToolHintSchema());

    // Every schema (mode, phase) must have a hint entry
    for (const auto& [m, p] : schema) {
        EXPECT_TRUE(hints.contains({m, p}))
            << handler.getSchema().name << ": missing hint for mode=" << m << " phase=" << p;
    }

    // Every hint entry must correspond to a schema (mode, phase)
    for (const auto& [m, p] : hints) {
        EXPECT_TRUE(schema.contains({m, p}))
            << handler.getSchema().name << ": stale hint for mode=" << m << " phase=" << p;
    }
}

}  // namespace

class ToolHintCoverageTest: public ::testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        tests::initApplication();

        // QPixmap (used by ToolHandler's cursor members) requires a QGuiApplication.
        if (!QApplication::instance()) {
            static int argc = 1;
            static char arg0[] = "SketcherGui_tests_run";  // NOLINT
            static char* argv[] = {arg0};                  // NOLINT
            new QApplication(argc, argv);                  // NOLINT
        }
    }
};

TEST_F(ToolHintCoverageTest, PointHintsCoverSchema)  // NOLINT
{
    DrawSketchHandlerPoint handler;
    validateHintCoverage(handler);
}

TEST_F(ToolHintCoverageTest, LineHintsCoverSchema)  // NOLINT
{
    DrawSketchHandlerLine handler;
    validateHintCoverage(handler);
}

TEST_F(ToolHintCoverageTest, CircleHintsCoverSchema)  // NOLINT
{
    DrawSketchHandlerCircle handler;
    validateHintCoverage(handler);
}

TEST_F(ToolHintCoverageTest, ArcHintsCoverSchema)  // NOLINT
{
    DrawSketchHandlerArc handler;
    validateHintCoverage(handler);
}

TEST_F(ToolHintCoverageTest, PolygonHintsCoverSchema)  // NOLINT
{
    DrawSketchHandlerPolygon handler;
    validateHintCoverage(handler);
}

TEST_F(ToolHintCoverageTest, RectangleHintsCoverSchema)  // NOLINT
{
    DrawSketchHandlerRectangle handler;
    validateHintCoverage(handler);
}

TEST_F(ToolHintCoverageTest, SymmetryHintsCoverSchema)  // NOLINT
{
    DrawSketchHandlerSymmetry handler({});
    validateHintCoverage(handler);
}
