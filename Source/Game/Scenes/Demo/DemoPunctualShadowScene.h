#pragma once

#include <cstddef>
#include <memory>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

namespace Engine {
    class Texture;
} // namespace Engine

/// @brief 撮影用の Scene「点の光とスポットの影」（作品 1 の点光源とスポットの影と、光の模様。9e5b）。夜の中庭（暗い石の床と奥の壁、右の低い壁）に、
///        箱・柱・球・低い柵を置き、影を落とす暖かい色のスポット、影を落とす橙の点光源、模様（cookie）を付けた青みのスポット（奥の壁へ向ける）で照らす。
/// @note  数字のキー: 1 影 on ⇄ off（影を落とすスポットと点光源の両方。模様のスポットは影を落とさない）、2 模様 on ⇄ off。
///        C で、カメラを全体・模様の寄りの 2 か所に替える。光の線（Debug の Gizmos）は出さない。
class DemoPunctualShadowScene final : public PhotoScene {
public:
    explicit DemoPunctualShadowScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    [[nodiscard]] bool UsesSky() const override { return false; }
    void ApplyState();

    Engine::GameObjectHandle m_spot;       ///< 影を落とすスポット
    Engine::GameObjectHandle m_point;      ///< 影を落とす点光源
    Engine::GameObjectHandle m_cookieSpot; ///< 模様のスポット
    std::shared_ptr<Engine::Texture> m_cookie; ///< 模様の絵（読めなければ nullptr。模様なしで照らす）
    bool m_isShadowOn = true;              ///< 影を落とすか（1 のキー）
    bool m_isCookieOn = true;              ///< 模様を付けるか（2 のキー）
};
