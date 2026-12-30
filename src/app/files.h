// New, Open, Save and Save As, with the question about unsaved changes in between where needed.
#pragma once
#include <functional>
#include <string>

struct SDL_Window;

namespace archstruct {
struct App;

class Files {
 public:
  explicit Files(SDL_Window* window) : window_(window) {}

  void newProject(App& app);
  void open(App& app);                              // asks which file
  void openPath(App& app, const std::string& path); // a file dropped on the window or named on the command line
  void save(App& app, bool as = false);
  void quit(App& app);

  void update(App& app);                            // every frame: dialogs, messages, and the window's title
  bool unsaved(const App& app) const;

 private:
  void unlessUnsaved(App& app, std::function<void()> next);
  void askWhere(bool saving);
  bool writeTo(App& app, const std::string& path);
  void load(App& app, const std::string& path);

  SDL_Window* window_;
  std::string path_, title_, message_;
  int savedVersion_ = 1;                            // of the history, when it was last the same as the file
  std::function<void()> next_;                      // waits for the answer about unsaved changes
  bool askUnsaved_ = false, showMessage_ = false;
};

}  // namespace archstruct
