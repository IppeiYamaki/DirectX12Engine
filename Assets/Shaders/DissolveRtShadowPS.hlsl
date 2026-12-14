// Game のシェーダーの見本（8h）: 溶けるピクセルシェーダーの、レイの影の版（7c。影だけを RayQuery で問い合わせる。Engine の LitRtShadowPS.hlsl と同じ作り方で、
// ENGINE_RAY_TRACED_SHADOW を 1 にして同じ本体を include する）。DXR の段 1.1 以上の GPU で、LightComponent の影の方式が RayTraced のときに、描く部品が
// PSO の鍵の m_isRayTracedShadow で選ぶ（ShaderDesc::m_rayTracedShadowPixelShader）。
#define ENGINE_RAY_TRACED_SHADOW 1
#include "Dissolve.hlsli"
