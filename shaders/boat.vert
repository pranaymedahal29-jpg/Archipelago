#include "common.glsl"
layout(location = 0) in vec3 aPos; layout(location = 1) in vec3 aNormal; layout(location = 2) in vec4 aColor;   // rgb, gloss
uniform mat4 uModel; out vec3 vPos; out vec3 vN; out vec4 vCol;
void main() {
    vPos = (uModel * vec4(aPos, 1.0)).xyz; vN = mat3(uModel) * aNormal; vCol = aColor; gl_Position = uViewProj * vec4(vPos, 1.0);
    gl_ClipDistance[0] = uSea.z > 0.5 ? vPos.y - uSea.x + 0.1 : 1.0;
}
