#pragma once

#include <memory>

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief テストの Scene「パストレースの環境の重点と光の選び」（パストレースの PT4。計画 plan_future/final_pathtrace.md と plan_future/ask_pt4.md の問 T33。FW12-SCN-001）。
///        - 1（環境）: 空と環境の光が on で、太陽は低い（空の明るさが太陽の側に偏る）。床の灰色の拡散の板と、白い拡散の球と、粗さ 0.3 と 0.7 の金属でない球。
///          帯の「光の引き方」を MIS・次イベント推定だけ・BSDF だけに替えても、平均は同じで、ノイズだけが違う（済みの条件の比べ）。
///        - 2（光 32 個）: 太陽と環境光を 0、環境の光を off にし、床の上に点とスポットを 32 個並べる。絵の経路は別名の表から候補を引いて 1 つに絞るが、
///          平均は全部の光を回したときと同じになる（比べは LT12 の写しの差分で、全部を回す形と並べる）。
///        - 3（夜の空と絵の床。PT6 の 6d。計画 plan_future/final_pt6.md の問 T39・T40）: 太陽を地平線の下にして、星と月を出し、平行光源を月の光にする。
///          床を Assets/Textures/Checker.png を 0.5 m ごとに三平面で貼った板にし、鏡に近い金属の球と粗い金属の球を足す。カメラは少し上を向き、空も写す。
///          照り返しのテクスチャのミップ（on と off で平均がほぼ同じ）と、カメラのレイの空の星と月（ラスターと同じ所に出る）を見る。
/// @note  操作: テストの Scene の操作の組 Tests の TestVariant1（1）・TestVariant2（2）・TestVariant3（3）で替える（再生の間。GameMain::RegisterInputActions）。
///        カメラは Engine::SceneViewCameraController で動かせる。説明は TestSceneHelp で Game の窓の左上に出る。
class PathTraceEnvironmentTestScene final : public Engine::Scene {
public:
    /// @brief 光の形（1・2・3 のキー）。
    enum class Mode {
        Environment,
        Lights,
        Night,
    };

    explicit PathTraceEnvironmentTestScene(const TestContext& context);

    /// @brief 光の形を替える（OnLoad の後。1・2・3 のキーと同じ）。
    void ApplyMode(Mode mode);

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
    Engine::GameObjectHandle m_lights; ///< 32 個の光の親（2 で有効にする）
    Engine::GameObjectHandle m_dayObjects;   ///< 1・2 の床と球の親（3 で無効にする）
    Engine::GameObjectHandle m_nightObjects; ///< 3 の絵の床と金属の球の親（3 で有効にする）
    Engine::InputActionId m_environmentAction;
    Engine::InputActionId m_lightsAction;
    Engine::InputActionId m_nightAction;
};
