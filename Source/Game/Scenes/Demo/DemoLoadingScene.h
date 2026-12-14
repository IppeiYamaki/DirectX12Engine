#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

#include "Engine/Graphics/Resources/AssetPreload.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「読み込み中の画面」（写真 12 の 2 枚目）。DemoGltfScene のモデルを裏で読み、LoadingScene と同じ並び（「読み込み中」の字、バー、
///        件数、回る印）を出す。読み込みはすぐ終わるので、撮るために、バーと件数を途中（6 割）で止めて見せる。
/// @note  数字のキー: 1 途中で止める ⇄ 進める（入ったときは止める）。進めると、読み終えた後に DemoGltfScene へ切り替わる（裏読みの持ち手を付けて頼む）。
///        LoadingScene のコードは変えない（見本の流れの絵と確かめの道を変えないため）。
class DemoLoadingScene final : public PhotoScene {
public:
    explicit DemoLoadingScene(const PhotoContext& context);

private:
    [[nodiscard]] bool UsesSky() const override { return false; }
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void OnUpdate(float deltaTime) override;

    /// @brief バーの長さと件数の字を、裏読みの進み（止めている間は 6 割まで）に合わせる。
    void UpdateProgress();

    Engine::PreloadHandle m_preload;
    Engine::GameObjectHandle m_barFill;
    Engine::GameObjectHandle m_countText;
    Engine::GameObjectHandle m_spinner;
    std::uint32_t m_shownCompletedCount = std::numeric_limits<std::uint32_t>::max();
    float m_spinnerRadians = 0.0f;
    bool m_isHolding = true;          ///< バーと件数を途中（6 割）で止めて見せるか
    bool m_isSwitchRequested = false; ///< DemoGltfScene への切り替えを、もう頼んだか
};
