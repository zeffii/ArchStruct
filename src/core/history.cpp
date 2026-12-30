#include "core/history.h"

namespace archstruct {

void History::edit(const std::string& name, const std::function<void(Model&)>& change) {
  if (dragging()) finishDrag();
  undo_.push_back({name, model_});
  redo_.clear();
  change(model_);
  ++version_;
}

void History::beginDrag(const std::string& name) {
  if (dragging()) finishDrag();
  drag_ = Step{name, model_};
}
void History::preview(const std::function<void(Model&)>& change) {
  if (!dragging()) return;
  model_ = drag_->model;
  change(model_);
  ++version_;
}
void History::finishDrag() {
  if (!dragging()) return;
  undo_.push_back(std::move(*drag_));
  redo_.clear();
  drag_.reset();
}
void History::cancelDrag() {
  if (!dragging()) return;
  model_ = std::move(drag_->model);
  drag_.reset();
  ++version_;
}

void History::startWith(Model m) {
  model_ = std::move(m);
  undo_.clear(), redo_.clear(), drag_.reset();
  ++version_;
}

void History::undo() {
  if (!canUndo()) return;
  redo_.push_back({undo_.back().name, std::move(model_)});
  model_ = std::move(undo_.back().model);
  undo_.pop_back();
  ++version_;
}
void History::redo() {
  if (!canRedo()) return;
  undo_.push_back({redo_.back().name, std::move(model_)});
  model_ = std::move(redo_.back().model);
  redo_.pop_back();
  ++version_;
}

}  // namespace archstruct
