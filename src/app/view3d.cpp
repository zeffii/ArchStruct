#include "app/view3d.h"
#include "shaders/shaders.inc"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <map>
#include <set>

namespace archstruct {
namespace {

using Matrix = std::array<float, 16>;   // columns first, as the shader reads it

Matrix multiply(const Matrix& a, const Matrix& b) {
  Matrix r{};
  for (int c = 0; c < 4; ++c)
    for (int row = 0; row < 4; ++row)
      for (int k = 0; k < 4; ++k) r[static_cast<size_t>(c * 4 + row)] += a[static_cast<size_t>(k * 4 + row)] * b[static_cast<size_t>(c * 4 + k)];
  return r;
}

struct Vec3 { float x, y, z; };
Vec3 crossOf(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dotOf(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct CameraAxes { Vec3 right, up, back; };
CameraAxes axesOf(float yaw, float pitch) {
  const Vec3 back{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};   // from target to eye
  const Vec3 right{-std::sin(yaw), std::cos(yaw), 0};
  return {right, crossOf(back, right), back};
}

constexpr float kFieldOfView = 0.7f;

}  // namespace

SDL_GPUGraphicsPipeline* View3D::pipeline(SDL_GPUPrimitiveType type, SDL_GPUShader* vertex, SDL_GPUShader* fragment) {
  SDL_GPUVertexBufferDescription buffer{};
  buffer.pitch = sizeof(Vertex);
  buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
  SDL_GPUVertexAttribute attributes[3]{};
  attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, x)};
  attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, nx)};
  attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, r)};
  SDL_GPUColorTargetDescription target{};
  target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = vertex;
  info.fragment_shader = fragment;
  info.vertex_input_state = {&buffer, 1, attributes, 3};
  info.primitive_type = type;
  info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
  info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
  if (type == SDL_GPU_PRIMITIVETYPE_TRIANGLELIST) {   // push faces back a little, so the edges on them show
    info.rasterizer_state.enable_depth_bias = true;
    info.rasterizer_state.depth_bias_constant_factor = 1;
    info.rasterizer_state.depth_bias_slope_factor = 1.5f;
  }
  info.multisample_state.sample_count = samples_;
  info.depth_stencil_state.enable_depth_test = true;
  info.depth_stencil_state.enable_depth_write = true;
  info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
  info.target_info.color_target_descriptions = &target;
  info.target_info.num_color_targets = 1;
  info.target_info.has_depth_stencil_target = true;
  info.target_info.depth_stencil_format = depthFormat_;
  return SDL_CreateGPUGraphicsPipeline(device_, &info);
}

