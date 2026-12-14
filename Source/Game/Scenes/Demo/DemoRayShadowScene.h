#pragma once

#include <cstddef>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「レイトレーシングの影」（写真 4）。細かい形の影（格子の箱、切り抜きの葉と柵、細い柱の列、細い横木）を、低い太陽で地面に長く落とす。
/// @note  数字のキー: 1 影の付け方（シャドウマップ ⇄ レイの影。LightComponent::SetShadowTechnique。入ったときはシャドウマップ）、
///        2 太陽の高さ（低い 26° ⇄ 高い 52°）。
///        人形の置き場所（DollSlot_Walker）を、柵の手前に空けてある（FBX と VRM の読み込みが入ったら、歩くモーションの人形を置く）。
///        レイの影は DXR の段 1.1 以上（RayQuery）の GPU だけ。無い GPU では、今の形どおり Warn が 1 回出て、シャドウマップのまま。
class DemoRayShadowScene final : public PhotoScene {
public:
    explicit DemoRayShadowScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 今の影の付け方と太陽の高さを、平行光源に当てる。
    void ApplyState();

    /// @brief 細い幹と、切り抜きの葉の板を何枚か付けた木を作る。
    void CreateLeafTree(const Engine::Vector3& base, float height, std::size_t leafCount, float yawOffset);

    Engine::GameObjectHandle m_sun; ///< 影の付け方と高さを替える平行光源
    bool m_isRayTraced = false;     ///< レイの影にするか（false はシャドウマップ）
    bool m_isSunHigh = false;       ///< 太陽を高くするか
};
