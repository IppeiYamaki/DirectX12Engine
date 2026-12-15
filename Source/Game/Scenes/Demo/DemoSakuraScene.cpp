#include "Game/Scenes/Demo/DemoSakuraScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Terrain/TerrainLayers.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/FireVolumeComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/TerrainComponent.h"
#include "Engine/Scene/Components/VegetationComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Photo/PhotoFallingPetals.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoSakuraAssets.h"

namespace {
    // 絵（LT12 の tests/tools/make_photo_textures.py が作る自作の絵。Assets/README.md）
    constexpr std::string_view kPetalTexturePath = "Textures/PhotoPetal.png";
    constexpr std::string_view kBlossomTexturePath = "Textures/PhotoBlossom.png";
    // 地形の層の絵（DemoScene の地形の見本と同じ。Assets/README.md）
    constexpr std::string_view kGrassBaseColorPath = "Textures/Terrain/Grass_BaseColor.png";
    constexpr std::string_view kGrassSurfacePath = "Textures/Terrain/Grass_Surface.png";
    constexpr std::string_view kRockBaseColorPath = "Textures/Terrain/Rock_BaseColor.png";
    constexpr std::string_view kRockNormalPath = "Textures/Terrain/Rock_Normal.png";
    constexpr std::string_view kRockSurfacePath = "Textures/Terrain/Rock_Surface.png";
    /// @brief 地形の層（0 草、1 土、2 岩）の土の色と粗さ、層ごとの絵の 1 枚の大きさ（m）と、高さで混ぜる強さ。
    const Engine::Vector3 kDirtColor(0.42f, 0.33f, 0.24f);
    constexpr float kDirtRoughness = 0.92f;
    constexpr std::string_view kLeafTexturePath = "Textures/PhotoLeaf.png";
    constexpr std::string_view kGravelBaseColorPath = "Textures/Terrain/Gravel_BaseColor.png";
    constexpr std::string_view kGravelSurfacePath = "Textures/Terrain/Gravel_Surface.png";
    /// @brief 地形の LOD の距離（m。山まで見えるように、遠くまで細かくする）。
    constexpr std::array<float, 3> kNearLodDistances = { 40.0f, 80.0f, 140.0f };
    constexpr std::array<float, 3> kFarLodDistances = { 220.0f, 420.0f, 700.0f };
    /// @brief カメラの遠い面（m。遠くの山並みまで入れる）。
    constexpr float kFarClip = 2500.0f;
    /// @brief この場面の MSAA の数（草と森の切り抜きの縁の重さを下げるため、4 から 2 にした。2026-12-11）。
    constexpr std::uint32_t kMsaaSampleCount = 2;
    /// @brief 草の色（草木の標準のシェーダーの基本色）と、描く距離（m）。
    const Engine::Vector4 kGrassColor(0.42f, 0.62f, 0.22f, 1.0f);
    // 草の下の地面（間引いて地面が見える所で、草の見た目の色に近いように、2026-12-11 に暗く・緑に寄せた。前は 0.20, 0.31, 0.10）
    const Engine::Vector3 kMeadowColor(0.14f, 0.23f, 0.075f);
    const Engine::Vector3 kFarMeadowColor(0.12f, 0.20f, 0.07f); // 遠くの草地（低い角度の照り返しで白くならないように暗くする）
    constexpr float kGrassLodDistance = 8.0f; // 草を軽い形に替える距離（2026-12-11 に 16 m から縮めた）
    // 草木の重さの値（2026-12-11 に軽くし、草は近くから間引くようにした。前の値は、草が描く距離 115 m・間引きなし、森が LOD の距離 110/260 m・3 段。インスペクターの草木の欄で変えて比べられる）
    /// @brief 草の描く距離（m）と、遠くほど本数を減らす間引き（始める距離、終わる距離、終わりより先に残る割合）。
    constexpr float kGrassMaxDistance = 70.0f;
    constexpr Engine::VegetationThinning kGrassThinning{ 8.0f, 50.0f, 0.2f };
    /// @brief 山の森の LOD の段を下げる距離（m。段 0→1、1→2、2→3）と描く距離（m）。
    constexpr std::array<float, 3> kForestLodDistances = { 40.0f, 120.0f, 300.0f };
    constexpr float kForestMaxDistance = 1400.0f;
    /// @brief 太陽の円の大きさと集まり（実物に近い小さな円。にじみはブルームに任せる。段 5 の U2）と、霞の距離の倍率（遠い山ほど青く薄く。U1）。
    constexpr float kSunSize = 0.012f;
    constexpr float kSunSizeConvergence = 9.0f;
    constexpr float kHazeDistanceScale = 12.0f;
    /// @brief 土の絵に掛ける色（湿った落ち着いた茶にする。段 5 の U4）。
    const Engine::Vector3 kDirtTint(0.58f, 0.48f, 0.40f);
    /// @brief 桜の樹皮の色と、花の板の色（花の絵に掛ける）。
    const Engine::Vector4 kBarkColor(1.0f, 0.95f, 0.92f, 1.0f); // 樹皮の絵に掛ける
    const Engine::Vector4 kBlossomColor(1.0f, 0.93f, 0.86f, 1.0f); // 空の青い光で紫に寄らないように、少し暖かくする

    /// @brief 木の根元（土の円の真ん中から少し右奥。絵の幹の位置）。
    const Engine::Vector3 kTreePosition = kPhotoSakuraTreePosition;
    /// @brief たき火の真ん中（幹の左手前）。
    const Engine::Vector3 kFirePosition = kPhotoSakuraFirePosition;
    /// @brief 土の円の半径（m。草の生えていない所）。
    constexpr float kClearingRadius = 6.0f;
    /// @brief 仮の地面の 1 辺（m。N の地形が入ったら地形に替える）。
    constexpr float kGroundSize = 400.0f;

