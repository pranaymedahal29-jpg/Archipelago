// Writes displacement + foam and derivatives for one cascade.
uniform sampler2D tA, tB; uniform sampler2DArray tOceanDisp;
uniform int uCascade; uniform float uChop, uDecay, uDt, uFoam;
layout(location = 0) out vec4 oDisp;
layout(location = 1) out vec4 oDeriv;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), q = p + ivec2(uCascade * 256, 0);
    vec4 a = texelFetch(tA, q, 0), b = texelFetch(tB, q, 0);
    // Jacobian of the horizontal displacement. Below ~0 the surface folds over: a breaking crest.
    float J = (1.0 + uChop * b.z) * (1.0 + uChop * b.w) - uChop * uChop * a.w * a.w;
    float fresh = smoothstep(0.80, 0.25, J - 0.55 * (uFoam - 0.5)) * step(0.001, uFoam);
    float old = texelFetch(tOceanDisp, ivec3(p, uCascade), 0).a * uDecay;
    oDisp = vec4(uChop * a.x, a.z, uChop * a.y, uDecay == 0.0 ? fresh : max(old, min(fresh, old + uDt * 5.0)));
    oDeriv = vec4(b.x, b.y, uChop * b.z, uChop * b.w);
}
