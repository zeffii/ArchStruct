// Undo and redo. Every edit goes through here with a name, from the mouse now and from Python later.
#pragma once
#include "core/model.h"
#include <functional>

namespace archstruct {

class History {
 public:
  explicit History(Model start) : model_(std::move(start)) {}

  const Model& model() const { return model_; }
  int version() const { return version_; }   // changes with every edit, so views know when to rebuild

  void edit(const std::string& name, const std::function<void(Model&)>& change);

  // A drag is many small changes but one undo step: begin, preview as often as needed, then finish or cancel.
  void beginDrag(const std::string& name);
  void preview(const std::function<void(Model&)>& change);   // starts from the model as it was at beginDrag
  void finishDrag();
  void cancelDrag();
  bool dragging() const { return drag_.has_value(); }

  bool canUndo() const { return !undo_.empty() && !dragging(); }
  bool canRedo() const { return !redo_.empty() && !dragging(); }
  std::string undoName() const { return undo_.empty() ? "" : undo_.back().name; }
  std::string redoName() const { return redo_.empty() ? "" : redo_.back().name; }
  void startWith(Model m);   // another project: nothing of the old one can be undone
  void undo();
  void redo();

 private:
  struct Step { std::string name; Model model; };
  Model model_;
  std::vector<Step> undo_, redo_;
  std::optional<Step> drag_;
  int version_ = 1;
};

}  // namespace archstruct