    /// @brief 花びらが出る所（樹冠の高さ）と、その球の半径（m）。
    constexpr float kPetalHeight = 3.8f;
    constexpr float kPetalSpawnRadius = 2.8f;
    /// @brief 花の板の位置から花びらが出る球の半径（m。冠の外へ出すぎないように小さくする）。
    constexpr float kPetalBlossomRadius = 0.5f;
    /// @brief 夜の、煙の粒の明るさの下限（真っ黒にはしない）。
    /// 体積の煙が受ける空の明るさの下限（夜も、炎の照り返しのほかに少しだけ見える）
    constexpr float kNightSmokeLight = 0.08f;
    /// 体積の煙が昼に受ける空の明るさの色
    const Engine::Vector3 kDaySmokeColor(0.32f, 0.31f, 0.30f);
    /// 夜の炎の明るさ（体積の火の明るさの倍率）と、昼に掛ける倍率（明るい空と地面の中でも炎が薄く見えないように。火の F6 の K3）
    constexpr float kNightFireBrightness = 32.0f;
    constexpr float kDayFireBrightnessScale = 4.0f;
    /// キー 3 の風の、体積の火の風の速さ（m/秒。粒の加速の値に掛ける）
    constexpr float kFireWindScale = 0.8f;
    /// @brief 炎の舌の数（真ん中の 1 本 + まわり）と、1 本が 1 秒に出す粒の数。
    /// @brief 薪 1 本の形（火の F4 の H1。角度はたき火の真ん中から見た向き、傾きは立てた向きから倒す角度）。
    struct LogShape {
        float m_angleDegrees; ///< 真ん中から見た向き（度。0 で +X）
        float m_offset;       ///< 真ん中から薪の中心までの距離（m）
        float m_height;       ///< 薪の中心の高さ（m）
        float m_tiltDegrees;  ///< 傾き（度。上の端が真ん中へ寄る向き）
        float m_length;       ///< 長さ（m）
        float m_radius;       ///< 半径（m）
    };
    /// @brief 薪 9 本（太い 5 本を外へ倒して上の端を真ん中に寄せ、細い 4 本をその上に渡す。角度と太さは少しずつ乱した決まった値）。体積の火の薪の上限（10）に収める
    constexpr std::array<LogShape, 9> kLogs = { {
        { 14.0f, 0.27f, 0.17f, 62.0f, 0.92f, 0.075f },
        { 83.0f, 0.29f, 0.16f, 65.0f, 0.86f, 0.068f },
        { 160.0f, 0.26f, 0.18f, 60.0f, 0.95f, 0.080f },
        { 228.0f, 0.28f, 0.17f, 64.0f, 0.84f, 0.065f },
        { 301.0f, 0.27f, 0.16f, 61.0f, 0.90f, 0.072f },
        { 40.0f, 0.08f, 0.31f, 80.0f, 0.66f, 0.042f },
        { 125.0f, 0.10f, 0.29f, 78.0f, 0.58f, 0.038f },
        { 205.0f, 0.06f, 0.33f, 82.0f, 0.62f, 0.045f },
        { 275.0f, 0.11f, 0.30f, 79.0f, 0.55f, 0.035f },
    } };
    /// @brief 花びらの量ごとの、毎秒に出す数（なし・ふつう・多い）。
    constexpr std::array<float, 3> kPetalRates = { 0.0f, 45.0f, 130.0f };
    /// @brief 風ごとの、横へ押す加速度（m/s²。なし・弱い・強い。+X の向き）。
    constexpr std::array<float, 3> kWindAccelerations = { 0.0f, 0.6f, 1.6f };

    /// @brief たき火の明かりの色と、明るさの真ん中の値と、届く範囲（m）。
    const Engine::Vector3 kFireLightColor(1.0f, 0.52f, 0.22f);
    constexpr float kFireLightIntensity = 2.6f;
    constexpr float kFireLightRange = 7.0f;
    /// 熱の合計の平均を追う速さ（1/秒。小さいほどゆっくり。平均との比で明かりが揺れる）
    constexpr float kFireHeatFollowRate = 0.6f;
    /// 熱の比を明るさに写す指数（1 なら比のまま。小さいほど揺れが穏やか）
    constexpr float kFireHeatResponse = 0.8f;
    /// 明かりの高さの範囲（m。地面からの高さ。熱の中心が低すぎても高すぎても、ここに収める）
    constexpr float kFireLightMinHeight = 0.25f;
    constexpr float kFireLightMaxHeight = 1.0f;

    /// @brief 昼と夕方の太陽（高さと方角は度。方角 0 で奥（+Z）の空、90 で右（+X）の空）。
    constexpr float kDaySunElevation = 30.0f;
    constexpr float kDaySunAzimuth = 335.0f; // 正面の左奥の空（カメラ 1 に太陽が入る）
    constexpr float kDaySunIntensity = 3.0f;
    const Engine::Vector3 kDaySunColor(1.0f, 0.97f, 0.92f);
    constexpr float kDuskSunElevation = 14.0f;
    constexpr float kDuskSunAzimuth = 300.0f;
    constexpr float kDuskSunIntensity = 2.0f;
    const Engine::Vector3 kDuskSunColor(1.0f, 0.6f, 0.34f);

