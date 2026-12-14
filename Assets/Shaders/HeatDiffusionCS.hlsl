// Game の計算シェーダーの見本（9e4 の a④）: 熱の広がり。格子の値を上下左右の 4 つと混ぜ、少し冷やし、熱の源の点に熱を足して、別のバッファに書く
// （2 本のバッファを交互に使う）。GpuCompute::Dispatch で流す（DemoScene の HeatGridSample と、起動のときの自己確かめ ComputeSelfCheck）。
// 標準の計算のルートシグネチャ（ComputeCommon.hlsli）に従う。名前の終わりの CS で、ビルドの規則（Directory.Build.targets）が cs_6_6 にし、
// 実行ファイルの隣の Assets/Shaders/HeatDiffusionCS.cso に出す（AssetManager::LoadComputeShader で読む）。
// b11 の定数は C++ の HeatDiffusionCB（Source/Game/HeatDiffusion.h）と同じ並びと名前。資源の番号の 0 は読む格子（SRV）、1 は書く格子（UAV）。
// 式を変えたら、同じコミットで C++ の StepHeatDiffusionCpu（自己確かめの答え）も直す。
#include "ComputeCommon.hlsli"

// 1 つの群のスレッドの数（1 辺。C++ の kHeatDiffusionGroupSize と同じ）
static const uint HEAT_GROUP_SIZE = 8;

cbuffer HeatDiffusionBuffer : register(ENGINE_COMPUTE_CONSTANTS_REGISTER)
{
    uint g_heatWidth;         // 格子の幅（点の数）
    uint g_heatHeight;        // 格子の高さ
    float g_heatRate;         // 隣と混ぜる割合（0〜0.25。大きいほど速く広がる）
    float g_heatCooling;      // 1 歩ごとに掛ける冷え（1 なら冷えない）
    uint g_heatSourceX;       // 熱の源の点
    uint g_heatSourceY;
    float g_heatSourceAmount; // 源の点に 1 歩ごとに足す熱
    float g_heatPad0;
};

[numthreads(HEAT_GROUP_SIZE, HEAT_GROUP_SIZE, 1)]
void main(uint3 DispatchThreadId : SV_DispatchThreadID)
{
    const uint x = DispatchThreadId.x;
    const uint y = DispatchThreadId.y;
    if (x >= g_heatWidth || y >= g_heatHeight)
    {
        return;
    }
    StructuredBuffer<float> sourceCells = ResourceDescriptorHeap[GetComputeIndex(0)];
    RWStructuredBuffer<float> destinationCells = ResourceDescriptorHeap[GetComputeIndex(1)];
    const uint index = y * g_heatWidth + x;
    // 端の外は自分の値とする（熱が格子の外へ逃げない）
    const float center = sourceCells[index];
    const float left = x > 0 ? sourceCells[index - 1] : center;
    const float right = x + 1 < g_heatWidth ? sourceCells[index + 1] : center;
    const float down = y > 0 ? sourceCells[index - g_heatWidth] : center;
    const float up = y + 1 < g_heatHeight ? sourceCells[index + g_heatWidth] : center;
    float value = center + g_heatRate * ((left + right + down + up) - 4.0f * center);
    value *= g_heatCooling;
    if (x == g_heatSourceX && y == g_heatSourceY)
    {
        value += g_heatSourceAmount;
    }
    destinationCells[index] = value;
}
