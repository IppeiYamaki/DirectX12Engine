// 起動のときの計算の自己確かめ（9e4 の a④。ComputeSelfCheck）が流す計算シェーダー: 生のバッファ（RWByteAddressBuffer）の i 番目の 32 ビットに
// i × g_rawScale + g_rawOffset を書く（生のバッファの UAV と読み戻しの確かめ）。標準の計算のルートシグネチャ（ComputeCommon.hlsli）に従う。
// b11 の定数は C++ の ComputeSelfCheck.cpp の RawFillCB と同じ並びと名前。資源の番号の 0 は書く生のバッファ（UAV）。
#include "ComputeCommon.hlsli"

cbuffer RawFillBuffer : register(ENGINE_COMPUTE_CONSTANTS_REGISTER)
{
    uint g_rawCount;  // 書く値の数
    uint g_rawScale;  // 番号に掛ける数
    uint g_rawOffset; // 足す数
    uint g_rawPad0;
};

[numthreads(64, 1, 1)]
void main(uint3 DispatchThreadId : SV_DispatchThreadID)
{
    const uint index = DispatchThreadId.x;
    if (index >= g_rawCount)
    {
        return;
    }
    RWByteAddressBuffer output = ResourceDescriptorHeap[GetComputeIndex(0)];
    output.Store(index * 4, index * g_rawScale + g_rawOffset);
}