    /// @brief 時間が流れるときの 1 日の長さ（秒）と、太陽を動かす刻み（度。空から作る環境の光を作り直す回数を抑える）と、昼の一番高い所（度）。
    constexpr float kDaySeconds = 240.0f;
    constexpr float kSunStepDegrees = 1.0f;
    constexpr float kSunPeakElevation = 58.0f;
    /// @brief 夜の月（正面のカメラ 1 の空に入る向き。方角 0 が奥（+Z）。高さと方角は度）。太陽が地平線の下にある間だけ出す。
    constexpr float kMoonElevation = 25.0f;
    constexpr float kMoonAzimuth = 18.0f;
    constexpr std::array<const wchar_t*, 3> kTimeNames = { L"昼", L"夕方", L"流れる" };
    constexpr std::array<const wchar_t*, 3> kPetalNames = { L"なし", L"ふつう", L"多い" };
    constexpr std::array<const wchar_t*, 3> kWindNames = { L"なし", L"弱い", L"強い" };
} // namespace

DemoSakuraScene::DemoSakuraScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Sakura, context, L"桜とたき火（土の開けた所の桜、散る花びら、たき火、草、山）",
          L"1: 時間（昼・夕方・流れる（1 日 4 分））　2: 花びら（なし・ふつう・多い）　3: 風（なし・弱い・強い）　4: レイの影 ⇄ シャドウマップ") {}

PhotoRenderOverrides DemoSakuraScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_msaaSampleCount = kMsaaSampleCount;
    return overrides;
}

void DemoSakuraScene::BuildScene() {
    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(kDaySunElevation, kDaySunAzimuth), kDaySunIntensity);
    sun.SetShadowDistance(40.0f);
    m_sun = sun.GetGameObject().GetHandle();

    // 空から作る環境の光（9e1c）。日の当たらない幹の裏と土も、空の光で照らす
    Engine::SkyComponent& sky = GetCameraObject().GetComponent<Engine::SkyComponent>();
    sky.SetEnvironmentLightingEnabled(true);
    sky.SetSunSize(kSunSize);
    sky.SetSunSizeConvergence(kSunSizeConvergence);
    sky.SetHazeDistanceScale(kHazeDistanceScale);
    sky.SetMoonElevation(kMoonElevation);
    sky.SetMoonAzimuth(kMoonAzimuth);

    GetCamera().SetClipPlanes(Engine::CameraComponent::kDefaultNearZ, kFarClip);
    CreateGround();
    CreateCampfire();
    CreatePetals();

    // カメラの置き場所: 1 は絵と同じ正面（幹とたき火と樹冠）、2 はたき火に寄った所、3 は桜を見上げる所、4 は引いて奥の山を背にした所
    SetCameraPoses({
        { Engine::Vector3(-1.2f, 2.7f, -15.0f), Engine::Vector3(0.0f, 3.6f, 0.5f), 58.0f },
        { Engine::Vector3(-3.4f, 0.9f, -3.4f), Engine::Vector3(-2.0f, 0.45f, -1.2f), 45.0f },
        { Engine::Vector3(-0.5f, 0.6f, -3.0f), Engine::Vector3(0.8f, 4.5f, 0.5f), 60.0f },
        { Engine::Vector3(10.0f, 6.0f, -24.0f), Engine::Vector3(-1.0f, 6.0f, 8.0f), 55.0f },
    });
    ApplyState();
}

void DemoSakuraScene::CreateGround() {
    // 材料は、この Scene を初めて開いたときに 1 回だけ作られる（Debug で数十秒）
    const std::shared_ptr<const PhotoSakuraAssets> sakura = GetKit().m_loadSakuraAssets ? GetKit().m_loadSakuraAssets() : nullptr;
    if (sakura != nullptr && GetKit().m_terrainShader != nullptr) {
        CreateTerrainAndTree(*sakura);
        return;
    }
    const PhotoMeshes& meshes = GetKit().m_meshes;
    // 材料が無いとき（作れなかった）の仮の地面: 周りは草の色の板、真ん中は土の色の円
    CreateMeshObject("Ground", meshes.m_plane, MakePbr(Engine::Vector4(0.27f, 0.38f, 0.16f, 1.0f), 0.0f, 0.95f), Engine::Vector3(0.0f, 0.0f, 0.0f),
        Engine::Vector3(kGroundSize, 1.0f, kGroundSize));
    CreateMeshObject("Clearing", meshes.m_cylinder, MakePbr(Engine::Vector4(0.36f, 0.30f, 0.24f, 1.0f), 0.0f, 0.95f), Engine::Vector3(0.0f, 0.0f, 0.0f),
        Engine::Vector3(kClearingRadius * 2.0f, 0.02f, kClearingRadius * 2.0f));
    // 木の置き場所（材料が無いときは、木を置かない）
    Engine::GameObject& treeSlot = CreateObject("TreeSlot_Sakura");
    treeSlot.GetTransform().SetLocalPosition(kTreePosition);
}

