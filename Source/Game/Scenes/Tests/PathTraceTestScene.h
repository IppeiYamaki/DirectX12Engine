#pragma once

#include <cstddef>
#include <memory>

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief テストの Scene「パストレースの試験」（パストレースの PT3〜。計画 plan_future/final_pathtrace.md の問 T27。FW12-SCN-001）。答えの決まった 2 つの場面を、カメラの置き場所で見る。
///        - 白い炉: 空も太陽も無く、環境光が一様な白 (1, 1, 1)。白い拡散（Lit）の球と、白い金属でない球（粗さ 0・0.5・1）と白い金属の球（粗さ 0・0.5・1）と、金属が半分の球（粗さ 1）。
///          光を吸わない物は、どれも環境と同じ 1.0 に見える（パストレースの「絵」。エネルギーの表が正しければ、粗さによらない）。
///        - 積分球: 内側を向いて見る両面の Lit の球（基本色 0.5、発光 0.5。線形）の中。どこを見ても、解析解 発光 ÷ (1 − 基本色) = 1.0 に見える。
///          球は白い炉のカメラの後ろの遠くにあり、外から見ても 0.5 の発光 + 0.5 × 環境光 1 = 1.0 なので、白い炉の絵を変えない。
/// @note  操作: テストの Scene の操作の組 Tests の TestCamera1（1）で白い炉、TestCamera2（2）で積分球のカメラの置き場所へ移る（再生の間。GameMain::RegisterInputActions）。
///        カメラは Engine::SceneViewCameraController で動かせ、1・2 で置き場所へ戻れる。ラスターの絵は答えと合わない（環境光の近似と、照り返しが無いため）。
class PathTraceTestScene final : public Engine::Scene {
public:
    /// @brief カメラの置き場所（白い炉、積分球の中）。
    enum class CameraPose : std::size_t {
        Furnace,
        IntegratingSphere,
    };

    explicit PathTraceTestScene(const TestContext& context);

    /// @brief カメラを置き場所へ移す（OnLoad の後。1・2 のキーと同じ）。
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
    Engine::InputActionId m_furnaceAction;
    Engine::InputActionId m_sphereAction;
};
