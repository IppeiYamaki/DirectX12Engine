#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「メッシュシェーダーの輪郭線」（写真 6）。Toon の物（トーラス、箱、円柱、球）に輪郭線を付け、輪郭線の殻をメッシュシェーダーで作る
///        （Material::SetOutlineTechnique(OutlineTechnique::MeshShader)）。
/// @note  数字のキー: 1 輪郭線（on / off）、2 殻の作り方（メッシュシェーダー ⇄ 頂点シェーダー。絵は同じになる。入ったときはメッシュシェーダー）。
///        メッシュシェーダーの無い GPU では、今の形どおり Warn が 1 回出て、頂点シェーダーで描く。
///        人形の置き場所（DollSlot_Toon）を真ん中に空けてある（FBX と VRM の読み込みが入ったら、トゥーンの人形を置く）。
///        メッシュレットを色分けする表示（問 P5 の A）は、レーン R と D が main に入った後に足し、数字のキー 3 で替える形にする。
class DemoOutlineScene final : public PhotoScene {
public:
    explicit DemoOutlineScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 今の輪郭線の on / off と殻の作り方を、輪郭線の Material に当てる。
    void ApplyState();

    std::vector<std::shared_ptr<Engine::Material>> m_outlinedMaterials; ///< 輪郭線を付けた Material（数字のキーで切り替える）
    bool m_isOutlineOn = true;                                          ///< 輪郭線を描くか
    bool m_isMeshShader = true;                                         ///< 殻をメッシュシェーダーで作るか（false は頂点シェーダー）
};