void DemoSakuraScene::CreateTerrainAndTree(const PhotoSakuraAssets& sakura) {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const auto createTerrain = [this](std::string name, const PhotoSakuraTerrain& source, const std::array<float, 3>& lodDistances,
                                   std::span<const Engine::TerrainLayerDesc> layers) -> Engine::GameObject& {
        Engine::GameObject& terrain = CreateObject(std::move(name));
        terrain.GetTransform().SetLocalPosition(source.m_origin);
        Engine::TerrainComponent& component = terrain.AddComponent<Engine::TerrainComponent>();
        component.SetTerrain(source.m_field, source.m_meshes);
        component.SetLodDistances(lodDistances);
        auto material = std::make_shared<Engine::Material>(GetKit().m_terrainShader, Engine::Vector4(kDirtColor.x, kDirtColor.y, kDirtColor.z, 1.0f));
        material->SetRoughness(kDirtRoughness);
        component.SetMaterial(std::move(material));
        component.SetSurfaceMaps(source.m_surfaceMaps);
        component.SetLayers(layers);
        return terrain;
    };
    const auto makeLayer = [&assets](std::string_view baseColor, std::string_view surface, float tileSize, float heightBlend) {
        Engine::TerrainLayerDesc layer;
        layer.m_baseColorTexture = assets.LoadTexture(baseColor);
        if (!surface.empty()) {
            layer.m_surfaceTexture = assets.LoadTexture(surface, Engine::TextureColorSpace::Data);
        }
        layer.m_tileSize = tileSize;
        layer.m_heightBlend = heightBlend;
        return layer;
    };

    // 草の下と遠くの草地は、草の平均に近い一色（草を描く距離の境が目立たない）
    const auto makeFlatLayer = [](const Engine::Vector3& color) {
        Engine::TerrainLayerDesc layer;
        layer.m_baseColor = color;
        layer.m_roughness = 0.95f;
        layer.m_heightBlend = 0.4f;
        return layer;
    };

    // 近くの地形（層は 0 草、1 土、2 砂利、3 積もった花びら）
    std::array<Engine::TerrainLayerDesc, 4> nearLayers = {
        makeFlatLayer(kMeadowColor),
        Engine::TerrainLayerDesc{ sakura.m_dirtSurface.m_baseColor, sakura.m_dirtSurface.m_normal, sakura.m_dirtSurface.m_surface },
        makeLayer(kGravelBaseColorPath, kGravelSurfacePath, 1.6f, 0.8f),
        Engine::TerrainLayerDesc{ sakura.m_dirtSurface.m_baseColor, sakura.m_dirtSurface.m_normal, sakura.m_dirtSurface.m_surface },
    };
    nearLayers[1].m_tileSize = 3.4f;
    nearLayers[1].m_normalStrength = 1.5f;
    nearLayers[1].m_heightBlend = 0.6f;
    nearLayers[1].m_baseColor = kDirtTint;
    // 根元の層も同じ土にする（積もった花びらは、絵に描かず、地面に置いた花びらの板で見せる）
    nearLayers[3].m_tileSize = nearLayers[1].m_tileSize;
    nearLayers[3].m_normalStrength = nearLayers[1].m_normalStrength;
    nearLayers[3].m_heightBlend = nearLayers[1].m_heightBlend;
    nearLayers[3].m_baseColor = kDirtTint;
    Engine::GameObject& nearTerrain = createTerrain("NearTerrain", sakura.m_nearTerrain, kNearLodDistances, nearLayers);

    // 遠くの地形（層は 0 草、1 岩、2 森の地面）
    std::array<Engine::TerrainLayerDesc, 3> farLayers = {
        makeFlatLayer(kFarMeadowColor),
        makeLayer(kRockBaseColorPath, kRockSurfacePath, 60.0f, 0.5f),
        Engine::TerrainLayerDesc{},
    };
    farLayers[1].m_baseColor = Engine::Vector3(0.60f, 0.60f, 0.56f); // 低い角度の照り返しで、尾根が白く飛ばないように（段 5 の U1 で少し暗くした）
    farLayers[1].m_isTriplanar = true; // 山の急な所に出る層なので、三平面で貼って、絵を伸ばさない
    farLayers[2].m_baseColor = Engine::Vector3(0.15f, 0.21f, 0.10f); // 森の下の地面（霞と合わせて、山が黒い塊に見えないように。段 5 の U1）
    farLayers[2].m_roughness = 0.95f;
    Engine::GameObject& farTerrain = createTerrain("FarTerrain", sakura.m_farTerrain, kFarLodDistances, farLayers);

    // 草木の型を 1 つ足す（Material のシェーダーは使われず、値とテクスチャだけが効く）
    const auto addPlants = [](Engine::VegetationComponent& plants, const PhotoSakuraPlantType& source, std::shared_ptr<Engine::Material> material,
                               const std::array<float, 3>& lodDistances, float maxDistance, const Engine::VegetationThinning& thinning = {}) {
        Engine::VegetationMeshTypeDesc desc;
        for (const PhotoSakuraLodMeshes& lods : source.m_variants) {
            Engine::VegetationMeshVariant& variant = desc.m_variants.emplace_back();
            for (std::uint32_t lod = 0; lod < source.m_lodCount; ++lod) {
                variant.m_lodMeshes[lod] = lods[lod];
            }
        }
        desc.m_lodCount = source.m_lodCount;
        desc.m_lodDistances = lodDistances;
        desc.m_maxDistance = maxDistance;
        desc.m_thinning = thinning;
        desc.m_material = std::move(material);
        if (const std::optional<std::uint32_t> type = plants.AddMeshType(desc)) {
            plants.SetInstances(*type, source.m_instances);
        }
    };
    const auto makeCutout = [this, &assets](const Engine::Vector4& color, std::string_view texture, float roughness) {
        auto material = MakePbr(color, 0.0f, roughness);
        material->SetBaseColorTexture(assets.LoadTexture(texture));
        material->SetAlphaMode(Engine::AlphaMode::Cutout);
        material->SetDoubleSided(true);
        return material;
    };

    // 近くの草木（地形の子。置き場所は地形のローカルなので、そのまま地面に乗る。風の揺れは、草木の風が Engine に入ったら on にする）
    Engine::GameObject& nearPlantsObject = CreateObject("NearPlants");
    nearPlantsObject.GetTransform().SetParent(&nearTerrain.GetTransform(), false);
    Engine::VegetationComponent& nearPlants = nearPlantsObject.AddComponent<Engine::VegetationComponent>();
    const auto makeGrass = [this](const Engine::Vector4& color) {
        auto material = MakePbr(color, 0.0f, 0.85f);
        material->SetDoubleSided(true);
        return material;
    };
    addPlants(nearPlants, sakura.m_tallGrass, makeGrass(kGrassColor), { kGrassLodDistance, 80.0f, 81.0f }, kGrassMaxDistance, kGrassThinning);
    addPlants(nearPlants, sakura.m_shortGrass, makeGrass(Engine::Vector4(0.50f, 0.68f, 0.26f, 1.0f)), { kGrassLodDistance, 80.0f, 81.0f }, kGrassMaxDistance, kGrassThinning);
    auto rockMaterial = MakePbr(Engine::Vector4(0.62f, 0.60f, 0.56f, 1.0f), 0.0f, 0.9f);
    rockMaterial->SetBaseColorTexture(assets.LoadTexture(kRockBaseColorPath));
    addPlants(nearPlants, sakura.m_rocks, std::move(rockMaterial), { 40.0f, 80.0f, 81.0f }, 60.0f);
    // 地面の花びらは、強い日差しで白く飛ばないように、木の花より少し暗くする
    addPlants(nearPlants, sakura.m_petals, makeCutout(Engine::Vector4(0.80f, 0.72f, 0.68f, 1.0f), kPetalTexturePath, 0.7f), { 40.0f, 80.0f, 81.0f }, 45.0f);
    for (const PhotoSakuraLodMeshes& lods : sakura.m_rocks.m_variants) {
        m_stoneMeshes.push_back(lods[0]);
    }

    // 山の森（遠くの地形の子。樹皮と葉は同じ置き場所の 2 つの型）
    Engine::GameObject& forestObject = CreateObject("Forest");
    forestObject.GetTransform().SetParent(&farTerrain.GetTransform(), false);
    Engine::VegetationComponent& forest = forestObject.AddComponent<Engine::VegetationComponent>();
    addPlants(forest, sakura.m_forestBark, MakePbr(Engine::Vector4(0.20f, 0.15f, 0.11f, 1.0f), 0.0f, 0.9f), kForestLodDistances, kForestMaxDistance);
    addPlants(forest, sakura.m_forestLeaves, makeCutout(Engine::Vector4(0.62f, 0.78f, 0.55f, 1.0f), kLeafTexturePath, 0.75f), kForestLodDistances, kForestMaxDistance);

    // 桜（レーン N の手続き生成の木。サブメッシュ 0 は樹皮（自作の色と法線の絵）、1 は花の板（花の塊の絵を切り抜きと両面で貼る））
    auto barkMaterial = MakePbr(kBarkColor, 0.0f, 1.0f);
    barkMaterial->SetBaseColorTexture(sakura.m_barkSurface.m_baseColor);
    barkMaterial->SetNormalTexture(sakura.m_barkSurface.m_normal);
    barkMaterial->SetMetallicRoughnessTexture(sakura.m_barkSurface.m_surface); // 金属の値が 0 なので、B（高さ）は効かない
    barkMaterial->SetOcclusionTexture(sakura.m_barkSurface.m_surface);
    Engine::GameObject& tree = CreateObject("Sakura");
    tree.GetTransform().SetLocalPosition(kTreePosition + Engine::Vector3(0.0f, sakura.m_treeGroundHeight - 0.05f, 0.0f));
    Engine::MeshRenderer& renderer = tree.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(sakura.m_treeMesh);
    // 花は粗くして、日差しの照り返しが白い点にならないようにする（段 5 の U3）
    renderer.SetMaterials({ barkMaterial, makeCutout(kBlossomColor, kBlossomTexturePath, 0.97f) });
    // 地面を這う根（幹の付け根から伸びる管。樹皮の絵をそのまま使う。段 5 の U5）
    if (sakura.m_rootMesh != nullptr) {
        Engine::GameObject& roots = CreateObject("SakuraRoots");
        roots.GetTransform().SetLocalPosition(kTreePosition + Engine::Vector3(0.0f, sakura.m_treeGroundHeight - 0.05f, 0.0f));
        Engine::MeshRenderer& rootRenderer = roots.AddComponent<Engine::MeshRenderer>();
        rootRenderer.SetMesh(sakura.m_rootMesh);
        rootRenderer.SetMaterials({ std::move(barkMaterial) });
    }
    m_treeHeight = sakura.m_treeHeight;
    m_treeCrownWidth = sakura.m_treeCrownWidth;
    m_petalField = sakura.m_nearTerrain.m_field;
    m_barkSurface = sakura.m_barkSurface;
    m_fireTextures = sakura.m_fireTextures;
    m_petalOrigin = sakura.m_nearTerrain.m_origin;
    const Engine::Vector3 treeOrigin = kTreePosition + Engine::Vector3(0.0f, sakura.m_treeGroundHeight - 0.05f, 0.0f);
    for (const Engine::Vector3& point : sakura.m_petalSpawnPoints) {
        m_petalSpawnPoints.push_back(treeOrigin + point);
    }
}

