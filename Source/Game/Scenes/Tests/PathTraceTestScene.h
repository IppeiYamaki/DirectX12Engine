#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief テストの Scene「パストレースの試験」（パストレースの PT3〜。計画 plan_future/final_pathtrace.md の問 T27 と final_pt5.md の問 C4。FW12-SCN-001）。答えの決まった場面を、
///        カメラの置き場所で見る（置き場所ごとに、その場面の物だけを動かし、ほかの物は止める）。
///        - 白い炉: 空も太陽も無く、環境光が一様な白 (1, 1, 1)。白い拡散（Lit）の球と、白い金属でない球（粗さ 0・0.5・1）と白い金属の球（粗さ 0・0.5・1）と、金属が半分の球（粗さ 1）。
///          光を吸わない物は、どれも環境と同じ 1.0 に見える（パストレースの「絵」。エネルギーの表が正しければ、粗さによらない）。
///        - 積分球: 内側を向いて見る両面の Lit の球（基本色 0.5、発光 0.5。線形）の中。どこを見ても、解析解 発光 ÷ (1 − 基本色) = 1.0 に見える。
///          球は白い炉のカメラの後ろの遠くにあり、外から見ても 0.5 の発光 + 0.5 × 環境光 1 = 1.0 なので、白い炉の絵を変えない。
///        - 円板の光（PT5）: 環境光 0。下を向いた光る円板（Pbr の発光 2、半径 0.5 の 64 角形。平たくした円柱の下の蓋）が、灰色の床（Lit、基本色 0.5）の 1 m 上にある。
///          円板の真下の床は、解析解 基本色 × 発光 × (64 角形の形の係数) ≈ 0.5 × 2 × 0.25 / 1.25 = 0.2（64 角形は円より約 0.2% 暗い。LT12 の pt_check.py が正確な値を出す）。
///        - 光る板（PT5）: 環境光 0。床の上の 16 枚の小さな光る板（Pbr の発光。色と強さが違う）と、粗さ 0.2・0.6 の球。帯の「光の引き方」を替えても、平均は同じ。
/// @note  操作: テストの Scene の操作の組 Tests の TestCamera1（1）で白い炉、TestCamera2（2）で積分球、TestVariant3（3）で円板の光、TestVariant4（4）で光る板の
///        カメラの置き場所へ移る（再生の間。GameMain::RegisterInputActions）。カメラは Engine::SceneViewCameraController で動かせ、1〜4 で置き場所へ戻れる。
///        ラスターの絵は答えと合わない（環境光の近似と、照り返しが無いため）。
class PathTraceTestScene final : public Engine::Scene {
public:
    /// @brief カメラの置き場所（白い炉、積分球の中）。
    enum class CameraPose : std::size_t {
        Furnace,
        IntegratingSphere,
        DiskLight,     ///< 円板の光（PT5）
        EmissivePanels, ///< 光る板（PT5）
        Count,
    };

    explicit PathTraceTestScene(const TestContext& context);

    /// @brief カメラを置き場所へ移し、その場面の物だけを動かす（OnLoad の後。1〜4 のキーと同じ）。
    void ApplyCameraPose(CameraPose pose);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;
    void OnUpdate(float deltaTime) override;

private:
    TestContext m_context;
    Engine::GameObjectHandle m_camera;
    Engine::GameObjectHandle m_sun;
    std::array<Engine::GameObjectHandle, 3> m_groups; ///< 場面ごとの物の親（白い炉と積分球、円板の光、光る板）
    std::array<Engine::InputActionId, static_cast<std::size_t>(CameraPose::Count)> m_poseActions;
};
