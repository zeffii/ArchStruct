#version 450
layout(location = 0) in vec3 normal;
layout(location = 1) in vec4 colour;
layout(location = 0) out vec4 outColour;
void main() {
  // Edges have no normal and are drawn as they are.
  float light = 1.0;
  if (dot(normal, normal) > 0.25) light = 0.62 + 0.38 * max(dot(normal, normalize(vec3(-0.45, -0.7, 0.95))), 0.0) + 0.06 * normal.x;
  outColour = vec4(colour.rgb * light, 1.0);
}
