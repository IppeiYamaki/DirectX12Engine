#include "Game/Components/ComputeSelfCheck.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <span>
#include <utility>

#include "Engine/Graphics/GpuBuffer.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Logger.h"
#include "Game/HeatDiffusion.h"

namespace {
    /// @brief 生のバッファを埋める CS（Assets/Shaders/ComputeSelfCheckRawCS.hlsl）の b11 の定数（cbuffer RawFillBuffer と同じ並びと名前。DX11-CB-001・002）。
    struct alignas(16) RawFillCB {
        std::uint32_t g_rawCount = 0;  ///< 書く値の数
        std::uint32_t g_rawScale = 0;  ///< 番号に掛ける数
        std::uint32_t g_rawOffset = 0; ///< 足す数
        std::uint32_t g_rawPad0 = 0;
    };
    static_assert(sizeof(RawFillCB) == 16);

    constexpr int kRequestFrame = 3;      ///< 頼みを積む Update の数（OnStart から。資源の写しと最初のフレームが落ち着いてから）
    constexpr int kTimeoutFrames = 300;   ///< 読み戻しを待つ Update の数の上限（超えたら Error）
    constexpr std::uint32_t kRawScale = 2;  ///< 生のバッファの値 = 番号 × kRawScale + kRawOffset
    constexpr std::uint32_t kRawOffset = 1;
    /// @brief 格子の値の比べの許し: 差が kTolerance × max(1, |CPU の値|) 以下なら合うとする（1 より小さい値は差で、大きい値は割合で比べる。
    ///        GPU の掛けて足す命令（mad）は、CPU と最後の桁が違うことがある）。
    constexpr float kTolerance = 1.0e-4f;

    /// @brief 確かめの格子の定数（8 × 8、源の点は (2, 5)）。
    [[nodiscard]] HeatDiffusionCB MakeConstants(std::uint32_t gridSize) {
        HeatDiffusionCB constants;
        constants.g_heatWidth = gridSize;
        constants.g_heatHeight = gridSize;
        constants.g_heatRate = 0.2f;
        constants.g_heatCooling = 0.99f;
        constants.g_heatSourceX = 2;
        constants.g_heatSourceY = 5;
        constants.g_heatSourceAmount = 1.5f;
        return constants;
    }

    /// @brief 初めの格子（場所で決まる 0〜2 の値。端と真ん中で違う値にして、隣の読み違いを見つけやすくする）。
    [[nodiscard]] std::vector<float> MakeInitialGrid(std::uint32_t gridSize) {
        std::vector<float> grid(static_cast<std::size_t>(gridSize) * gridSize);
        for (std::uint32_t y = 0; y < gridSize; ++y) {
            for (std::uint32_t x = 0; x < gridSize; ++x) {
                grid[static_cast<std::size_t>(y) * gridSize + x] = static_cast<float>((x * 7 + y * 3) % 5) * 0.5f;
            }
        }
        return grid;
    }
} // namespace

void ComputeSelfCheck::OnStart() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    m_heatShader = assets.LoadComputeShader("HeatDiffusionCS.hlsl");
    m_rawShader = assets.LoadComputeShader("ComputeSelfCheckRawCS.hlsl");
    if (m_heatShader == nullptr || m_rawShader == nullptr) {
        Fail("cannot load its compute shaders");
        return;
    }
    Engine::GpuCompute& compute = GetServices().GetGpuCompute();
    // 格子 A の初めの中身は Request で Upload（フレームの中の写し）で入れ、B は CreateBuffer の初めの中身（読み込みの写し）で 0 を入れる（両方の写しの道を通す）
    const std::vector<float> zeros(static_cast<std::size_t>(kGridSize) * kGridSize, 0.0f);
    Engine::GpuBufferDesc gridDesc;
    gridDesc.m_kind = Engine::GpuBufferKind::Structured;
    gridDesc.m_elementSize = sizeof(float);
    gridDesc.m_elementCount = kGridSize * kGridSize;
    gridDesc.m_isUnorderedAccess = true;
    gridDesc.m_name = L"ComputeSelfCheckGridA";
    m_gridA = compute.CreateBuffer(gridDesc);
    gridDesc.m_name = L"ComputeSelfCheckGridB";
    m_gridB = compute.CreateBuffer(gridDesc, std::as_bytes(std::span<const float>(zeros)));
    Engine::GpuBufferDesc rawDesc;
    rawDesc.m_kind = Engine::GpuBufferKind::Raw;
    rawDesc.m_elementSize = 4;
    rawDesc.m_elementCount = kRawCount;
    rawDesc.m_isUnorderedAccess = true;
    rawDesc.m_name = L"ComputeSelfCheckRaw";
    m_raw = compute.CreateBuffer(rawDesc); // 中身は CS が全部書く
    if (m_gridA == nullptr || m_gridB == nullptr || m_raw == nullptr) {
        Fail("cannot create its buffers");
    }
}

