#pragma once

#include <cstddef>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Demo/DemoLandscapeScene.h"

/// @brief 撮影用の Scene「大気の空」（作品 1 の 1。空と雲と大気 9e2w）。桜とたき火の Scene の草地と遠い山と森（桜とたき火は置かない）の上に、大気の空を見せる。
/// @note  地形・草・石・森は桜とたき火の Scene の材料を借りる（初めて開くと数十秒かかる。作れなければ平らな地面だけ）。
///        数字のキー: 1 時間（昼 → 夕方 → 夜（星と月））、2 雲（なし → 薄い → 厚い）、3 霞 off ⇄ on、4 雲の影 off ⇄ on、5 雲の描き方（2D → 積雲 → 積乱雲。内蔵の GPU では、いつも 2D）。
class DemoSkyScene final : public DemoLandscapeScene {
public:
    explicit DemoSkyScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void ApplyState();

    Engine::GameObjectHandle m_sun;
    std::size_t m_timeIndex = 0;
    std::size_t m_cloudIndex = 1;
    bool m_isHazeOn = true;
    bool m_isCloudShadowOn = true;
    std::size_t m_cloudType = 0; ///< キー 5 の雲の描き方（0 が 2D、1 が積雲、2 が積乱雲）
};