void DemoSakuraScene::CreateCampfire() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::AssetManager& assets = GetServices().GetAssetManager();

    // 石の輪（平たい球を 10 個。灰色を少しずつ変える）
    constexpr int kStoneCount = 10;
    constexpr float kStoneRingRadius = 0.62f;
    for (int i = 0; i < kStoneCount; ++i) {
        const float angle = Engine::Math::kPi * 2.0f * static_cast<float>(i) / static_cast<float>(kStoneCount);
        const float shade = 0.24f + 0.04f * static_cast<float>((i * 7) % 3);
        const bool hasStoneMesh = !m_stoneMeshes.empty();
        auto stoneMaterial = MakePbr(hasStoneMesh ? Engine::Vector4(shade * 2.4f, shade * 2.3f, shade * 2.2f, 1.0f) : Engine::Vector4(shade, shade * 0.97f, shade * 0.93f, 1.0f), 0.0f, 0.9f);
        if (hasStoneMesh) {
            stoneMaterial->SetBaseColorTexture(assets.LoadTexture(kRockBaseColorPath));
        }
        const float stoneScale = 0.72f + 0.1f * static_cast<float>((i * 3) % 4);
        CreateMeshObject(std::format("Stone{}", i), hasStoneMesh ? m_stoneMeshes[static_cast<std::size_t>(i) % m_stoneMeshes.size()] : meshes.m_sphere, std::move(stoneMaterial),
            kFirePosition + Engine::Vector3(std::cos(angle) * kStoneRingRadius, 0.07f, std::sin(angle) * kStoneRingRadius),
            hasStoneMesh ? Engine::Vector3(stoneScale, stoneScale, stoneScale) : Engine::Vector3(0.26f, 0.17f, 0.22f),
            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), -angle * 1.7f));
    }
    const bool hasFireTextures = m_fireTextures.m_emberEmissive != nullptr;
    // 灰の山（火の F4 の H3）: 外に広がる明るい灰色の平たい山。熾きの山の下に敷く
    CreateMeshObject("Ash", meshes.m_sphere, MakePbr(Engine::Vector4(0.40f, 0.38f, 0.36f, 1.0f), 0.0f, 0.95f), kFirePosition + Engine::Vector3(0.0f, 0.0f, 0.0f),
        Engine::Vector3(1.15f, 0.08f, 1.15f));
    // 熾きの山（H3）: 内の平たい山。炭の塊の割れ目が光る（発光で、ブルームでにじむ）
    auto emberMaterial = MakePbr(hasFireTextures ? Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f) : Engine::Vector4(0.06f, 0.03f, 0.02f, 1.0f), 0.0f, 0.9f);
    emberMaterial->SetEmissiveColor(Engine::Vector3(1.0f, 0.32f, 0.06f));
    emberMaterial->SetEmissionStrength(hasFireTextures ? 2.4f : 1.1f);
    if (hasFireTextures) {
        emberMaterial->SetBaseColorTexture(m_fireTextures.m_emberBaseColor);
        emberMaterial->SetEmissiveTexture(m_fireTextures.m_emberEmissive);
    }
    CreateMeshObject("Embers", meshes.m_sphere, std::move(emberMaterial), kFirePosition + Engine::Vector3(0.0f, 0.03f, 0.0f), Engine::Vector3(0.78f, 0.12f, 0.78f));

    // 薪 9 本の寄せ掛け（H1）: 外へ倒れた太い 5 本（上の端を真ん中へ寄せる）と、その上に渡した細い 4 本。角度・太さ・長さは決まった種で少し乱す。
    // 焦げた材質（H2）: 円柱の上の端（v = 0）ほど黒い炭で、割れ目が赤く光る。どの薪も上の端を火の中へ向けて置く
    auto logMaterial = MakePbr(Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f), 0.0f, 0.85f);
    if (hasFireTextures) {
        logMaterial->SetBaseColorTexture(m_fireTextures.m_charBaseColor);
        logMaterial->SetEmissiveTexture(m_fireTextures.m_charEmissive);
        logMaterial->SetEmissiveColor(Engine::Vector3(1.0f, 0.28f, 0.05f));
        logMaterial->SetEmissionStrength(3.0f);
    }
    else if (m_barkSurface.m_baseColor != nullptr) {
        logMaterial->SetBaseColorTexture(m_barkSurface.m_baseColor);
        logMaterial->SetNormalTexture(m_barkSurface.m_normal);
    }
    else {
        logMaterial->SetBaseColor(Engine::Vector4(0.30f, 0.20f, 0.12f, 1.0f));
    }
    // 体積の火へ渡す薪（同じ形のカプセル。位置は火の箱の角から。火の F3 の G1）
    Engine::FireVolumeSettings fireSettings;
    const Engine::Vector3 fireBoxMin = kFirePosition - Engine::Vector3(static_cast<float>(Engine::kFireVolumeGridX) * Engine::kFireVolumeCellSize * 0.5f, 0.0f,
                                                           static_cast<float>(Engine::kFireVolumeGridZ) * Engine::kFireVolumeCellSize * 0.5f);
    for (std::size_t i = 0; i < kLogs.size(); ++i) {
        const LogShape& shape = kLogs[i];
        const float angle = Engine::Math::ToRadians(shape.m_angleDegrees);
        const Engine::Vector3 outward(std::cos(angle), 0.0f, std::sin(angle));
        const Engine::Vector3 axis = outward.Cross(Engine::Vector3::Up());
        const Engine::Quaternion rotation = Engine::Quaternion::FromAxisAngle(axis, Engine::Math::ToRadians(shape.m_tiltDegrees));
        const Engine::Vector3 center = kFirePosition + outward * shape.m_offset + Engine::Vector3(0.0f, shape.m_height, 0.0f);
        CreateMeshObject(std::format("Log{}", i), meshes.m_cylinder, logMaterial, center, Engine::Vector3(shape.m_radius * 2.0f, shape.m_length, shape.m_radius * 2.0f), rotation);
        // 円柱の Mesh は高さ 1（y の向き）なので、回した y の向きに長さの半分ずつ伸ばした線分が薪の芯
        const Engine::Vector3 halfAxis = rotation.Rotate(Engine::Vector3::Up()) * (shape.m_length * 0.5f);
        Engine::FireVolumeLog& log = fireSettings.m_logs[i];
        log.m_start = center - halfAxis - fireBoxMin;
        log.m_end = center + halfAxis - fireBoxMin;
        log.m_radius = shape.m_radius;
    }
    fireSettings.m_logCount = static_cast<std::uint32_t>(kLogs.size());

    // 体積の火: 火の箱の底の真ん中をたき火の位置に置く（GPU の流体の計算と、温度から光る色の体積。計算と描画は FireVolumePass）。燃料は薪の表から出す
    Engine::GameObject& fireVolume = CreateObject("FireVolume");
    fireVolume.GetTransform().SetLocalPosition(kFirePosition);
    fireVolume.AddComponent<Engine::FireVolumeComponent>().SetSettings(fireSettings);
    m_fireVolume = fireVolume.GetHandle();

    // 火の粉は体積の火のパスが GPU で描く（流れに沿って舞い上がる。火の F4 の H5）

    // たき火の明かり（橙の点光源。明るさは OnUpdate で揺らす）
    Engine::GameObject& fireLight = CreateObject("FireLight");
    fireLight.GetTransform().SetLocalPosition(kFirePosition + Engine::Vector3(0.0f, 0.55f, 0.0f));
    Engine::LightComponent& light = fireLight.AddComponent<Engine::LightComponent>();
    light.SetType(Engine::LightType::Point);
    light.SetColor(kFireLightColor);
    light.SetIntensity(kFireLightIntensity);
    light.SetRange(kFireLightRange);
    m_fireLight = fireLight.GetHandle();
}

