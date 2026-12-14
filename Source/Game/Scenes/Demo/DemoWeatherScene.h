#pragma once

#include <cstddef>

#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Game/Scenes/Demo/DemoLandscapeScene.h"

/// @brief 撮影用の Scene「天気」（作品 1 の 4。天気の見た目 w1〜w5）。草地の小屋と石と木の周りで、晴れ・雨・雪・霧・雷を切り替える（遠景は大気の空の Scene と同じ）。
/// @note  雨と雪は WeatherSystem の強さ、霧は高さの霧、雷は WeatherSystem::TriggerLightning（雷のときは 4 秒ごとに落とす。キー 3 ですぐ落とす）。
///        小屋と石と木は濡れの Component を持ち、雨で濡れる。
///        数字のキー: 1 天気（晴れ → 雨 → 雪 → 霧 → 雷）、2 風（なし ⇄ 強い）、3 雷をすぐ落とす（雷のときだけ）、4 稲妻を止める ⇄ 戻す（雷のときだけ。
///        止めている間は、毎フレーム同じ所に雷を落とし直して、稲妻と光を出したままにする。稲妻の形は毎フレーム替わる（形の種は WeatherSystem が持つ）。F9 で撮るため）。
class DemoWeatherScene final : public DemoLandscapeScene {
public:
    explicit DemoWeatherScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void OnUpdate(float deltaTime) override;
    void ApplyState();
    void TriggerLightning();

    Engine::GameObjectHandle m_sun;
    std::size_t m_weatherIndex = 1;
    bool m_isWindy = false;
    float m_lightningTimer = 0.0f;
    std::size_t m_lightningCount = 0;
    bool m_isLightningHeld = false; ///< 稲妻を止めているか
    Engine::Vector3 m_heldGround;   ///< 止めている稲妻の落ちる所
};
