#pragma once

#include <cstdint>
#include <string_view>

#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    class GameObject;
    class Scene;
} // namespace Engine

struct PhotoKit;

/// @brief 描画の基準の場面（RenderBaselineTestScene）の視点。見せ方は、どれか 1 つの視点を選ぶ。
/// @note  main 系の見せ方（main・main_*）と、空・時刻・天気の見せ方は Main を選び、RenderBaselineTestScene が main の物を置く（Terrain も main の物を置いてから
///        地形を足す）。ほかの視点の物は、この見出しの関数が置く
///        （DemoScene の既定では止めていた見本を、その視点のときだけ置く）。どの視点でも、カメラと太陽と説明の文は RenderBaselineTestScene が置く。
enum class RenderBaselineView : std::uint8_t {
    Main,   ///< DemoScene の既定の配置（RenderBaselineTestScene の CreateMainObjects）
    Pbr,    ///< PBR の見本（粗さ × 金属の球の列、濡れの列、出っ張りの板、発光の縞の球、glTF の PBR の箱。DemoScene の CreatePbrSamples）
    Lights, ///< たくさんの光の見本（ManyLightsSample の 1,024 個の点光源と、光を受ける影の地面。DemoScene の CreateManyLights）
    Dark,   ///< 暗い部屋（カメラを囲む部屋、箱、懐中電灯。カメラの自動の露出と夜の青み。DemoScene の CreateDarkRoom）
    Misc,   ///< 溶ける見本の球、glTF の箱と親子、UI の 9 スライスと入れ子、計算の熱の板（DemoScene の Dissolve・Gltf・Ui・Compute の見本）
    /// main の物に、地形の見本（丘と小川、水面と滝、草木、川霧、野火、滝つぼの水しぶき）を足す（DemoScene の CreateTerrainSample。RenderBaselineTerrainView.h）
    Terrain,
};

/// @brief 視点のカメラの置き場所と見る点。
struct RenderBaselineCamera {
    Engine::Vector3 m_position;
    Engine::Vector3 m_target;
};

/// @brief main の視点のカメラの位置（原点を見る。DemoScene の読み込んだときの視点）。main の Marker の 1 つ目と人形の前は、この位置へ向ける。
constexpr Engine::Vector3 kRenderBaselineMainCameraPosition(0.0f, 2.5f, -5.0f);

/// @brief 影の地面の面の高さ（main の形の見本とスポットの光もこの高さを使う）。
constexpr float kRenderBaselineGroundY = -2.75f;

/// @brief トゥーンの球のモデルと、Lit の球と Add の Toon の球の色（main の球と、misc の溶ける球で使う）。
constexpr std::string_view kRenderBaselineBallModelPath = "Models/ToonBall/ToonBall.obj";
constexpr Engine::Vector4 kRenderBaselineBallColor(1.0f, 0.6f, 0.25f, 1.0f);

/// @brief 視点のカメラを返す。
[[nodiscard]] RenderBaselineCamera GetRenderBaselineCamera(RenderBaselineView view);

/// @brief Lit の球（main の手前の左の球。トゥーンの球と比べる、やわらかい反射の付いた Lit）を置く。
/// @return 置いた物（misc は、これに溶ける見本 DissolveSample を付ける）
Engine::GameObject& CreateRenderBaselineLitBall(Engine::Scene& scene, const PhotoKit& kit);

/// @brief 影の地面（影を受けるだけの平面。影を落とさない）を置く。
void CreateRenderBaselineShadowGround(Engine::Scene& scene, const PhotoKit& kit);

/// @brief pbr の視点の物を置く。
void CreateRenderBaselinePbrView(Engine::Scene& scene, const PhotoKit& kit);

/// @brief lights の視点の物を置く。
void CreateRenderBaselineLightsView(Engine::Scene& scene, const PhotoKit& kit);

/// @brief dark の視点の物を置き、カメラに自動の露出と夜の青みを入れる。
/// @param camera MainCamera（CameraComponent を持つ物）
void CreateRenderBaselineDarkView(Engine::Scene& scene, const PhotoKit& kit, Engine::GameObject& camera);

/// @brief misc の視点の物を置く。
void CreateRenderBaselineMiscView(Engine::Scene& scene, const PhotoKit& kit);

/// @brief 時刻の見本の段（DemoScene の CycleTimeOfDay（K）を、読み込んだ直後に stage 回呼んだ後と同じ値）を、太陽と空に入れる。
/// @param sun    Sun（LightComponent を持つ物。読み込んだときの向きと色のまま）
/// @param camera MainCamera（SkyComponent を持つ物）
/// @param stage  0 既定（何も変えない）、1 朝、2 昼、3 夕方、4 夜（平行光源を月にする）
void ApplyRenderBaselineTimeOfDay(Engine::GameObject& sun, Engine::GameObject& camera, std::uint8_t stage);

/// @brief 天気（Scene::GetWeather に入れる。値は DemoScene の撮影の差分と同じ）。
enum class RenderBaselineWeather : std::uint8_t {
    Clear,        ///< 晴れ（既定。何も変えない）
    HeightFog,    ///< 高さの霧（shot12_heightfog.patch）
    Rain,         ///< 雨と風（shot12_rain.patch）
    Snow,         ///< 雪と風（shot12_snow.patch）
    RainArea,     ///< 雨雲の下だけの雨（shot12_rainarea.patch。DemoScene の天気の見本の段 4）
    Thunderstorm, ///< 雨と、決まった時刻の雷 1 回（shot12_lightning.patch。雷は RenderBaselineTestScene の OnUpdate が落とす）
};

/// @brief 雷雨の雷を落とす時刻（読み込んでからの秒。shot12_lightning.patch と同じ 1.4 秒。最初のフレームは 0 秒で、1 フレーム 1/30 秒なら 43 フレーム目の直前）。
constexpr float kRenderBaselineLightningDelay = 1.4f;

/// @brief 天気を入れる。
/// @param cameraPosition MainCamera の位置（雨雲の下の円の中心を、ここからずらして決める）
void ApplyRenderBaselineWeather(Engine::Scene& scene, RenderBaselineWeather weather, const Engine::Vector3& cameraPosition);

/// @brief 雷雨の雷の落ちる地面の点（shot12_lightning.patch と同じ。向きはカメラの前方の少し左に決め、距離は DemoScene の雷の乱数の 2 つ目の値で決める）。
[[nodiscard]] Engine::Vector3 GetRenderBaselineLightningGroundPoint(const Engine::Vector3& cameraPosition);
