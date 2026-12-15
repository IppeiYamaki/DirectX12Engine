#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief 木の影のテストの Scene（T1 の形 M。要件ごとのテストの Scene。FW12-SCN-001）。平らな地面と斜面と岩に、影を落とす印の木（コナラとスギの樹皮と葉）と低木、
///        印の無い木と低木を並べ、太陽で照らす。レイの影のフレームでは、木の影は草木だけを描いた影の絵で、レイの影（岩・斜面）に重ねる。
/// @note  TestSceneCatalog に並ぶ（Debug のプロジェクトの窓の「場面」の「テスト」と、起動の引数 --scene=TreeShadowTestScene）。
///        操作はテストの Scene の操作の組 Tests（GameMain::RegisterInputActions。再生の間）: TestVariant1（1）影の付け方（レイの影 ⇄ 影の絵）、
///        TestVariant2（2）太陽の時刻（10:00 ⇄ 17:30）、TestVariant3（3）草木の影の距離（影の距離と同じ → 8 m → 20 m）、TestVariant4（4）印の木と低木（出す ⇄ 消す）、
///        TestNextCamera（C）カメラの置き場所（全体 → 木の下 → 遠く）。切り替えた後の状態は、ログに Info で 1 行出す。
///        木の形は GameMain が初めて開いたときに 1 回だけ作る（PhotoKit::m_loadTreeShadowTrees）。作れなければ Error を出して、木なしで作る。
///        影を落とす印の木の型は、影の絵に描く形を 1 段粗くする（VegetationMeshTypeDesc::m_shadowLodShift = 1。T0d の t5 と同じ形）。
class TreeShadowTestScene final : public Engine::Scene {
public:
    explicit TreeShadowTestScene(const TestContext& context);

    /// @brief 数字のキー（0〜3 が 1〜4）と同じ切り替えをする（OnLoad の後。撮影の道具が、写しの中だけの差分で呼ぶ）。
    void ApplyVariantKey(std::size_t index);

    /// @brief カメラを置き場所 index（0 全体、1 木の下、2 遠く。範囲の外は 0）へ移す（OnLoad の後。C のキーは次の置き場所）。
    void ApplyCameraPose(std::size_t index);

#if ENGINE_DEBUG_TOOLS
    /// @brief □（停止）で作り直す、同じテストの Scene。
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;
    void OnUpdate(float deltaTime) override;

private:
    void ApplyState();
    /// @brief 木（樹皮と葉の 2 つの型）と低木の型を、草木の部品に入れて並べる。
    void CreatePlants(const char* name, bool shouldCastShadows, float originX);

    TestContext m_context;                                 ///< 形とシェーダー（借用。作り直すときにも渡す）
    Engine::GameObjectHandle m_camera;                     ///< MainCamera
    std::array<Engine::InputActionId, 4> m_variantActions; ///< TestVariant1〜4
    Engine::InputActionId m_nextCameraAction;              ///< TestNextCamera
    std::size_t m_cameraPoseIndex = 0;                     ///< 今のカメラの置き場所
    Engine::GameObjectHandle m_sun;                        ///< 太陽
    Engine::GameObjectHandle m_castingPlants;              ///< 影を落とす印の木と低木（4 のキーで出す・消す）
    bool m_isRayTraced = true;                             ///< レイの影にするか（false は影の絵）
    bool m_isEvening = false;                              ///< 17:30 にするか（false は 10:00）
    std::size_t m_vegetationDistanceIndex = 0;             ///< 草木の影の距離の番号（0 は影の距離と同じ）
    bool m_isCastingPlantsActive = true;                   ///< 印の木と低木を出すか
};