void DemoSakuraScene::CreatePetals() {
    // 花びら: 桜の花の板の位置（無ければ木の置き場所の上）から、向きを変えながらひらひら落ち、太陽とたき火の光を受ける 3D の板（描くのは草木のインスタンス）
    std::vector<Engine::Vector3> points;
    for (const Engine::Vector3& point : m_petalSpawnPoints) {
        points.push_back(point - m_petalOrigin);
    }
    if (points.empty()) {
        points.push_back(kTreePosition + Engine::Vector3(0.0f, kPetalHeight, 0.0f) - m_petalOrigin);
    }
    const float spawnRadius = m_petalSpawnPoints.empty() ? kPetalSpawnRadius : kPetalBlossomRadius;

    auto material = MakePbr(kBlossomColor, 0.0f, 0.7f);
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kPetalTexturePath));
    material->SetAlphaMode(Engine::AlphaMode::Cutout);
    material->SetDoubleSided(true);

    Engine::GameObject& petals = CreateObject("FallingPetals");
    petals.GetTransform().SetLocalPosition(m_petalOrigin);
    Engine::VegetationComponent& plants = petals.AddComponent<Engine::VegetationComponent>();
    if (!plants.AddMeshType(GetKit().m_meshes.m_plane, std::move(material))) {
        return;
    }
    petals.AddComponent<PhotoFallingPetals>().Configure(m_petalField, std::move(points), spawnRadius);
    m_fallingPetals = petals.GetHandle();
}

