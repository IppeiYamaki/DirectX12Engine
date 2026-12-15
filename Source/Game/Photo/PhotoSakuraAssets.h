#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "Engine/Graphics/Vegetation/VegetationInstances.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Game/Photo/PhotoSurfaceTextures.h"

namespace Engine {
    class GraphicsDevice;
    class Mesh;
    class TerrainHeightField;
    struct TerrainMeshSet;
    class TerrainSurfaceMaps;
} // namespace Engine

/// @brief 地形 1 枚の材料（高さの場、塊の Mesh、層の重みの絵）と、その GameObject を置く位置（地形のローカルの原点は角）。
struct PhotoSakuraTerrain {
    std::shared_ptr<const Engine::TerrainHeightField> m_field;
    std::shared_ptr<const Engine::TerrainMeshSet> m_meshes;
    std::shared_ptr<Engine::TerrainSurfaceMaps> m_surfaceMaps;
    Engine::Vector3 m_origin; ///< GameObject を置く位置（地形の真ん中がワールドの原点に来るようにずらす）
};

/// @brief 草木の 1 つの型の、変種ごとの LOD の Mesh（段 0 から。草木の LOD の段の最大 kVegetationMaxLodCount と同じ 4 段）。
using PhotoSakuraLodMeshes = std::array<std::shared_ptr<Engine::Mesh>, 4>;

/// @brief 草木の 1 つの型の材料（変種ごとの LOD の Mesh と、置き場所。置き場所は、その型を置く地形のローカル）。
struct PhotoSakuraPlantType {
    std::vector<PhotoSakuraLodMeshes> m_variants;        ///< 変種ごとの LOD 0〜3 の Mesh（m_lodCount より後ろは nullptr）
    std::uint32_t m_lodCount = 1;                        ///< LOD の段の数（1〜4）
    std::vector<Engine::VegetationInstance> m_instances; ///< 置き場所
};

/// @brief 撮影用の Scene「桜とたき火」（DemoSakuraScene）の材料（GraphicsDevice が要る物。どの構成でも、その Scene を初めて開いたときに 1 回作り、PhotoKit の関数が持つ）。
/// @note  地形は 2 枚。近くの地形は 160 m 四方を 0.5 m の枡で（真ん中は平らで細かい起伏、半径およそ 6 m の土、桜の根元のまわりに花びらの層、周りは草）、
///        遠くの地形は 1536 m 四方を 4 m の枡で（ふもとの丘と、380〜720 m 先の山並み。斜面は森）。遠くの地形は、近くの地形の範囲では 0.8 m 下げて隠す。
///        桜はレーン N の手続き生成の木（コナラの型から、低く太い幹、横へ張る枝、丸く広い冠、葉の代わりに密な花の板）を、樹皮と花の板の 2 つのサブメッシュの
///        Mesh にする。草は背の高い草と低い草の 2 つの型（どちらも LOD 2 段）、石は崩した球の 4 変種、積もった花びらは平たい板、森の木はコナラとスギの
///        型から LOD 4 段で（4 段目は、細い枝を刈り、葉の塊を大きくしたいちばん遠い形）、樹皮と葉を別の型にする（草木の 1 つの型の材質は 1 つなので）。
struct PhotoSakuraAssets {
    PhotoSakuraTerrain m_nearTerrain;
    PhotoSakuraTerrain m_farTerrain;
    std::shared_ptr<Engine::Mesh> m_treeMesh; ///< サブメッシュ 0 は樹皮、1 は花の板
    std::shared_ptr<Engine::Mesh> m_rootMesh; ///< 地面を這う根（桜の根元が原点。樹皮の絵の UV。段 5 の U5。作れなければ nullptr）
    float m_treeHeight = 0.0f;                ///< 木の高さ（m）
    float m_treeCrownWidth = 0.0f;            ///< 冠の幅（m）
    float m_treeGroundHeight = 0.0f;          ///< 桜の根元の地面の高さ（m）
    std::vector<Engine::Vector3> m_petalSpawnPoints; ///< 花びらが散り始める点（桜の花の板の中心から選んだ物。桜のローカル）
    PhotoSurfaceTextures m_dirtSurface;       ///< 土の絵（手続きで作る。色・法線・遮蔽と粗さと高さ）
    PhotoSurfaceTextures m_barkSurface;       ///< 桜の樹皮の絵（同じ）
    PhotoFireTextures m_fireTextures;         ///< たき火の炎と熾きの絵（手続きで作る）
    PhotoSakuraPlantType m_tallGrass;         ///< 背の高い草（近くの地形）
    PhotoSakuraPlantType m_shortGrass;        ///< 低い草（近くの地形）
    PhotoSakuraPlantType m_rocks;             ///< 石（近くの地形）
    PhotoSakuraPlantType m_petals;            ///< 積もった花びらの板（近くの地形）
    PhotoSakuraPlantType m_forestBark;        ///< 山の森の木の樹皮（遠くの地形。変種 0〜2 はコナラ、3〜5 はスギ）
    PhotoSakuraPlantType m_forestLeaves;      ///< 山の森の木の葉（樹皮と同じ置き場所と変種）
};

/// @brief 桜の根元の位置（x と z。ワールド。土の円の真ん中から少し右奥）。
inline const Engine::Vector3 kPhotoSakuraTreePosition(0.8f, 0.0f, 0.5f);
/// @brief たき火の真ん中（幹の左手前。まわりの地面は平らにする）。
inline const Engine::Vector3 kPhotoSakuraFirePosition(-2.0f, 0.0f, -1.2f);

/// @brief 桜とたき火の Scene の材料を作る。
/// @return 作った材料（どれか 1 つでも作れなければ std::nullopt。理由は作る部品が Error で出す）。Scene は、無いときは平らな仮の地面で描く
[[nodiscard]] std::optional<PhotoSakuraAssets> TryCreatePhotoSakuraAssets(Engine::GraphicsDevice& device);
