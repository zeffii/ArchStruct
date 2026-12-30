// The plain Windows look: grey panels, white boxes, thin frames, pale blue for what is pointed at or chosen.
#pragma once
#include "core/model.h"
#include "imgui.h"

namespace archstruct::theme {

constexpr Colour kPaperColour{238, 236, 229};   // drawings sit on this rather than on pure white
constexpr ImU32 kPaper = IM_COL32(238, 236, 229, 255);
constexpr ImU32 kFrame = IM_COL32(172, 172, 172, 255);
constexpr ImU32 kText = IM_COL32(20, 20, 20, 255);
constexpr ImU32 kSoftText = IM_COL32(95, 95, 95, 255);
constexpr ImU32 kChosen = IM_COL32(0, 103, 192, 255);
constexpr ImU32 kWarning = IM_COL32(176, 74, 0, 255);
constexpr ImU32 kRangeColours[] = {IM_COL32(40, 110, 180, 255), IM_COL32(200, 60, 30, 255), IM_COL32(40, 130, 70, 255), IM_COL32(120, 110, 90, 255)};

void apply(float scale);

}  // namespace archstruct::theme
