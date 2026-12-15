// ふつうの不透明の物の遮蔽のカリング（DOD-2 の ⑧'。Render/OcclusionCulling が、視点ごとに 2 回流す）。1 つの群が描く組（同じ Mesh・サブメッシュ・Material）1 つを
// 受け持ち、組の候補（視錐台で見える物）を見て、描く物ごとに ExecuteIndirect の命令（b1 の物の番号と DrawIndexedInstanced の引数）を書く。
// 決まり（C++ の Render/OcclusionCulling.h の頭と同じ。CPU の写しは DecideOcclusionPhase1 と DecideOcclusionPhase2）:
// 1 段目（g_occPhase 0）: 履歴が使えない（g_occIsHistoryValid が 0）か、新しい鍵の候補か、前のフレームに見えた候補を描く。
// 2 段目（g_occPhase 1）: 同じフレームの深度の山で試し、見えた印を履歴に書く。見えて、1 段目で描かなかった候補を描く。山の無い視点は、全部見えた扱い。
// 命令は組ごとの区画に詰める。組の物の番号は続いている（C++ の TryAddRun が確かめる）ので、続けて描く物を 1 つの命令（instanceCount = 続く数、
// 物の番号 = 続きの頭）にまとめる（DOD-2 の ⑬b。全部見える組は 1 つの命令で、遮蔽の無いときのインスタンスの描画と同じ数になる）。
// 64 個ずつの塊で、描く印を群の共有の 2 語に集め、スレッド 0 が並びの順に続きを数えて書く（塊をまたぐ続きもつなぐ）。
#include "ComputeCommon.hlsli"
#include "HiZ.hlsli"

// 1 つの群のスレッドの数（C++ の kOcclusionCullGroupSize と同じ）
static const uint OCCLUSION_CULL_GROUP_SIZE = 64;
// 資源の番号（b12）の並び（C++ の OcclusionCulling.cpp の kSlot* と同じ）
static const uint OCCLUSION_SLOT_RING = 0;     // アップロードのリング（生の SRV。候補と組の表）
static const uint OCCLUSION_SLOT_HISTORY = 1;  // 履歴（生の UAV。鍵の枠ごとに 1 つの uint）
static const uint OCCLUSION_SLOT_COMMANDS = 2; // 命令（生の UAV）
static const uint OCCLUSION_SLOT_COUNTS = 3;   // 組ごとの命令の数（生の UAV）
static const uint OCCLUSION_SLOT_STATS = 4;    // 数え札（生の UAV。候補、1 段目、2 段目、遮蔽で外した）
static const uint OCCLUSION_SLOT_HIZ = 5;      // 深度の山（SRV。g_occHiZMipCount が 0 なら読まない）
// 並びの大きさ（C++ の static_assert と同じ）
static const uint OCCLUSION_CANDIDATE_BYTES = 32; // OcclusionCandidateGpu
static const uint OCCLUSION_GROUP_BYTES = 32;     // OcclusionGroupGpu
static const uint OCCLUSION_COMMAND_BYTES = 24;   // OcclusionDrawCommand
// 候補の印（C++ の kOcclusionCandidateFlagNew）
static const uint OCCLUSION_FLAG_NEW = 1;

// C++ の OcclusionCullCB と同じ並び
cbuffer OcclusionCullBuffer : register(ENGINE_COMPUTE_CONSTANTS_REGISTER)
{
    uint g_occCandidateOffset;  // 候補の表の頭（リングの頭からのバイト）
    uint g_occGroupOffset;      // 組の表の頭（同じ）
    uint g_occGroupCount;       // 組の数
    uint g_occPhase;            // 0 なら 1 段目、1 なら 2 段目
    uint g_occIsHistoryValid;   // 履歴が使えるか
    uint g_occCommandBase;      // この段の命令の区画の頭（命令の数）
    uint g_occCountBase;        // この段の数の区画の頭（組の数）
    uint g_occCollectStats;     // 数え札に足すか
    float4x4 g_occHiZView;      // 深度の山の試しのビュー
    float4 g_occHiZProjection;  // 射影の (0,0)、(1,1)、(2,2)、(3,2)
    float g_occHiZScreenWidth;  // 山を作った画面の幅（画素）
    float g_occHiZScreenHeight; // 山を作った画面の高さ（画素）
    float g_occHiZNearZ;        // 近い面のビューの z
    uint g_occHiZMipCount;      // 山の段の数（0 なら山で試さない）
};

groupshared uint s_occludedCount;
groupshared uint s_drawMask[2]; // 塊の中の描く印（64 ビット）

// 続きを 1 つの命令にして書く（スレッド 0 だけ）
void WriteRunCommand(ByteAddressBuffer ring, RWByteAddressBuffer commands, uint4 group, uint startIndex, uint runStart, uint runLength, uint commandIndex)
{
    const uint objectIndex = ring.Load(g_occCandidateOffset + (group.x + runStart) * OCCLUSION_CANDIDATE_BYTES);
    const uint commandAddress = (g_occCommandBase + group.z + commandIndex) * OCCLUSION_COMMAND_BYTES;
    commands.Store3(commandAddress, uint3(objectIndex, group.w, runLength));
    commands.Store3(commandAddress + 12, uint3(startIndex, 0, 0));
}

