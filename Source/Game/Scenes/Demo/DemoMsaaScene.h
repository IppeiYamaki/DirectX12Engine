#pragma once

#include <cstddef>

#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「MSAA」（写真 9）。斜めの縁の多い物（斜めの細い棒を組んだ柵、少しだけ傾けた薄い板、切り抜きの格子の箱、輪郭線の付いた Toon の球、
///        空を背にしたトーラス）を近くから見る。
/// @note  数字のキー: 1 MSAA（4x ⇄ なし。場面の的の 1 画素のサンプルの数。RenderSystem の設定なので、PhotoController が当て、出るときに元の数へ戻す。
///        入ったときは 4x）、2 FXAA（on / off。入ったときは off）。
///        人形の置き場所（DollSlot_Close）を、カメラの近くに空けてある（髪や指の細い縁を近くから見る）。撮った PNG は、2〜4 倍に拡大して並べると違いが分かる。
class DemoMsaaScene final : public PhotoScene {
public:
    explicit DemoMsaaScene(const PhotoContext& context);

    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    bool m_isMsaaOn = true;  ///< MSAA 4x にするか（false は 1x）
    bool m_isFxaaOn = false; ///< FXAA を掛けるか
};