bool View3D::create(SDL_GPUDevice* device) {
  device_ = device;
  if (!SDL_GPUTextureSupportsFormat(device, depthFormat_, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) depthFormat_ = SDL_GPU_TEXTUREFORMAT_D24_UNORM;
  if (!SDL_GPUTextureSupportsSampleCount(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, samples_)) samples_ = SDL_GPU_SAMPLECOUNT_1;
  const auto shader = [&](const unsigned char* code, size_t size, SDL_GPUShaderStage stage) {
    SDL_GPUShaderCreateInfo info{};
    info.code = code;
    info.code_size = size;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = stage == SDL_GPU_SHADERSTAGE_VERTEX ? 1 : 0;
    return SDL_CreateGPUShader(device, &info);
  };
  SDL_GPUShader* vertex = shader(k_solid_vert, sizeof k_solid_vert, SDL_GPU_SHADERSTAGE_VERTEX);
  SDL_GPUShader* fragment = shader(k_solid_frag, sizeof k_solid_frag, SDL_GPU_SHADERSTAGE_FRAGMENT);
  if (vertex && fragment) {
    faces_ = pipeline(SDL_GPU_PRIMITIVETYPE_TRIANGLELIST, vertex, fragment);
    edges_ = pipeline(SDL_GPU_PRIMITIVETYPE_LINELIST, vertex, fragment);
  }
  SDL_ReleaseGPUShader(device, vertex);
  SDL_ReleaseGPUShader(device, fragment);
  return faces_ && edges_;
}

void View3D::releasePictures() {
  for (SDL_GPUTexture** t : {&colour_, &smooth_, &depth_}) {
    if (*t) SDL_ReleaseGPUTexture(device_, *t);
    *t = nullptr;
  }
}

void View3D::destroy() {
  if (!device_) return;
  releasePictures();
  if (buffer_) SDL_ReleaseGPUBuffer(device_, buffer_);
  if (faces_) SDL_ReleaseGPUGraphicsPipeline(device_, faces_);
  if (edges_) SDL_ReleaseGPUGraphicsPipeline(device_, edges_);
  device_ = nullptr;
}

void View3D::setBuilding(const Model& m, const Building& b, double clip) {
  clipHeight = clip;
  std::map<Id, std::vector<Solid>> byMaterial;
  for (const Solid& s : b.solids)
    if (s.bottom < clip) {
      byMaterial[s.material].push_back(s);
      byMaterial[s.material].back().top = std::min(s.top, clip);
    }

  std::vector<Vertex> faces, edges;
  const auto metres = [](double mm) { return static_cast<float>(mm / 1000); };
  const auto edge = [&](Vec2 p, double zp, Vec2 q, double zq) {
    for (const auto& [v, z] : {std::pair{p, zp}, std::pair{q, zq}}) edges.push_back({metres(v.x), metres(v.y), metres(z), 0, 0, 0, 45, 45, 48, 255});
  };
  for (const auto& [id, solids] : byMaterial) {
    const Material* material = find(m.materials, id);
    const Colour c = material ? material->colour : Colour{200, 200, 200};
    // Slice at every height where something of this material starts or stops, and merge what is in each slice.
    std::set<double> heightSet;
    for (const Solid& s : solids) heightSet.insert(s.bottom), heightSet.insert(s.top);
    const std::vector<double> heights(heightSet.begin(), heightSet.end());
    std::vector<Region> slices(heights.size() + 1);   // slices[i + 1] lies between heights[i] and heights[i + 1]
    for (size_t i = 0; i + 1 < heights.size(); ++i) {
      Region all;
      for (const Solid& s : solids)
        if (s.bottom <= heights[i] && s.top >= heights[i + 1]) all.insert(all.end(), s.region.begin(), s.region.end());
      if (!all.empty()) slices[i + 1] = unite(all);
    }
    const auto flat = [&](const Region& r, double z, float up) {
      for (const Vec2& p : trianglesOf(r)) faces.push_back({metres(p.x), metres(p.y), metres(z), 0, 0, up, c.r, c.g, c.b, 255});
      for (const auto& path : r)
        for (size_t i = 0; i < path.size(); ++i) {
          const auto &p = path[i], &q = path[(i + 1) % path.size()];
          edge({p.x, p.y}, z, {q.x, q.y}, z);
        }
    };
    for (size_t i = 0; i < heights.size(); ++i) {   // tops and undersides, only where the slice above or below doesn't cover them
      flat(subtract(slices[i], slices[i + 1]), heights[i], 1);
      flat(subtract(slices[i + 1], slices[i]), heights[i], -1);
    }
    for (size_t i = 0; i + 1 < heights.size(); ++i) {
      const double low = heights[i], high = heights[i + 1];
      for (const auto& path : slices[i + 1])
        for (size_t k = 0; k < path.size(); ++k) {
          const Vec2 p{path[k].x, path[k].y}, q{path[(k + 1) % path.size()].x, path[(k + 1) % path.size()].y};
          const auto& next = path[(k + 2) % path.size()];
          const Vec2 along = normalised(q - p), out = leftOf(along) * -1, turn = normalised(Vec2{next.x, next.y} - q);
          const auto corner = [&](Vec2 v, double z) {
            faces.push_back({metres(v.x), metres(v.y), metres(z), static_cast<float>(out.x), static_cast<float>(out.y), 0, c.r, c.g, c.b, 255});
          };
          corner(p, low), corner(q, low), corner(q, high), corner(p, low), corner(q, high), corner(p, high);
          if (dot(along, turn) < 0.97) edge(q, low, q, high);
        }
    }
  }
  faceCount_ = static_cast<Uint32>(faces.size());
  edgeCount_ = static_cast<Uint32>(edges.size());
  vertices_ = std::move(faces);
  vertices_.insert(vertices_.end(), edges.begin(), edges.end());
  changed_ = true;
  if (vertices_.empty()) return;
  for (int k = 0; k < 3; ++k) low_[k] = 1e9f, high_[k] = -1e9f;
  for (const Vertex& v : vertices_) {
    const float p[] = {v.x, v.y, v.z};
    for (int k = 0; k < 3; ++k) low_[k] = std::min(low_[k], p[k]), high_[k] = std::max(high_[k], p[k]);
  }
  if (!fitted_) fit();
}

void View3D::fit() {
  float half = 0;
  for (int k = 0; k < 3; ++k) {
    target_[k] = (low_[k] + high_[k]) / 2;
    half += (high_[k] - low_[k]) * (high_[k] - low_[k]) / 4;
  }
  distance_ = std::max(1.0f, std::sqrt(half) / std::sin(kFieldOfView / 2) * 0.86f);
  fitted_ = true;
}

void View3D::orbit(float dx, float dy) {
  yaw_ -= dx * 0.008f;
  pitch_ = std::clamp(pitch_ + dy * 0.008f, -1.55f, 1.55f);
}
void View3D::pan(float dx, float dy) {
  const CameraAxes a = axesOf(yaw_, pitch_);
  const float k = distance_ * std::tan(kFieldOfView / 2) * 2 / static_cast<float>(std::max(height_, 1));
  target_[0] += (-a.right.x * dx + a.up.x * dy) * k;
  target_[1] += (-a.right.y * dx + a.up.y * dy) * k;
  target_[2] += (-a.right.z * dx + a.up.z * dy) * k;
}
void View3D::zoom(float steps) { distance_ = std::clamp(distance_ * std::pow(0.87f, steps), 0.3f, 2000.0f); }

SDL_GPUTexture* View3D::picture(int width, int height) {
  wanted_ = true;
  if (width == width_ && height == height_ && colour_) return colour_;
  releasePictures();
  width_ = std::max(width, 1), height_ = std::max(height, 1);
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.width = static_cast<Uint32>(width_);
  info.height = static_cast<Uint32>(height_);
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.sample_count = SDL_GPU_SAMPLECOUNT_1;
  colour_ = SDL_CreateGPUTexture(device_, &info);
  info.sample_count = samples_;
  if (samples_ != SDL_GPU_SAMPLECOUNT_1) {
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    smooth_ = SDL_CreateGPUTexture(device_, &info);
  }
  info.format = depthFormat_;
  info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
  depth_ = SDL_CreateGPUTexture(device_, &info);
  return colour_;
}

void View3D::upload(SDL_GPUCommandBuffer* commands) {
  if (!changed_ || vertices_.empty()) return;
  const Uint32 bytes = static_cast<Uint32>(vertices_.size() * sizeof(Vertex));
  if (bytes > capacity_) {
    if (buffer_) SDL_ReleaseGPUBuffer(device_, buffer_);
    capacity_ = bytes + bytes / 2;
    SDL_GPUBufferCreateInfo info{};
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = capacity_;
    buffer_ = SDL_CreateGPUBuffer(device_, &info);
  }
  SDL_GPUTransferBufferCreateInfo info{};
  info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  info.size = bytes;
  SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &info);
  void* memory = transfer && buffer_ ? SDL_MapGPUTransferBuffer(device_, transfer, false) : nullptr;
  if (memory) {
    std::memcpy(memory, vertices_.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device_, transfer);
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
    const SDL_GPUTransferBufferLocation from{transfer, 0};
    const SDL_GPUBufferRegion to{buffer_, 0, bytes};
    SDL_UploadToGPUBuffer(pass, &from, &to, true);
    SDL_EndGPUCopyPass(pass);
    changed_ = false;
  }
  if (transfer) SDL_ReleaseGPUTransferBuffer(device_, transfer);
}

