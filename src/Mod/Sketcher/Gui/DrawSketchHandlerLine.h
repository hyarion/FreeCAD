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

class DrawSketchHandlerLine: public SketchToolHandler
{
    Q_DECLARE_TR_FUNCTIONS(SketcherGui::DrawSketchHandlerLine)

public:
    explicit DrawSketchHandlerLine(int initialMode = 0);
    ~DrawSketchHandlerLine() override = default;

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
    void onReset() override;
    void createShape(bool onlyeditoutline) override;
    bool getStartPointOfCurrentSegment(Base::Vector2d& point) const override;

    Base::Vector2d startPoint, endPoint;
    double length = 0.0;

    int lengthSign = 0;
    int widthSign = 0;
    Base::Vector2d capturedDirection {0.0, 0.0};
};

}  // namespace SketcherGui
