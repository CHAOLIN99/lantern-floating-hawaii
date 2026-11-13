// Surface current (§5.2). CPU twin: src/sim/FlowField.cpp. Used on the GPU only by the debug
// arrows and the CPU-vs-GPU flow check; the lanterns use the CPU version. Change both together.
// Needs common/noise.glsl (simplex3) included first.

uniform vec2 uFlowUniform;  // FlowField::uniformVelocity(): drift + Stokes drift, m/s
uniform float uFlowFrequency; // FlowField::frequency(): f, 1/m
uniform float uFlowCurlScale; // FlowField::curlScale(): s / kCurlRms
uniform float uFlowTime;      // FlowField::timeCoord(t): t * tau
uniform int uFlowSeed;        // FlowField::seed()

// FlowField::velocity
vec2 flowVelocity(vec2 xz) {
    vec4 n = simplex3(vec3(xz * uFlowFrequency, uFlowTime), uint(uFlowSeed));
    return uFlowUniform + uFlowCurlScale * vec2(n.z, -n.y);
}
