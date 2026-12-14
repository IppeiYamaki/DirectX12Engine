#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief 点の光とスポットの影のテストの Scene（9 の段の 9e5b。要件ごとのテストの Scene。FW12-SCN-001）。夜の暗い床と壁に、箱・球・柱・草木の小さな株を置き、影を落とす
///        スポット A、影なしで模様だけのスポット B、影を落とす点光源 C で照らす。影を落とすスポット 16 個の輪（模様つき。既定は消す）を出すと、A と合わせて
///        枠が足りなくなる。2 で影の印を切ると、B と輪の 17 個が模様だけになり、模様だけの記録（16 個）が 1 つ足りなくなる（模様は 9e5b の b④）。
/// @note  TestSceneCatalog に並ぶ（Debug のプロジェクトの窓の「場面」の「テスト」と、起動の引数 --scene=PunctualShadowTestScene）。
///        操作はテストの Scene の操作の組 Tests（GameMain::RegisterInputActions。再生の間）: TestVariant1（1）スポット A の向き（箱 → 柱 → 球）、
///        TestVariant2（2）全部の光の影の印（on ⇄ off）、TestVariant3（3）影ありのスポット 16 個の輪（出す ⇄ 消す）、TestVariant4（4）スポット A を近づける ⇄ 戻す
///        （画面での大きさで枠を配る順が変わる）、TestNextCamera（C）カメラの置き場所（正面 → 真上 → 床の近く）。切り替えた後の状態は、ログに Info で 1 行出す。Scene の名前とキーの説明は TestSceneHelp で Game の窓の左上に出す。
///        カメラは Scene が自分で持つ（Engine::SceneViewCameraController で動かせ、C で置き場所へ戻れる。PathTraceTestScene と同じ形）。
class PunctualShadowTestScene final : public Engine::Scene {
public:
    explicit PunctualShadowTestScene(const TestContext& context);

    /// @brief 数字のキー（0〜3 が 1〜4）と同じ切り替えをする（OnLoad の後。撮影の道具が、写しの中だけの差分で呼ぶ）。
    void ApplyVariantKey(std::size_t index);

    /// @brief カメラを置き場所 index（0 正面、1 真上、2 床の近く。範囲の外は 0）へ移す（OnLoad の後。C のキーは次の置き場所）。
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

    TestContext m_context;                                 ///< 形とシェーダー（借用。作り直すときにも渡す）
    Engine::GameObjectHandle m_camera;                     ///< MainCamera
    std::array<Engine::InputActionId, 4> m_variantActions; ///< TestVariant1〜4
    Engine::InputActionId m_nextCameraAction;              ///< TestNextCamera
    std::size_t m_cameraPoseIndex = 0;                     ///< 今のカメラの置き場所
    Engine::GameObjectHandle m_spotA;                      ///< 影を落とすスポット A
    Engine::GameObjectHandle m_spotB;                      ///< 影なしのスポット B（印は 2 のキーでも変えない）
    Engine::GameObjectHandle m_pointC;                     ///< 影を落とす点光源 C（6 面の影）
    Engine::GameObjectHandle m_spotRing;                   ///< 影を落とすスポット 16 個の親（3 のキーで出す・消す）
    std::size_t m_spotATargetIndex = 0;                    ///< スポット A の向ける先の番号
    bool m_isShadowEnabled = true;                         ///< 影を落とす印（A・C・輪）
    bool m_isRingActive = false;                           ///< 輪を出すか
    bool m_isSpotANear = false;                            ///< スポット A を近づけるか
};
