// Game のシェーダーの見本（8h）: 溶けるピクセルシェーダー（影はシャドウマップ）。本体は Dissolve.hlsli（レイの影の版 DissolveRtShadowPS.hlsl と共有する）。
// 名前の終わりの PS で、ビルドの規則（Directory.Build.targets）が ps_6_6 にし、実行ファイルの隣の Assets/Shaders/DissolvePS.cso に出す。
#include "Dissolve.hlsli"