void DemoSakuraScene::ApplyFireDaylight(float daylight) {
    // 体積の煙は空の光を受けないので、太陽と空の明るさの分だけ、煙が受ける光の色を暗くする（炎の照り返しは FireVolumePass が足す。火の F4 の H6）。
    // 炎は、昼ほど明るくする（形と動きは替えない。火の F6 の K3・K4）
    if (Engine::GameObject* fire = Resolve(m_fireVolume)) {
        const float shade = std::max(kNightSmokeLight, daylight);
        Engine::FireVolumeComponent& component = fire->GetComponent<Engine::FireVolumeComponent>();
        Engine::FireVolumeRenderSettings settings = component.GetRenderSettings();
        settings.m_smokeColor = kDaySmokeColor * shade;
        settings.m_brightness = kNightFireBrightness * (1.0f + (kDayFireBrightnessScale - 1.0f) * std::clamp(daylight, 0.0f, 1.0f));
        component.SetRenderSettings(settings);
    }
}

void DemoSakuraScene::OnUpdate(float deltaTime) {
    // たき火の明かりを揺らす（周期の違う sin の和。真ん中の値の ±25 % ほど）
    m_time += deltaTime;
    if (m_timeMode == 2) {
        // 太陽は刻みごとに動かす（動いたフレームだけ、空から作る環境の光を作り直す）
        m_dayDegrees = std::fmod(m_dayDegrees + 360.0f / kDaySeconds * deltaTime, 360.0f);
        const float stepped = std::floor(m_dayDegrees / kSunStepDegrees) * kSunStepDegrees;
        if (stepped != m_appliedDayDegrees) {
            m_appliedDayDegrees = stepped;
            ApplySun();
        }
    }
    if (Engine::GameObject* fireLight = Resolve(m_fireLight)) {
        // 明かり（火の F4 の H4）: 体積の火が読み戻した熱の合計で強さを、熱の中心で高さを決める。熱の合計は、ゆっくり追う平均との比にして、
        // 平均の明るさを kFireLightIntensity にそろえる（炎が大きくなった瞬間だけ明るい）。まだ読めていなければ、sin の和で揺らす
        const Engine::GameObject* const fire = Resolve(m_fireVolume);
        const Engine::FireVolumeHeatStats* const heat = fire != nullptr ? &fire->GetComponent<Engine::FireVolumeComponent>().GetHeatStats() : nullptr;
        Engine::LightComponent& light = fireLight->GetComponent<Engine::LightComponent>();
        if (heat != nullptr && heat->m_isValid && heat->m_total > 0.0f) {
            m_fireHeatAverage = m_fireHeatAverage > 0.0f ? m_fireHeatAverage + (heat->m_total - m_fireHeatAverage) * std::min(deltaTime * kFireHeatFollowRate, 1.0f) : heat->m_total;
            const float ratio = std::clamp(heat->m_total / m_fireHeatAverage, 0.4f, 2.0f);
            light.SetIntensity(kFireLightIntensity * std::pow(ratio, kFireHeatResponse));
            const Engine::Vector3 boxMin = kFirePosition - Engine::Vector3(static_cast<float>(Engine::kFireVolumeGridX) * Engine::kFireVolumeCellSize * 0.5f, 0.0f,
                                                               static_cast<float>(Engine::kFireVolumeGridZ) * Engine::kFireVolumeCellSize * 0.5f);
            const Engine::Vector3 center = boxMin + heat->m_center;
            fireLight->GetTransform().SetLocalPosition(Engine::Vector3(center.x, std::clamp(center.y, kFireLightMinHeight, kFireLightMaxHeight), center.z));
        }
        else {
            const float flicker = 1.0f + 0.12f * std::sin(13.0f * m_time) + 0.08f * std::sin(29.0f * m_time + 1.3f) + 0.05f * std::sin(41.0f * m_time + 2.1f);
            light.SetIntensity(kFireLightIntensity * flicker);
        }
    }
}

void DemoSakuraScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_timeMode = (m_timeMode + 1) % kTimeNames.size();
        m_appliedDayDegrees = -1.0f;
        break;
    case 1:
        m_petalLevel = (m_petalLevel + 1) % kPetalRates.size();
        break;
    case 2:
        m_windLevel = (m_windLevel + 1) % kWindAccelerations.size();
        break;
    case 3:
        m_isRayTraced = !m_isRayTraced;
        break;
    default:
        return;
    }
    ApplyState();
}

void DemoSakuraScene::ApplySun() {
    Engine::GameObject* const sunObject = Resolve(m_sun);
    if (sunObject == nullptr) {
        return;
    }
    Engine::LightComponent& sun = sunObject->GetComponent<Engine::LightComponent>();
    float elevation = m_timeMode == 1 ? kDuskSunElevation : kDaySunElevation;
    float azimuth = m_timeMode == 1 ? kDuskSunAzimuth : kDaySunAzimuth;
    if (m_timeMode == 2) {
        // 0 度で右（+X）から昇り、90 度で奥（+Z）の空の一番高い所、180 度で左へ沈む。180〜360 度は夜
        const float radians = Engine::Math::ToRadians(m_appliedDayDegrees < 0.0f ? m_dayDegrees : m_appliedDayDegrees);
        elevation = kSunPeakElevation * std::sin(radians);
        azimuth = 90.0f - Engine::Math::ToDegrees(radians);
    }
    // 低い太陽ほど赤く、地平線の下では光らない
    const float high = std::clamp((elevation - 4.0f) / 26.0f, 0.0f, 1.0f);
    const float visible = std::clamp((elevation + 2.0f) / 8.0f, 0.0f, 1.0f);
    const Engine::Vector3 color = kDuskSunColor + (kDaySunColor - kDuskSunColor) * high;
    sunObject->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(ComputeSunlightDirection(elevation, azimuth), Engine::Vector3::Up()));
    sun.SetColor(color);
    sun.SetIntensity((kDuskSunIntensity + (kDaySunIntensity - kDuskSunIntensity) * high) * visible);
    sun.SetShadowTechnique(m_isRayTraced ? Engine::ShadowTechnique::RayTraced : Engine::ShadowTechnique::ShadowMap);
    ApplyFireDaylight(visible * (0.45f + 0.55f * high));
    // 月は夜だけ（太陽が地平線の下）
    GetCameraObject().GetComponent<Engine::SkyComponent>().SetMoonEnabled(elevation < -2.0f);
}

void DemoSakuraScene::ApplyState() {
    ApplySun();
    // 風: 花びら・火の粉・体積の火と煙を +X へ押す
    const float wind = kWindAccelerations[m_windLevel];
    if (Engine::GameObject* petals = Resolve(m_fallingPetals)) {
        PhotoFallingPetals& falling = petals->GetComponent<PhotoFallingPetals>();
        falling.SetEmissionRate(kPetalRates[m_petalLevel]);
        falling.SetWind(Engine::Vector3(wind * 0.6f, 0.0f, wind * 0.12f));
    }
    if (Engine::GameObject* fire = Resolve(m_fireVolume)) {
        // 体積の火と煙も、同じ向きの風で流す
        Engine::FireVolumeComponent& component = fire->GetComponent<Engine::FireVolumeComponent>();
        Engine::FireVolumeSettings settings = component.GetSettings();
        settings.m_wind = Engine::Vector3(wind * kFireWindScale, 0.0f, 0.0f);
        component.SetSettings(settings);
    }
    ShowStatus(std::format(L"時間: {}　花びら: {}　風: {}　影: {}", kTimeNames[m_timeMode], kPetalNames[m_petalLevel], kWindNames[m_windLevel],
        m_isRayTraced ? L"レイの影" : L"シャドウマップ"));
}
