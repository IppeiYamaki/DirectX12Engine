#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Game/Photo/PhotoScene.h"

namespace Engine {
    class UiImage;
    class UiText;
} // namespace Engine

/// @brief 撮影用の Scene「DirectX11 版から移した描画」（写真 10）。遠くまで続く柱の列と影（影の段 4、影の距離 120 m）、ブルームでにじむ灯り、火花と煙の粒、
///        輪郭線の付いた Toon の物、日本語の字と UI（ゲームの画面らしい HUD: 体力のゲージ、場所の名前、ひと言の窓、数える欄）。
/// @note  数字のキー: 1 UI を出す・消す（描画だけの絵も撮れるように）、2 ブルーム、3 火花と煙、4 輪郭線（どれも on / off。入ったときは全部 on）。
///        C でカメラを 3 か所（全体、火花と煙と灯り、Toon の物と人形）に替える。
///        人形の置き場所（DollSlot_Toon）を、道の真ん中に空けてある（FBX と VRM の読み込みが入ったら、トゥーンの人形を置く）。
///        HUD の枠は単色の四角（9 スライスは、レーン W の 9e4b が main に入った後に替えられる）。
class DemoDx11Scene final : public PhotoScene {
public:
    explicit DemoDx11Scene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 今の UI・ブルーム・粒・輪郭線の on / off を当てる。
    void ApplyState();

    /// @brief 地面、柱の列、灯りを作る。
    void CreateColonnade();
    /// @brief 火鉢と、火花と煙の粒を作る。
    void CreateBrazier();
    /// @brief 輪郭線の付いた Toon の物を作る。
    void CreateToonProps();
    /// @brief HUD（体力のゲージ、場所の名前、ひと言の窓、数える欄）を作る。
    void CreateHud();

    /// @brief HUD の四角を 1 つ作る（m_hudObjects に足す）。anchor は画面の中の基準の点（0〜1）、position は基準の点からの位置（基準の解像度 1280 × 720 の画素。y は上向き）。
    Engine::UiImage& AddHudImage(std::string name, const Engine::Vector2& anchor, const Engine::Vector2& pivot, const Engine::Vector2& position, const Engine::Vector2& size,
        const Engine::Vector4& color, std::uint16_t orderInLayer);
    /// @brief HUD の字を 1 つ作る（m_hudObjects に足す。置き方は AddHudImage と同じ）。
    Engine::UiText& AddHudText(std::string name, const Engine::Vector2& anchor, const Engine::Vector2& pivot, const Engine::Vector2& position, const Engine::Vector2& size,
        float fontSize, std::uint16_t orderInLayer);

    std::vector<Engine::GameObjectHandle> m_hudObjects;                 ///< HUD の GameObject（数字のキー 1 で、まとめて止める・動かす）
    std::vector<Engine::GameObjectHandle> m_particleObjects;            ///< 火花と煙の GameObject（数字のキー 3 で止める・動かす）
    std::vector<std::shared_ptr<Engine::Material>> m_outlinedMaterials; ///< 輪郭線を付けた Material（数字のキー 4 で切り替える）
    bool m_isHudOn = true;                                              ///< UI（HUD）を出すか
    bool m_isBloomOn = true;                                            ///< ブルームを掛けるか
    bool m_areParticlesOn = true;                                       ///< 火花と煙を出すか
    bool m_isOutlineOn = true;                                          ///< 輪郭線を描くか
};