void View3D::render(SDL_GPUCommandBuffer* commands) {
  if (!wanted_ || !colour_ || !depth_) return;
  wanted_ = false;
  upload(commands);

  SDL_GPUColorTargetInfo target{};
  target.texture = smooth_ ? smooth_ : colour_;
  target.clear_color = {0.80f, 0.83f, 0.85f, 1};
  target.load_op = SDL_GPU_LOADOP_CLEAR;
  target.store_op = smooth_ ? SDL_GPU_STOREOP_RESOLVE : SDL_GPU_STOREOP_STORE;
  target.resolve_texture = smooth_ ? colour_ : nullptr;
  SDL_GPUDepthStencilTargetInfo depth{};
  depth.texture = depth_;
  depth.clear_depth = 1;
  depth.load_op = SDL_GPU_LOADOP_CLEAR;
  depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
  depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
  depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

  const CameraAxes a = axesOf(yaw_, pitch_);
  const Vec3 eye{target_[0] + a.back.x * distance_, target_[1] + a.back.y * distance_, target_[2] + a.back.z * distance_};
  const Matrix view{a.right.x, a.up.x, a.back.x, 0, a.right.y, a.up.y, a.back.y, 0, a.right.z, a.up.z, a.back.z, 0,
                    -dotOf(a.right, eye), -dotOf(a.up, eye), -dotOf(a.back, eye), 1};
  const float f = 1 / std::tan(kFieldOfView / 2), nearest = std::max(0.05f, distance_ * 0.02f), farthest = distance_ * 6 + 100;
  const Matrix lens{f * static_cast<float>(height_) / static_cast<float>(width_), 0, 0, 0, 0, f, 0, 0,
                    0, 0, farthest / (nearest - farthest), -1, 0, 0, nearest * farthest / (nearest - farthest), 0};
  const Matrix toClip = multiply(lens, view);
  SDL_PushGPUVertexUniformData(commands, 0, toClip.data(), sizeof(Matrix));

  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, &depth);
  if (buffer_ && !vertices_.empty()) {
    const SDL_GPUBufferBinding binding{buffer_, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
    SDL_BindGPUGraphicsPipeline(pass, faces_);
    SDL_DrawGPUPrimitives(pass, faceCount_, 1, 0, 0);
    if (edgeCount_) {
      SDL_BindGPUGraphicsPipeline(pass, edges_);
      SDL_DrawGPUPrimitives(pass, edgeCount_, 1, faceCount_, 0);
    }
  }
  SDL_EndGPURenderPass(pass);
}

}  // namespace archstruct
