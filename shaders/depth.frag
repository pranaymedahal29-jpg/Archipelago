#ifdef LEAF
in vec2 vTex; flat in float vPart;
bool leafHole(vec2 uv);
#include "leaf.glsl"
#endif
void main() {
#ifdef LEAF
    if (vPart > 0.5 && vPart < 1.5 && leafHole(vTex)) discard;
#endif
}
