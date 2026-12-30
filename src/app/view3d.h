// The 3D view: the building's solids as shaded faces with dark edges, drawn by SDL's GPU API into a picture that
// ImGui shows in a window.   middle or left drag: orbit    shift + middle, or right drag: pan    wheel: zoom    F: fit
#pragma once
#include "core/solids.h"
#include <SDL3/SDL_gpu.h>
#include <limits>

namespace archstruct {

class View3D {
 public:
  bool create(SDL_GPUDevice* device);
  void destroy();

  void setBuilding(const Model& m, const Building& b, double clipHeight);   // everything above clipHeight is cut away
  // The picture at this size (in pixels); it is drawn by render(), which runs before ImGui's own drawing.
  SDL_GPUTexture* picture(int width, int height);
  void render(SDL_GPUCommandBuffer* commands);

  void orbit(float dx, float dy);
  void pan(float dx, float dy);
  void zoom(float steps);
  void fit();
  void refit() { fitted_ = false; }   // at the next building

  int version = 0;             // of the model that was last given to setBuilding
  double clipHeight = std::numeric_limits<double>::infinity();

 private:
  struct Vertex { float x, y, z, nx, ny, nz; unsigned char r, g, b, a; };
  SDL_GPUGraphicsPipeline* pipeline(SDL_GPUPrimitiveType type, SDL_GPUShader* vertex, SDL_GPUShader* fragment);
  void upload(SDL_GPUCommandBuffer* commands);
  void releasePictures();

  SDL_GPUDevice* device_ = nullptr;
  SDL_GPUGraphicsPipeline *faces_ = nullptr, *edges_ = nullptr;
  SDL_GPUBuffer* buffer_ = nullptr;
  SDL_GPUTexture *colour_ = nullptr, *smooth_ = nullptr, *depth_ = nullptr;
  SDL_GPUTextureFormat depthFormat_ = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
  SDL_GPUSampleCount samples_ = SDL_GPU_SAMPLECOUNT_4;
  int width_ = 0, height_ = 0;
  std::vector<Vertex> vertices_;   // faces first, then edges
  Uint32 faceCount_ = 0, edgeCount_ = 0, capacity_ = 0;
  bool changed_ = false, wanted_ = false, fitted_ = false;
  float low_[3] = {0, 0, 0}, high_[3] = {1, 1, 1};
  float yaw_ = -2.15f, pitch_ = 0.5f, distance_ = 20, target_[3] = {0, 0, 0};   // metres and radians
};

}  // namespace archstruct
