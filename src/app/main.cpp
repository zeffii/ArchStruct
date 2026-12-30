// Opens the window and runs it. The app only redraws when something happens, so it costs nothing while it sits idle.
#include "app/app.h"
#include "app/theme.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>

static int failed(const char* what) {
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ArchStruct could not start", (std::string(what) + "\n" + SDL_GetError()).c_str(), nullptr);
  return 1;
}

int main(int count, char** arguments) {
  if (!SDL_Init(SDL_INIT_VIDEO)) return failed("No video.");
  const float scale = std::max(1.0f, SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()));
  SDL_Rect screen{0, 0, 1600, 950};
  SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &screen);
  SDL_Window* window = SDL_CreateWindow("ArchStruct", std::min(static_cast<int>(1600 * scale), screen.w), std::min(static_cast<int>(950 * scale), screen.h),
                                        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window) return failed("No window.");
  SDL_GPUDevice* device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);   // Vulkan
  if (!device) return failed("No Vulkan graphics driver was found.");
  if (!SDL_ClaimWindowForGPUDevice(device, window)) return failed("The window can't be drawn to.");

  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  io.ConfigWindowsMoveFromTitleBarOnly = true;
  io.IniFilename = "archstruct.ini";
  archstruct::theme::apply(scale);
  ImGui_ImplSDL3_InitForSDLGPU(window);
  ImGui_ImplSDLGPU3_InitInfo info;
  info.Device = device;
  info.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(device, window);
  ImGui_ImplSDLGPU3_Init(&info);

  int result = 0;
  {
    archstruct::App app(window);
    if (count > 1) app.files.openPath(app, arguments[1]);   // "Open with" in Explorer
    if (!app.view3d.create(device)) result = failed("The 3D view could not be set up.");
    int framesToDraw = 5;
    while (!app.quit && !result) {
      SDL_Event event;
      bool got = framesToDraw > 0 ? SDL_PollEvent(&event) : SDL_WaitEventTimeout(&event, 500);
      if (!got && framesToDraw <= 0) framesToDraw = 1;   // now and then anyway, for the blinking caret
      for (; got; got = SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT) app.files.quit(app);
        if (event.type == SDL_EVENT_DROP_FILE) app.files.openPath(app, event.drop.data);
        framesToDraw = 4;   // ImGui needs a few frames to settle after a change
      }
      if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
        SDL_Delay(50);
        continue;
      }
      --framesToDraw;

      ImGui_ImplSDLGPU3_NewFrame();
      ImGui_ImplSDL3_NewFrame();
      ImGui::NewFrame();
      archstruct::drawApp(app);
      ImGui::Render();

      SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
      SDL_GPUTexture* screenTexture = nullptr;
      SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screenTexture, nullptr, nullptr);
      if (screenTexture) {
        app.view3d.render(commands);
        ImDrawData* data = ImGui::GetDrawData();
        ImGui_ImplSDLGPU3_PrepareDrawData(data, commands);
        SDL_GPUColorTargetInfo target{};
        target.texture = screenTexture;
        target.clear_color = {0.94f, 0.94f, 0.94f, 1};
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, nullptr);
        ImGui_ImplSDLGPU3_RenderDrawData(data, commands, pass);
        SDL_EndGPURenderPass(pass);
      }
      SDL_SubmitGPUCommandBuffer(commands);
    }
    SDL_WaitForGPUIdle(device);
    app.view3d.destroy();
  }
  ImGui_ImplSDL3_Shutdown();
  ImGui_ImplSDLGPU3_Shutdown();
  ImGui::DestroyContext();
  SDL_ReleaseWindowFromGPUDevice(device, window);
  SDL_DestroyGPUDevice(device);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return result;
}