void ComputeSelfCheck::Update([[maybe_unused]] float deltaTime) {
    if (m_state == State::Done) {
        return;
    }
    ++m_frameCount;
    if (m_state == State::Waiting && m_frameCount >= kRequestFrame) {
        Request();
    }
    else if (m_state == State::Requested) {
        Poll();
    }
}

void ComputeSelfCheck::OnDestroy() {
    // 見本の流れで DemoScene を早く離れたときなど、読み戻しを待つ間に壊れても、読まれない札を GpuCompute に残さない
    DiscardReadbacks();
    m_state = State::Done;
}

void ComputeSelfCheck::Fail(std::string_view message) {
    Engine::GpuCompute& compute = GetServices().GetGpuCompute();
    // デバイスが落ちたための失敗は、GraphicsDevice が落ちた Error を出してある（重ねて出すと、落ちた Error より先に読まれて見立てを誤らせる）
    if (!compute.IsDeviceLost()) {
        ENGINE_LOG_ERROR(std::format("failed: the GPU compute self-check {}.", message));
    }
    DiscardReadbacks(); // 片方だけ取れた札や、片方だけ失った札を残さない
    m_state = State::Done;
}

void ComputeSelfCheck::DiscardReadbacks() {
    Engine::GpuCompute& compute = GetServices().GetGpuCompute();
    // 札なしと、読み終えた札（GpuCompute が忘れている）は、捨てても何もしない
    compute.DiscardReadback(m_gridReadback);
    compute.DiscardReadback(m_rawReadback);
    m_gridReadback = {};
    m_rawReadback = {};
}

void ComputeSelfCheck::Request() {
    Engine::GpuCompute& compute = GetServices().GetGpuCompute();
    const HeatDiffusionCB constants = MakeConstants(kGridSize);
    // 格子 A に初めの中身を写す（次の描くフレームの頭で、計算より先に記録される）
    const std::vector<float> initial = MakeInitialGrid(kGridSize);
    if (!compute.Upload(m_gridA, std::as_bytes(std::span<const float>(initial)))) {
        Fail("cannot request the upload of the grid");
        return;
    }
    // 格子を 4 歩進める（読む方と書く方を毎歩入れ替える。最後に書いた方が source になる）
    std::shared_ptr<Engine::GpuBuffer> source = m_gridA;
    std::shared_ptr<Engine::GpuBuffer> destination = m_gridB;
    for (int step = 0; step < kStepCount; ++step) {
        if (!compute.Dispatch(MakeHeatDiffusionDispatch(m_heatShader, constants, source, destination))) {
            Fail("cannot request the heat diffusion");
            return;
        }
        std::swap(source, destination);
    }
    // 生のバッファに「番号 × 2 + 1」を書く
    const RawFillCB rawConstants{ kRawCount, kRawScale, kRawOffset, 0 };
    Engine::GpuComputeDispatch rawDispatch;
    rawDispatch.m_shader = m_rawShader;
    rawDispatch.m_constants.resize(sizeof(RawFillCB));
    std::memcpy(rawDispatch.m_constants.data(), &rawConstants, sizeof(RawFillCB));
    rawDispatch.m_indices[0] = m_raw->GetUavIndex();
    rawDispatch.m_writeBuffers = { m_raw };
    rawDispatch.m_groupCountX = (kRawCount + 63) / 64;
    if (!compute.Dispatch(std::move(rawDispatch))) {
        Fail("cannot request the raw buffer fill");
        return;
    }
    m_gridReadback = compute.RequestReadback(source);
    m_rawReadback = compute.RequestReadback(m_raw);
    if (!m_gridReadback.IsValid() || !m_rawReadback.IsValid()) {
        Fail("cannot request the readbacks"); // 取れた方の札も捨てる
        return;
    }
    // CPU の答え（同じ式で 4 歩）
    std::vector<float> grid = MakeInitialGrid(kGridSize);
    std::vector<float> next(grid.size());
    for (int step = 0; step < kStepCount; ++step) {
        StepHeatDiffusionCpu(constants, grid, next);
        std::swap(grid, next);
    }
    m_expectedGrid = std::move(grid);
    m_requestedFrame = m_frameCount;
    m_state = State::Requested;
}

