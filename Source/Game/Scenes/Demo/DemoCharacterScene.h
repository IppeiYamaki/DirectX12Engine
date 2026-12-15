#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

namespace Engine {
    class Material;
    class MotionClip;
    class SaveStore;
} // namespace Engine

/// @brief 撮影用の Scene「人形」（項目 4。X Bot と VRoid の、動き・揺れ・動いた形の影・MToon）。丸い台に人形を横 1 列に並べ、同じ動きを付ける。
/// @note  並べる人形と動きは、利用者のフォルダの photo_characters.json に書く（手元にだけ置くモデル。パスはコードに書かない。FW12-AST-001）。形は
///        { "format": "photo_characters", "version": 1, "data": { "models": [ "<Assets からの相対パス>", ... ], "motions": { "walk": "<パス>", "spin": "<パス>" } } }。
///        置いてある物だけを並べ（3 体まで。2 体目が真ん中）、1 体も無ければ説明の行に案内を出す（Warn を 1 回）。
///        動きは、腰の前後と左右の移動を 0 にした写しを付ける（その場で動く）。VRoid には人型の移し（9m6）で同じ動きが付く。
///        数字のキー: 1 動き（歩く → 回る → 止める）、2 揺れ（揺れもの on ⇄ off）、3 影（シャドウマップ ⇄ レイの影）、4 VRM の材質（MToon ⇄ PBR）、
///        5 腕の押し出し（自動 ⇄ 切る。Animator::SetArmBodyPushMode）。「止める」は歩きの決まったフレームで止める（同じ姿勢で、押し出しの on と off を撮り比べる）。
class DemoCharacterScene final : public PhotoScene {
public:
    explicit DemoCharacterScene(const PhotoContext& context);

private:
    /// @brief 並べた 1 体。
    struct Character {
        Engine::GameObjectHandle m_object;                         ///< MeshRenderer と Animator を付けた物
        std::vector<std::shared_ptr<Engine::Material>> m_mtoon;     ///< MToon の材質（VRM だけ。無ければ空）
        std::vector<std::shared_ptr<Engine::Material>> m_pbr;       ///< PBR の材質
        bool m_isVrm = false;                                       ///< VRM か（MToon ⇄ PBR を切り替える）
    };

    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void ApplyState();

    std::vector<Character> m_characters;
    Engine::GameObjectHandle m_sun;
    std::shared_ptr<const Engine::MotionClip> m_walk; ///< 歩く（その場の写し。読めなければ nullptr）
    std::shared_ptr<const Engine::MotionClip> m_spin; ///< 回る（同じ）
    std::size_t m_motionIndex = 0;                    ///< 動き（0 歩く、1 回る、2 歩きの決まったフレームで止める）
    bool m_isArmPushOn = true;                        ///< 腕の押し出しを効かせるか（自動 ⇄ 切る）
    bool m_isSpringBoneEnabled = true;                ///< 揺れもので揺らすか
    bool m_isRayTraced = false;                       ///< レイの影か
    bool m_isMToon = true;                            ///< VRM を MToon で描くか
};
