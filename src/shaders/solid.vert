#version 450
// After changing a shader, run src/shaders/compile.py to refresh the compiled copy in shaders.inc.
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 colour;
layout(set = 1, binding = 0) uniform Camera { mat4 toClip; };
layout(location = 0) out vec3 outNormal;
layout(location = 1) out vec4 outColour;
void main() {
  gl_Position = toClip * vec4(position, 1.0);
  outNormal = normal;
  outColour = colour;
}
