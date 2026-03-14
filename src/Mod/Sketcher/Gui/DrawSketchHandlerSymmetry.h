// SPDX-License-Identifier: LGPL-2.1-or-later

/***************************************************************************
 *   Copyright (c) 2022 Boyer Pierre-Louis <pierrelouis.boyer@gmail.com>   *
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

class DrawSketchHandlerSymmetry: public SketchToolHandler
{
    Q_DECLARE_TR_FUNCTIONS(SketcherGui::DrawSketchHandlerSymmetry)

public:
    explicit DrawSketchHandlerSymmetry(std::vector<int> listOfGeoIds);
    ~DrawSketchHandlerSymmetry() override = default;

private:
    const ToolSchema& getSchema() const override;
    Gui::HintTable<HintState> getToolHintSchema() const override;
    void updateDataAndDrawToPosition(Base::Vector2d onSketchPos) override;
    void executeCommands() override;
    void createAutoConstraints() override;
    void enforceOVP(Base::Vector2d& onSketchPos) override;
    void adaptOVP(Base::Vector2d onSketchPos) override;
    void adaptDrawingToCheckboxChange(int index, bool value) override;
    bool canGoToNextPhase() override;
    bool isWidgetVisible() const override;
    void configureWidget() override;
    void createShape(bool onlyeditoutline) override;
    void onToolKeyPressed(bool pressed, int key) override;

    void deleteOriginalGeos();

    std::vector<int> listOfGeoIds;
    int refGeoId = Sketcher::GeoEnum::GeoUndef;
    Sketcher::PointPos refPosId = Sketcher::PointPos::none;
    bool deleteOriginal = false;
    bool createSymConstraints = true;
};

}  // namespace SketcherGui
