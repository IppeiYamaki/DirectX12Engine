#pragma once

#include <cstddef>

#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「複数スレッドの記録」（写真 3）。影を落とす同じ形の物（箱・球・円柱）を 50 × 50 = 2,500 個並べ、記録の重さを出す。
/// @note  数字のキー: 1 並べて記録する（影の束をワーカーで。on / off。RenderSystem の設定なので、PhotoController が当て、出るときに戻す）。
///        撮るのは Debug の「デバッグ」の窓の「描画の時間」の見出し（画面ごとのスクリーンショット）。物の数は、Debug で 1 フレームのアップロードの枠が
///        溢れない数（約 4,000 より少なく）にした（レーン D の測り）。
class DemoRecordingScene final : public PhotoScene {
public:
    explicit DemoRecordingScene(const PhotoContext& context);

    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    bool m_isParallelRecordingOn = true; ///< 並べて記録するか（Engine の既定と同じ on で始める）
};
