#pragma once

#include <cstddef>
#include <memory>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

namespace Engine {
    class Material;
} // namespace Engine

/// @brief 撮影用の Scene「体積の火」（作品 1 の 5）。夜の開けた所のたき火（体積の火 FireVolumeComponent と熱で揺れる明かり）と、照らされる切り株・腰掛けの丸太・石・木。
/// @note  たき火の形（薪 9 本、石の輪、熾きと灰）は桜とたき火の Scene と同じ値。焦げた薪・熾き・土・樹皮の絵と石の形は、桜とたき火の Scene の材料を借りる
///        （初めて開くと、材料を作るのに数十秒かかる。作れなければ色だけの材質で置く）。
///        数字のキー: 1 火 off ⇄ on（周りの照らされ方を比べる）、2 風（なし・弱い・強い）、3 夜 ⇄ 夕方。
class DemoFireScene final : public PhotoScene {
public:
    explicit DemoFireScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void OnUpdate(float deltaTime) override;
    void ApplyState();

    Engine::GameObjectHandle m_sun;
    Engine::GameObjectHandle m_fireVolume;
    Engine::GameObjectHandle m_fireLight;
    Engine::GameObjectHandle m_embers;
    std::shared_ptr<Engine::Material> m_logMaterial; ///< 焦げた薪（火 off では割れ目を光らせない）
    float m_logEmission = 0.0f;                      ///< 火 on の薪の発光の強さ
    float m_heatAverage = 0.0f;                      ///< 熱の合計の、ゆっくり追う平均
    bool m_isFireOn = true;
    std::size_t m_windLevel = 0;
    bool m_isDusk = false;
};