[numthreads(OCCLUSION_CULL_GROUP_SIZE, 1, 1)]
void main(uint3 GroupId : SV_GroupID, uint GroupIndex : SV_GroupIndex)
{
    const uint groupIndex = GroupId.x;
    if (groupIndex >= g_occGroupCount)
    {
        return;
    }
    if (GroupIndex == 0)
    {
        s_occludedCount = 0;
    }
    ByteAddressBuffer ring = ResourceDescriptorHeap[GetComputeIndex(OCCLUSION_SLOT_RING)];
    RWByteAddressBuffer history = ResourceDescriptorHeap[GetComputeIndex(OCCLUSION_SLOT_HISTORY)];
    RWByteAddressBuffer commands = ResourceDescriptorHeap[GetComputeIndex(OCCLUSION_SLOT_COMMANDS)];
    const uint groupAddress = g_occGroupOffset + groupIndex * OCCLUSION_GROUP_BYTES;
    const uint4 group = ring.Load4(groupAddress);      // 候補の頭、候補の数、命令の頭、インデックスの数
    const uint startIndex = ring.Load(groupAddress + 16); // サブメッシュの頭のインデックス
    HiZTestParams hiZ;
    hiZ.View = g_occHiZView;
    hiZ.Projection = g_occHiZProjection;
    hiZ.ScreenSize = float2(g_occHiZScreenWidth, g_occHiZScreenHeight);
    hiZ.NearZ = g_occHiZNearZ;
    hiZ.MipCount = g_occHiZMipCount;
    // スレッド 0 だけが使う: 書いた命令の数、描いた物の数、開いている続き（頭と数）
    uint commandCount = 0;
    uint drawnCount = 0;
    uint runStart = 0;
    uint runLength = 0;
    for (uint chunk = 0; chunk < group.y; chunk += OCCLUSION_CULL_GROUP_SIZE)
    {
        if (GroupIndex < 2)
        {
            s_drawMask[GroupIndex] = 0;
        }
        GroupMemoryBarrierWithGroupSync();
        const uint i = chunk + GroupIndex;
        if (i < group.y)
        {
            const uint candidateAddress = g_occCandidateOffset + (group.x + i) * OCCLUSION_CANDIDATE_BYTES;
            const uint4 candidate = ring.Load4(candidateAddress); // 物の番号、鍵の枠、印、空き
            const float4 sphere = asfloat(ring.Load4(candidateAddress + 16));
            const uint slotAddress = candidate.y * 4;
            const bool wasVisible = history.Load(slotAddress) != 0;
            const bool drawnInPhase1 = g_occIsHistoryValid == 0 || (candidate.z & OCCLUSION_FLAG_NEW) != 0 || wasVisible;
            bool shouldDraw = false;
            if (g_occPhase == 0)
            {
                shouldDraw = drawnInPhase1;
            }
            else
            {
                bool isVisible = true;
                if (g_occHiZMipCount != 0)
                {
                    Texture2D<float> pyramid = ResourceDescriptorHeap[GetComputeIndex(OCCLUSION_SLOT_HIZ)];
                    isVisible = !IsSphereOccludedByHiZ(hiZ, pyramid, sphere.xyz, sphere.w);
                }
                history.Store(slotAddress, isVisible ? 1u : 0u);
                shouldDraw = isVisible && !drawnInPhase1;
                if (!isVisible)
                {
                    InterlockedAdd(s_occludedCount, 1);
                }
            }
            if (shouldDraw)
            {
                InterlockedOr(s_drawMask[GroupIndex / 32], 1u << (GroupIndex % 32));
            }
        }
        GroupMemoryBarrierWithGroupSync();
        if (GroupIndex == 0)
        {
            // 並びの順に、続けて描く物を数える（印の立った続きを 32 ビットの語ごとに取り出す）
            for (uint word = 0; word < 2; ++word)
            {
                uint bits = s_drawMask[word];
                drawnCount += countbits(bits);
                while (bits != 0)
                {
                    const uint first = firstbitlow(bits);
                    const uint rest = ~(bits >> first); // first からの続きの終わりは、反転の最初の 1
                    const uint length = min(rest == 0 ? 32 - first : firstbitlow(rest), 32 - first);
                    const uint position = chunk + word * 32 + first;
                    if (runLength != 0 && runStart + runLength == position)
                    {
                        runLength += length; // 前の続きにつながる（語と塊をまたぐ）
                    }
                    else
                    {
                        if (runLength != 0)
                        {
                            WriteRunCommand(ring, commands, group, startIndex, runStart, runLength, commandCount);
                            ++commandCount;
                        }
                        runStart = position;
                        runLength = length;
                    }
                    const uint taken = length >= 32 ? 0xFFFFFFFFu : (((1u << length) - 1) << first);
                    bits &= ~taken;
                }
            }
        }
        GroupMemoryBarrierWithGroupSync(); // 次の塊で印を 0 に戻す前に、スレッド 0 が読み終わるのを待つ
    }
    if (GroupIndex == 0)
    {
        if (runLength != 0)
        {
            WriteRunCommand(ring, commands, group, startIndex, runStart, runLength, commandCount);
            ++commandCount;
        }
        RWByteAddressBuffer counts = ResourceDescriptorHeap[GetComputeIndex(OCCLUSION_SLOT_COUNTS)];
        counts.Store((g_occCountBase + groupIndex) * 4, commandCount);
        if (g_occCollectStats != 0)
        {
            RWByteAddressBuffer stats = ResourceDescriptorHeap[GetComputeIndex(OCCLUSION_SLOT_STATS)];
            if (g_occPhase == 0)
            {
                stats.InterlockedAdd(0, group.y);
                stats.InterlockedAdd(4, drawnCount);
            }
            else
            {
                stats.InterlockedAdd(8, drawnCount);
                stats.InterlockedAdd(12, s_occludedCount);
            }
        }
    }
}
