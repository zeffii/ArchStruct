// What a new project holds: materials and common buildups (stand-ins until real ones are supplied), levels and views.
#pragma once
#include "core/model.h"

namespace archstruct {
Model emptyProject();
Model demoHouse();   // emptyProject plus a small two-storey house
Id buildupNamed(const Model& m, const std::string& name);
}  // namespace archstruct