void ComputeSelfCheck::Poll() {
    Engine::GpuCompute& compute = GetServices().GetGpuCompute();
    if (m_readGrid.empty()) {
        std::vector<float> data(m_expectedGrid.size());
        const Engine::GpuReadbackStatus status = compute.PollReadback(m_gridReadback, std::as_writable_bytes(std::span<float>(data)));
        if (status == Engine::GpuReadbackStatus::Ready) {
            m_readGrid = std::move(data);
        }
        else if (status == Engine::GpuReadbackStatus::Lost) {
            Fail("lost the grid readback"); // もう片方の札も捨てる
            return;
        }
    }
    if (m_readRaw.empty()) {
        std::vector<std::uint32_t> data(kRawCount);
        const Engine::GpuReadbackStatus status = compute.PollReadback(m_rawReadback, std::as_writable_bytes(std::span<std::uint32_t>(data)));
        if (status == Engine::GpuReadbackStatus::Ready) {
            m_readRaw = std::move(data);
        }
        else if (status == Engine::GpuReadbackStatus::Lost) {
            Fail("lost the raw readback"); // もう片方の札も捨てる
            return;
        }
    }
    if (m_readGrid.empty() || m_readRaw.empty()) {
        if (m_frameCount - m_requestedFrame > kTimeoutFrames) {
            Fail(std::format("did not get the readbacks in {} frames", kTimeoutFrames));
        }
        return;
    }
    m_state = State::Done;
    for (std::size_t i = 0; i < m_expectedGrid.size(); ++i) {
        const float expected = m_expectedGrid[i];
        if (!(std::abs(m_readGrid[i] - expected) <= kTolerance * std::max(1.0f, std::abs(expected)))) {
            ENGINE_LOG_ERROR(std::format("failed: the GPU compute self-check grid differs at ({}, {}): GPU {} / CPU {}.", i % kGridSize, i / kGridSize, m_readGrid[i], expected));
            return;
        }
    }
    for (std::uint32_t i = 0; i < kRawCount; ++i) {
        const std::uint32_t expected = i * kRawScale + kRawOffset;
        if (m_readRaw[i] != expected) {
            ENGINE_LOG_ERROR(std::format("failed: the GPU compute self-check raw buffer differs at {}: GPU {} / CPU {}.", i, m_readRaw[i], expected));
            return;
        }
    }
    ENGINE_LOG_INFO(std::format("GPU compute self-check passed ({} x {} grid, {} steps; {} raw values; read back in {} frames).", kGridSize, kGridSize, kStepCount, kRawCount,
        m_frameCount - m_requestedFrame));
}

// 欄は無い（実行時の値だけ）。名前から足せるように登録だけする（エンジン化の E1）
ENGINE_REGISTER_COMPONENT(ComputeSelfCheck, "Game");
