// 草木の速度の木の版の頂点シェーダー（標準の MotionVectorVegetationTree。TAA の t2-6）。MotionVectorVegetationVS.hlsl を、スロット 5 の風の重み
// （Mesh::kVegetationWindSlot）を読む形（VEGETATION_TREE_WIND 1）で作る。入力レイアウトは kVegetationTreeInputLayout（VertexTypes.h）。
#define VEGETATION_TREE_WIND 1
#include "MotionVectorVegetationVS.hlsl"
