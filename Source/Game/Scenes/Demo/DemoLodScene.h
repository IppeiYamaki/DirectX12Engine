#pragma once

#include <cstddef>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「カリングと LOD」（写真 7）。約 140 m 四方の地面に、球とトーラスを 55 × 55（3,025 個）の格子に少しずらして並べ、LodGroup で 3 段
///        （分け方 48 → 16 → 6）にする。粗い段は角が見えるので、色分けなしでも段の違いが分かる。
/// @note  数字のキー: 1 LOD の段の色分け（色分けの枠 1）on / off、2 視錐台のカリング on / off（絵は同じ。Debug の窓の「撮影」の見出しに、描く数と切った数を出す）、
///        3 LOD の品質の偏り（1 → 0.5 → 2 → 1）、4 物の数（3,025 ⇄ 6,050。全部を読み込みで作り、後半を止める・出す）。
///        カメラは地面の高さ、見下ろし、遠くの 3 か所。カリングと偏りは PhotoController が当て、撮影の Scene を出るときに元に戻す。
class DemoLodScene final : public PhotoScene {
public:
    explicit DemoLodScene(const PhotoContext& context);

    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 格子 1 つ分（3,025 個）の物を作る。
    /// @param setIndex 0 は最初から出す組、1 はキー 4 で出す組（格子を半分ずらす）
    void BuildSet(std::size_t setIndex);

    /// @brief 後半の組を、今の物の数に合わせて止める・出す。
    void ApplyObjectCount();

    /// @brief 今の状態を Debug の窓に出す文にする。
    void UpdateStatus();

    std::vector<Engine::GameObjectHandle> m_extraObjects; ///< キー 4 で出す後半の組
    bool m_isLodColorOn = false;
    bool m_isFrustumCullingOn = true;
    std::size_t m_lodBiasIndex = 0;
    bool m_isManyObjects = false;
};
