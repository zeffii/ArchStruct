#include "app/files.h"
#include "app/app.h"
#include "core/ifc.h"
#include "core/starter_model.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <utility>

namespace archstruct {
namespace {

// Windows' file dialogs answer from another thread: the answer waits here until the next frame picks it up.
struct Answer { bool saving = false; std::string path; };
std::mutex answerLock;
std::optional<Answer> answer;

void SDLCALL chosen(void* saving, const char* const* files, int) {
  if (files && files[0]) {
    const std::lock_guard lock(answerLock);
    answer = Answer{saving != nullptr, files[0]};
  }
  SDL_Event wake{};
  wake.type = SDL_EVENT_USER;
  SDL_PushEvent(&wake);
}

// Paths are UTF-8 everywhere; this gets them to Windows whole, fadas included.
std::filesystem::path pathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }
std::string nameOf(const std::string& path) {
  const std::u8string name = pathOf(path).stem().u8string();
  return std::string(name.begin(), name.end());
}

}  // namespace

bool Files::unsaved(const App& app) const { return app.history.version() != savedVersion_; }

void Files::unlessUnsaved(App& app, std::function<void()> next) {
  app.setTool(Tool::Select);   // a wall half drawn is dropped, not saved
  if (!unsaved(app)) return next();
  next_ = std::move(next);
  askUnsaved_ = true;
}

void Files::newProject(App& app) {
  unlessUnsaved(app, [this, &app] {
    app.startWith(emptyProject());
    path_.clear();
    savedVersion_ = app.history.version();
  });
}

void Files::open(App& app) {
  unlessUnsaved(app, [this] { askWhere(false); });
}

void Files::openPath(App& app, const std::string& path) {
  unlessUnsaved(app, [this, &app, path] { load(app, path); });
}

void Files::quit(App& app) {
  unlessUnsaved(app, [&app] { app.quit = true; });
}

void Files::save(App& app, bool as) {
  app.setTool(Tool::Select);
  if (as || path_.empty()) askWhere(true);
  else writeTo(app, path_);
}

void Files::askWhere(bool saving) {
  static constexpr SDL_DialogFileFilter filters[] = {{"IFC project", "ifc"}};
  static char yes;   // any address will do: it only says which dialog this was
  if (saving) SDL_ShowSaveFileDialog(chosen, &yes, window_, filters, 1, path_.empty() ? nullptr : path_.c_str());
  else SDL_ShowOpenFileDialog(chosen, nullptr, window_, filters, 1, nullptr, false);
}

bool Files::writeTo(App& app, const std::string& path) {
  // Written beside the old file first and then swapped in, so a full disk or a crash can't cost the last good save.
  const std::filesystem::path to = pathOf(path), beside = pathOf(path + ".saving");
  Model m = app.model();
  if (m.name == "Untitled") m.name = nameOf(path);
  const std::string text = writeIfc(m, nameOf(path) + ".ifc");
  std::ofstream file(beside, std::ios::binary);
  file.write(text.data(), static_cast<std::streamsize>(text.size()));
  file.close();
  std::error_code error;
  if (file) std::filesystem::rename(beside, to, error);
  if (!file || error) {
    message_ = "Could not save " + path + (error ? "\n" + error.message() : "");
    showMessage_ = true;
    std::filesystem::remove(beside, error);
    return false;
  }
  path_ = path;
  savedVersion_ = app.history.version();
  return true;
}

void Files::load(App& app, const std::string& path) {
  std::ifstream file(pathOf(path), std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  ReadResult r = file ? readIfc(text) : ReadResult{{}, "The file can't be read.", {}};
  if (r.error.empty() && r.model.plans.empty()) r.error = "There are no plans in this file.";
  if (!r.error.empty()) {
    message_ = "Could not open " + path + "\n" + r.error;
    showMessage_ = true;
    return;
  }
  app.startWith(std::move(r.model));
  path_ = path;
  if (!r.leftOut.empty()) {   // saving over it would lose these, so the first save asks for a new name
    path_.clear();
    message_ = "Another program added things that ArchStruct can't show or keep yet:\n";
    for (const std::string& s : r.leftOut) message_ += "  " + s + "\n";
    message_ += "Your next save will ask for a new name, so they stay safe in this file.";
    showMessage_ = true;
  }
  savedVersion_ = app.history.version();
}

void Files::update(App& app) {
  std::optional<Answer> got;
  {
    const std::lock_guard lock(answerLock);
    got.swap(answer);
  }
  if (got && got->saving) {
    if (!got->path.ends_with(".ifc") && !got->path.ends_with(".IFC")) got->path += ".ifc";
    if (writeTo(app, got->path) && next_) std::exchange(next_, nullptr)();
  } else if (got) load(app, got->path);

  if (std::exchange(askUnsaved_, false)) ImGui::OpenPopup("Unsaved changes");
  const ImVec2 middle = ImGui::GetMainViewport()->GetCenter();
  constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
  ImGui::SetNextWindowPos(middle, ImGuiCond_Always, {0.5f, 0.5f});
  if (ImGui::BeginPopupModal("Unsaved changes", nullptr, flags)) {
    ImGui::Text("Save the changes to %s first?", path_.empty() ? app.model().name.c_str() : nameOf(path_).c_str());
    ImGui::Spacing();
    const ImVec2 size{ImGui::GetFontSize() * 6, 0};
    if (ImGui::Button("Save", size)) {
      ImGui::CloseCurrentPopup();
      if (path_.empty()) askWhere(true);   // next_ goes ahead once that is answered
      else if (writeTo(app, path_)) std::exchange(next_, nullptr)();
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't save", size)) {
      ImGui::CloseCurrentPopup();
      std::exchange(next_, nullptr)();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", size) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      ImGui::CloseCurrentPopup();
      next_ = nullptr;
    }
    ImGui::EndPopup();
  }

  if (showMessage_ && app.focusWindow.empty() && ImGui::GetFrameCount() > 3) {   // once the panels have settled
    ImGui::OpenPopup("ArchStruct");
    showMessage_ = false;
  }
  ImGui::SetNextWindowPos(middle, ImGuiCond_Always, {0.5f, 0.5f});
  if (ImGui::BeginPopupModal("ArchStruct", nullptr, flags)) {
    ImGui::TextUnformatted(message_.c_str());
    ImGui::Spacing();
    if (ImGui::Button("OK", {ImGui::GetFontSize() * 6, 0}) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }

  const std::string title = (path_.empty() ? app.model().name : nameOf(path_)) + (unsaved(app) ? " *" : "") + " - ArchStruct";
  if (title != title_) SDL_SetWindowTitle(window_, (title_ = title).c_str());
}

}  // namespace archstruct
