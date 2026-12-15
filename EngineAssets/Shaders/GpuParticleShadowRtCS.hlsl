// GPU の粒の土台の影（GpuParticleShadowCS）の、レイの影の版。平行光源の影の方式が RayTraced のフレームに、DXR の段 1.1 以上の GPU でだけ使う（本体は GpuParticleShadowCS.hlsl）
#define ENGINE_RAY_TRACED_SHADOW 1
#include "GpuParticleShadowCS.hlsl"
