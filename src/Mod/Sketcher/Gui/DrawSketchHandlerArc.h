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

class DrawSketchHandlerArc: public SketchToolHandler
{
    Q_DECLARE_TR_FUNCTIONS(SketcherGui::DrawSketchHandlerArc)

public:
    explicit DrawSketchHandlerArc(int initialMode = 0);
    ~DrawSketchHandlerArc() override = default;

private:
    const ToolSchema& getSchema() const override;
    Gui::HintTable<HintState> getToolHintSchema() const override;
    void updateDataAndDrawToPosition(Base::Vector2d onSketchPos) override;
    void executeCommands() override;
    void createAutoConstraints() override;
    void enforceOVP(Base::Vector2d& onSketchPos) override;
    void adaptOVP(Base::Vector2d onSketchPos) override;
    void addOVPConstraints() override;
    bool canGoToNextPhase() override;
    void angleSnappingControl() override;
    void createShape(bool onlyeditoutline) override;

    Base::Vector2d centerPoint, firstPoint, secondPoint;
    double radius = 0.0;
    double startAngle = 0.0;
    double endAngle = 0.0;
    double arcAngle = 0.0;
    Sketcher::PointPos arcPos1 = Sketcher::PointPos::none;
    Sketcher::PointPos arcPos2 = Sketcher::PointPos::none;
};

}  // namespace SketcherGui
