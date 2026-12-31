// The project file: IFC4. docs/IFC.md lists what is stored where.
#pragma once
#include "core/model.h"

namespace archstruct {

std::string writeIfc(const Model& m, const std::string& fileName);

struct ReadResult {
  Model model;
  std::string error;                  // empty when it worked
  std::vector<std::string> leftOut;   // things another program put in the file that a save from here would lose
};
ReadResult readIfc(std::string_view text);

// An IFC GlobalId (22 characters) worked out from a text: the same text always gives the same id.
std::string guidFrom(const std::string& seed);

// The names both sides use.
namespace ifc {
inline constexpr const char* kProject = "ArchStruct_Project";
inline constexpr const char* kMaterial = "ArchStruct_Material";
inline constexpr const char* kBuildup = "ArchStruct_Buildup";
inline constexpr const char* kPlan = "ArchStruct_Plan";
inline constexpr const char* kSection = "ArchStruct_Section";
inline constexpr const char* kPreset = "ArchStruct_ViewPreset";   // and a number, on the project
inline constexpr const char* kFrom[] = {"ThisLevel", "LevelAbove", "LevelBelow"};                                     // in the order of From
inline constexpr const char* kFunctions[] = {"LoadBearing", "Insulation", "Cavity", "Membrane", "Board", "Finish"};   // in the order of Function
inline constexpr const char* kHatches[] = {"None", "Diagonal", "Crossed", "Speckle", "Grain", "Solid"};               // in the order of Hatch
inline constexpr const char* kDetails[] = {"Coarse", "Medium", "Fine"};                                                  // in the order of Detail
}  // namespace ifc

}  // namespace archstruct
