#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"
#include "Game/Photo/PhotoSurfaceTextures.h"

namespace Engine {
    class Mesh;
    class TerrainHeightField;
} // namespace Engine

struct PhotoSakuraAssets;

/// @brief 撮影用の Scene「桜とたき火」（ユーザーの絵から。LT12 の plan09/final_photo_sakura.md）。草の生えていない土の開けた所に桜が 1 本、木から花びらが散り、
///        横にたき火、周りに草、奥に山。
/// @note  地形（真ん中の土の円、周りの草の層、外側の山並み）・桜（レーン N の手続き生成の木）・草（草の束を散らした物）は、GameMain が作った材料
///        （PhotoKit::m_sakuraAssets。PhotoSakuraAssets.h）を置く。材料が無いときは、平らな仮の地面（草の色の板と、土の色の円）にする。
///        草木の風の揺れは、Engine に風が入ったら on にする（今の草木のシェーダーには風が無い）。花びらは、花の板の
///        位置から、向きを変えながらひらひら落ちて光を受ける 3D の板（PhotoFallingPetals）。たき火は、炎・火の粉・煙の粒と、明るさが揺らぐ橙の点光源、薪と石の輪と、光る熾き。
///        数字のキー: 1 時間（昼・夕方・流れる（1 日 4 分））、2 花びら（なし・ふつう・多い）、3 風（なし・弱い・強い。今は花びらと煙と火の粉が流れる向きと強さ。N の風が入ったら
///        草木も揺らす）、4 影（レイの影 ⇄ シャドウマップ）。C でカメラを 4 か所（絵と同じ正面、たき火に寄った所、桜を見上げる所、引いて山を背にした所）に替える。
class DemoSakuraScene final : public PhotoScene {
public:
    explicit DemoSakuraScene(const PhotoContext& context);

    /// @brief この場面の間だけ MSAA を 2 にする（草と森の重さで 16 ms に収めるため。2026-12-11。出るときに PhotoController が元の数に戻す）。
    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void OnUpdate(float deltaTime) override;

    /// @brief 地面を作る（材料があれば地形と桜と草、無ければ仮の地面と木の置き場所）。
    void CreateGround();
    /// @brief 地形・草・桜を置く（材料から）。
    void CreateTerrainAndTree(const PhotoSakuraAssets& sakura);
    /// @brief たき火（石の輪、薪、熾き、炎・火の粉・煙の粒、点光源）を作る。
    void CreateCampfire();
    /// @brief 花の位置から舞い落ちる 3D の花びらを作る。
    void CreatePetals();
    /// @brief 今の時間（昼・夕方・流れる）の太陽の向きと色と強さ、影の付け方を当てる。
    void ApplySun();
    /// @brief 体積の煙が受ける空の光の色と炎の明るさを、今の昼の度合い（0〜1）に合わせる。
    void ApplyFireDaylight(float daylight);
    /// @brief 今の時間・花びら・風・影を、太陽と空と粒に当て、状態の文を入れる。
    void ApplyState();

    Engine::GameObjectHandle m_sun;
    Engine::GameObjectHandle m_fireLight;
    PhotoSurfaceTextures m_barkSurface;                   ///< 薪に使う樹皮の絵（材料が無ければ空）
    PhotoFireTextures m_fireTextures;                     ///< 熾きと焦げた薪の絵（材料が無ければ空）
    Engine::GameObjectHandle m_fireVolume; ///< 体積の火（FireVolumeComponent）
    std::vector<std::shared_ptr<Engine::Mesh>> m_stoneMeshes; ///< たき火の石の形（材料の割れた石。無ければ球）
    Engine::GameObjectHandle m_fallingPetals;              ///< 舞い落ちる花びら（PhotoFallingPetals）
    std::shared_ptr<const Engine::TerrainHeightField> m_petalField; ///< 花びらが着く地面（桜が無ければ nullptr）
    Engine::Vector3 m_petalOrigin;                         ///< 花びらの GameObject の位置（地形の原点）
    std::vector<Engine::Vector3> m_petalSpawnPoints;       ///< 花びらが散り始める点（ワールド。桜が無ければ空）
    float m_treeHeight = 0.0f;     ///< 置いた桜の高さ（m。桜が無ければ 0）
    float m_treeCrownWidth = 0.0f; ///< 置いた桜の冠の幅（m）
    float m_time = 0.0f;         ///< たき火の明かりを揺らす時間（Scene の Update の Δ の和。一時停止の間は止まる）
    float m_fireHeatAverage = 0.0f; ///< 体積の火の熱の合計を、ゆっくり追った平均（明かりの強さの比の元。H4）
    std::size_t m_timeMode = 0;  ///< 時間（0 昼、1 夕方、2 流れる。キー 1）
    float m_dayDegrees = 20.0f;  ///< 流れる時間の、1 日の角度（度。0 が日の出、180 が日の入り）
    float m_appliedDayDegrees = -1.0f; ///< 太陽に当てた 1 日の角度（刻み。-1 はまだ）
    std::size_t m_petalLevel = 1; ///< 花びらの量（0 なし、1 ふつう、2 多い。2）
    std::size_t m_windLevel = 1;  ///< 風（0 なし、1 弱い、2 強い。3）
    bool m_isRayTraced = true;   ///< レイの影か（4）
};
