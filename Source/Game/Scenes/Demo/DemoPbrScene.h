#pragma once

#include <cstddef>

#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「PBR と法線マップ」（写真 8）。粗さ（左から右）× 金属（下から上）の 5 × 5 の球の並びと、法線マップの出っ張りの板に横からの光。
/// @note  数字のキー: 1 通常、2 法線、3 粗さ、4 金属（材質の値を色で見る表示を選ぶ。RenderSystem の設定なので、PhotoController が当て、出るときに戻す）。
///        C で、カメラを並び（正面）・板（近く）・並び（斜め）の 3 か所に替える。
class DemoPbrScene final : public PhotoScene {
public:
    explicit DemoPbrScene(const PhotoContext& context);

    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    std::size_t m_viewIndex = 0; ///< 材質の値の表示（0 通常、1 法線、2 粗さ、3 金属）
};
