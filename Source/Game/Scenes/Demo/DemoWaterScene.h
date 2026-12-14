#pragma once

#include <cstddef>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「水面と滝」（作品 1 の 2。水面と滝 9e2w の c、水しぶき）。崖の上の小川が滝になって落ち、下の池に溜まって手前へ流れ出る地形
///        （川の線で彫る）に、水面（屈折と水際）、滝の幕、滝つぼのしぶきと霧を置く。
/// @note  地形・小川・滝の材料は GameMain が作って PhotoKit::m_loadWaterAssets で渡す（初めて開いたときに 1 回だけ作る。作れなければ平らな地面だけ）。
///        数字のキー: 1 水 off ⇄ on（水の無い彫った地形と比べる）、2 しぶきと霧 off ⇄ on、3 昼 ⇄ 夕方。
class DemoWaterScene final : public PhotoScene {
public:
    explicit DemoWaterScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void ApplyState();

    Engine::GameObjectHandle m_sun;
    std::vector<Engine::GameObjectHandle> m_waterObjects; ///< 水面と滝
    std::vector<Engine::GameObjectHandle> m_sprayObjects; ///< しぶきと霧
    bool m_isWaterOn = true;
    bool m_isSprayOn = true;
    bool m_isDusk = false;
};
