#pragma once

#include <cstddef>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「遮蔽のカリング」（DOD-2 の ⑧' の P5。遮蔽の多い固定の場面）。
/// @note  建物（大きな箱）の格子の間の通りと中庭に、小さな物（球・トーラス・箱。LodGroup なし）をたくさん置く。通りの高さのカメラからは、ほとんどの物が
///        建物に隠れる。遮蔽の少ない場面は DemoLodScene。数字のキー: 1 遮蔽のカリング、2 視錐台のカリング、3 物の数（ふつう ⇄ 2 倍）。
class DemoOcclusionScene final : public PhotoScene {
public:
    explicit DemoOcclusionScene(const PhotoContext& context);

    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

protected:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

private:
    /// @brief 小さな物の組を 1 つ作る（setIndex 1 は、数を増やしたときだけ出す組）。
    void BuildSmallObjects(std::size_t setIndex);
    /// @brief 増やした組を出す・消す。
    void ApplyObjectCount();
    /// @brief 今の状態の文を出す。
    void UpdateStatus();

    bool m_isOcclusionCullingOn = true;
    bool m_isFrustumCullingOn = true;
    bool m_isManyObjects = false;
    std::vector<Engine::GameObjectHandle> m_extraObjects; ///< 増やした組の物
};
