// SPDX-License-Identifier: LGPL-2.1-or-later

/***************************************************************************
 *   Copyright (c) 2022 Abdullah Tahiri <abdullah.tahiri.yo@gmail.com>     *
 *                                                                         *
 *   This file is part of the FreeCAD CAx development system.              *
 *                                                                         *
 *   This library is free software; you can redistribute it and/or         *
 *   modify it under the terms of the GNU Library General Public           *
 *   License as published by the Free Software Foundation; either          *
 *   version 2 of the License, or (at your option) any later version.      *
 *                                                                         *
 *   This library  is distributed in the hope that it will be useful,      *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU Library General Public License for more details.                  *
 *                                                                         *
 *   You should have received a copy of the GNU Library General Public     *
 *   License along with this library; see the file COPYING.LIB. If not,    *
 *   write to the Free Software Foundation, Inc., 59 Temple Place,         *
 *   Suite 330, Boston, MA  02111-1307, USA                                *
 *                                                                         *
 ***************************************************************************/

#pragma once

#include "SketchToolHandler.h"

namespace SketcherGui
{

class DrawSketchHandlerRectangle: public SketchToolHandler
{
    Q_DECLARE_TR_FUNCTIONS(SketcherGui::DrawSketchHandlerRectangle)

public:
    explicit DrawSketchHandlerRectangle(
        int initialMode = 0,
        bool roundcorners = false,
        bool frame = false
    );
    ~DrawSketchHandlerRectangle() override = default;

private:
    // --- Pure virtuals ---
    const ToolSchema& getSchema() const override;
    Gui::HintTable<HintState> getToolHintSchema() const override;
    void updateDataAndDrawToPosition(Base::Vector2d onSketchPos) override;
    void executeCommands() override;
    void createAutoConstraints() override;
    void enforceOVP(Base::Vector2d& onSketchPos) override;
    void adaptOVP(Base::Vector2d onSketchPos) override;

    // --- Optional overrides ---
    void addOVPConstraints() override;
    bool canGoToNextPhase() override;
    void createShape(bool onlyeditoutline) override;
    void configureWidget() override;
    void onReset() override;
    void angleSnappingControl() override;
    bool isPhaseActive(int phase) const override;
    void adaptDrawingToCheckboxChange(int index, bool value) override;
    void onToolKeyPressed(bool pressed, int key) override;

    // --- Cursor override ---
    QString getCrosshairCursorSVGName() const override;

    // --- Geometry helpers ---
    void createFirstRectangleGeometries(Base::Vector2d vecL, Base::Vector2d vecW, double L1, double L2);
    void createFirstRectangleLines(Base::Vector2d vecL, Base::Vector2d vecW, double L1, double L2);
    void createFirstRectangleFillets(Base::Vector2d vecL, Base::Vector2d vecW, double L1, double L2);
    void createSecondRectangleGeometries(Base::Vector2d vecL, Base::Vector2d vecW, double L1, double L2);

    // --- Constraint helpers ---
    void finishOblongCreation(bool thicknessNotZero, bool negThicknessEqualRadius);
    void finishOblongFrameCase1();
    void finishOblongFrameCase2();
    void finishOblongFrameCase3();
    void finishOblongThreePoints(bool thicknessNotZero, bool negThicknessEqualRadius);
    void finishOblongCenterAnd3Points(bool thicknessNotZero, bool negThicknessEqualRadius);
    void finishOblongCenterAndCorner(bool thicknessNotZero, bool negThicknessEqualRadius);
    void finishOblongDiagonal(bool thicknessNotZero, bool negThicknessEqualRadius);
    void addTangentCoincidences(int geoId);
    void addArcEqualities();
    void addRectangleCoincidences(int geoId);
    void addAlignmentConstraints();
    void addFrameAlignmentConstraints(int geoId, bool addLast = true);
    void finishRectangleCreation(bool thicknessNotZero);
    void finishRectangleFrameCreation();
    void addRectangleFrameConstructionLines();
    void finishCenteredRectangleCreation(bool thicknessNotZero);

    // --- Calculation helpers ---
    void calculateRadius(Base::Vector2d onSketchPos);
    void calculateThickness(Base::Vector2d onSketchPos);
    bool updateRectangleMetrics();
    int getPointSideOfVector(
        Base::Vector2d pointToCheck,
        Base::Vector2d separatingVector,
        Base::Vector2d pointOnVector
    );

    // --- Data members ---
    Base::Vector2d center, corner1, corner2, corner3, corner4;
    Base::Vector2d frameCorner1, frameCorner2, frameCorner3, frameCorner4;
    Base::Vector2d corner2Initial;
    Base::Vector3d center1, center2, center3, center4;

    bool roundCorners = false;
    bool makeFrame = false;
    bool cornersReversed = false;

    double radius = 0.0;
    double length = 0.0;
    double width = 0.0;
    double thickness = 0.0;
    double radiusFrame = 0.0;
    double angle = 0.0;
    double angle123 = 0.0;
    double angle412 = 0.0;

    int firstCurve = Sketcher::GeoEnum::GeoUndef;
    int constructionPointOneId = Sketcher::GeoEnum::GeoUndef;
    int constructionPointTwoId = Sketcher::GeoEnum::GeoUndef;
    int constructionPointThreeId = Sketcher::GeoEnum::GeoUndef;
    int centerPointId = Sketcher::GeoEnum::GeoUndef;
    int side = 0;

    int lengthSign = 0;
    int widthSign = 0;
};

}  // namespace SketcherGui
