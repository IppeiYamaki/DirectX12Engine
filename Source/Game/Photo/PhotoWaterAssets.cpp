#include "Game/Photo/PhotoWaterAssets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>

#include "Engine/Graphics/Terrain/RiverPath.h"
#include "Engine/Graphics/Terrain/TerrainHeightField.h"
#include "Engine/Graphics/Terrain/TerrainMeshSet.h"
#include "Engine/Graphics/Terrain/TerrainRiverCarve.h"
#include "Engine/Graphics/Terrain/TerrainSurfaceMaps.h"
#include "Engine/Graphics/Terrain/TerrainTexelMap.h"

namespace {
    /// @brief 地形の点の数（1 辺）と間隔（m）。96 m 四方。
    constexpr std::uint32_t kSampleCount = 97;
    constexpr float kCellSize = 1.0f;
    /// @brief 地形の点 (0, 0) のワールドの位置（池がワールドの原点の近くに来るように）。
    const Engine::Vector3 kOrigin(-48.0f, 0.0f, -46.0f);
    /// @brief 崖（ローカルの z がこの値の前後で、高さが kCliffHeight 上がる）と、崖の幅（m）。
    constexpr float kCliffZ = 60.0f;
    constexpr float kCliffHeight = 8.0f;
    constexpr float kCliffWidth = 1.6f;

    /// @brief 小川の制御点（ローカルの x と z。奥の崖の上から手前へ。水面の幅・中心の深さ・岸の幅（m）と、滝の印（すぐ下流が落ち込み、次の点が滝つぼ））。
    struct StreamPoint final {
        float m_x;
        float m_z;
        float m_width;
        float m_depth;
        float m_bankWidth;
        bool m_isWaterfall;
    };
    constexpr std::array<StreamPoint, 7> kStream{ {
        { 47.0f, 100.0f, 3.0f, 0.4f, 3.0f, false },
        { 49.0f, 80.0f, 3.5f, 0.4f, 3.0f, false },
        { 48.0f, 61.6f, 4.0f, 0.45f, 2.5f, true },
        { 48.0f, 53.0f, 13.0f, 1.8f, 4.0f, false },
        { 46.0f, 43.0f, 12.0f, 1.6f, 4.0f, false },
        { 43.0f, 30.0f, 4.0f, 0.5f, 3.5f, false },
        { 38.0f, -6.0f, 3.5f, 0.45f, 3.5f, false },
    } };
    /// @brief 水位は、線の上の点の元の高さにこの値を足した高さ（元の地面より下）。滝の落差の最小（m）と、折れ線の間隔（m）。
    constexpr float kLevelOffset = -0.5f;
    constexpr float kFallDrop = 0.9f;
    constexpr float kStreamSpacing = 1.0f;
    /// @brief 水面がかかる塊の LOD の段の上限。
    constexpr std::uint32_t kStreamMaxLod = 1;
    /// @brief 水際から砂利・土になる幅（m）と、岩になる傾き（法線の y）。
    constexpr float kGravelShoreWidth = 1.2f;
    constexpr float kDirtShoreWidth = 3.0f;
    constexpr float kRockSlopeStart = 0.82f;
    constexpr float kRockSlopeFull = 0.6f;

    [[nodiscard]] float SmoothStep(float edge0, float edge1, float value) {
        const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    /// @brief 地形の高さ（ローカル。手前は草地のゆるい波、奥は崖の上の台地。崖の面に少しの凸凹）。
    [[nodiscard]] float BaseHeight(float x, float z) {
        const float meadow = 0.5f * std::sin(x * 0.13f + 0.7f) * std::cos(z * 0.11f) + 0.25f * std::sin(x * 0.37f + z * 0.29f);
        const float wobble = 1.2f * std::sin(x * 0.21f) + 0.6f * std::sin(x * 0.53f + 1.1f);
        const float cliff = kCliffHeight * SmoothStep(kCliffZ - kCliffWidth + wobble * 0.3f, kCliffZ + kCliffWidth + wobble * 0.3f, z);
        const float plateau = SmoothStep(kCliffZ, kCliffZ + 6.0f, z) * (0.6f * std::sin(x * 0.17f + z * 0.11f));
        // 両脇は少し高い土手にして、池を囲む
        const float side = 2.5f * SmoothStep(20.0f, 6.0f, std::min(x, 96.0f - x));
        return meadow + cliff + plateau + side;
    }

    /// @brief 層の重みを塗る（0 草、1 土、2 岩、3 砂利）。
    [[nodiscard]] bool PaintSurface(Engine::TerrainSurfaceMaps& maps, const Engine::TerrainHeightField& field, const Engine::TerrainRiverField& shoreField) {
        const std::uint32_t width = maps.GetWidth();
        const std::uint32_t height = maps.GetHeight();
        const std::uint32_t sampleCountX = field.GetSampleCountX();
        std::vector<Engine::TerrainTexel> weights(static_cast<std::size_t>(width) * height);
        for (std::uint32_t cellZ = 0; cellZ < height; ++cellZ) {
            for (std::uint32_t cellX = 0; cellX < width; ++cellX) {
                const float x = (static_cast<float>(cellX) + 0.5f) * kCellSize;
                const float z = (static_cast<float>(cellZ) + 0.5f) * kCellSize;
                const Engine::Vector3 normal = field.TryGetNormal(x, z).value_or(Engine::Vector3::Up());
                const std::size_t corner = static_cast<std::size_t>(cellZ) * sampleCountX + cellX;
                const float shore = 0.25f * (shoreField.m_shoreDistances[corner] + shoreField.m_shoreDistances[corner + 1] + shoreField.m_shoreDistances[corner + sampleCountX] +
                                             shoreField.m_shoreDistances[corner + sampleCountX + 1]);
                const float gravel = 1.0f - SmoothStep(0.0f, kGravelShoreWidth, shore);
                const float rock = SmoothStep(kRockSlopeStart, kRockSlopeFull, normal.y);
                const float dirtBand = 1.0f - SmoothStep(kGravelShoreWidth, kDirtShoreWidth, shore);
                float remaining = 1.0f - gravel;
                const float rockWeight = rock * remaining;
                remaining -= rockWeight;
                const float dirtWeight = dirtBand * remaining;
                const float grassWeight = remaining - dirtWeight;
                const auto toByte = [](float weight) { return static_cast<std::uint8_t>(std::lround(std::clamp(weight, 0.0f, 1.0f) * 255.0f)); };
                weights[static_cast<std::size_t>(cellZ) * width + cellX] = { toByte(grassWeight), toByte(dirtWeight), toByte(rockWeight), toByte(gravel) };
            }
        }
        return maps.GetWeightMap(0).Write(Engine::TerrainTexelRect{ 0, 0, width, height }, weights);
    }
} // namespace

std::optional<PhotoWaterAssets> TryCreatePhotoWaterAssets(Engine::GraphicsDevice& device) {
    PhotoWaterAssets assets;
    assets.m_origin = kOrigin;
    assets.m_size = static_cast<float>(kSampleCount - 1) * kCellSize;
    assets.m_sampleCount = kSampleCount;
    assets.m_cellSize = kCellSize;
    std::vector<float> heights;
    heights.reserve(static_cast<std::size_t>(kSampleCount) * kSampleCount);
    for (std::uint32_t z = 0; z < kSampleCount; ++z) {
        for (std::uint32_t x = 0; x < kSampleCount; ++x) {
            heights.push_back(BaseHeight(static_cast<float>(x) * kCellSize, static_cast<float>(z) * kCellSize));
        }
    }
    // 小川: 制御点を通る曲線を折れ線にし、水位を「元の高さより少し下。下流へ上がらない。滝の印の次は落差を付ける」に置いてから彫る
    std::vector<Engine::RiverPathPoint> controls;
    for (const StreamPoint& control : kStream) {
        Engine::RiverPathPoint point;
        point.m_position = Engine::Vector3(control.m_x, 0.0f, control.m_z);
        point.m_width = control.m_width;
        point.m_depth = control.m_depth;
        point.m_bankWidth = control.m_bankWidth;
        point.m_isWaterfall = control.m_isWaterfall;
        controls.push_back(point);
    }
    std::vector<Engine::RiverPathPoint> points = Engine::SubdivideRiverPathPoints(controls, kStreamSpacing);
    for (std::size_t index = 0; index < points.size(); ++index) {
        Engine::Vector3& position = points[index].m_position;
        position.y = BaseHeight(position.x, position.z) + kLevelOffset;
        if (index > 0) {
            const float drop = points[index - 1].m_isWaterfall ? kFallDrop : 0.0f;
            position.y = std::min(position.y, points[index - 1].m_position.y - drop);
        }
    }
    assets.m_lowestWaterLevel = std::ranges::min(points, {}, [](const Engine::RiverPathPoint& point) { return point.m_position.y; }).m_position.y;
    const std::optional<Engine::RiverPath> stream = Engine::RiverPath::TryCreate(std::move(points));
    if (!stream) {
        return std::nullopt;
    }
    const std::span<const Engine::RiverPath> streams(&*stream, 1);
    assets.m_waterfalls = Engine::MakeWaterfallsFromRivers(streams);
    if (!Engine::TryCarveTerrainRivers(heights, kSampleCount, kSampleCount, kCellSize, streams)) {
        return std::nullopt;
    }
    const std::optional<Engine::TerrainRiverField> waterField = Engine::TryComputeTerrainRiverField(kSampleCount, kSampleCount, kCellSize, streams, 0.0f);
    const std::optional<Engine::TerrainRiverField> shoreField = Engine::TryComputeTerrainRiverField(kSampleCount, kSampleCount, kCellSize, streams, kDirtShoreWidth + 1.0f);
    if (!waterField || !shoreField) {
        return std::nullopt;
    }
    assets.m_chunkMaxLods = Engine::ComputeTerrainRiverChunkMaxLods(*waterField, 0.0f, kStreamMaxLod);
    Engine::WaterGridDesc grid;
    grid.m_cellSize = kCellSize;
    grid.m_width = kSampleCount;
    grid.m_height = kSampleCount;
    assets.m_waterSamples = Engine::MakeWaterSamplesFromRivers(grid, streams, [&heights](float x, float z) {
        const auto column = static_cast<std::size_t>(std::clamp<long>(std::lround(x / kCellSize), 0, static_cast<long>(kSampleCount) - 1));
        const auto row = static_cast<std::size_t>(std::clamp<long>(std::lround(z / kCellSize), 0, static_cast<long>(kSampleCount) - 1));
        return heights[row * kSampleCount + column];
    });
    std::optional<Engine::TerrainHeightField> field = Engine::TerrainHeightField::TryCreate(std::move(heights), kSampleCount, kSampleCount, kCellSize);
    if (!field) {
        return std::nullopt;
    }
    std::optional<Engine::TerrainMeshSet> meshes = Engine::TryCreateTerrainMeshSet(device, *field);
    if (!meshes) {
        return std::nullopt;
    }
    auto surfaceMaps = std::make_shared<Engine::TerrainSurfaceMaps>();
    if (!surfaceMaps->Create(device, kSampleCount - 1, kSampleCount - 1) || !PaintSurface(*surfaceMaps, *field, *shoreField)) {
        return std::nullopt;
    }
    // 滝つぼ（滝の印の次の点）と、下流への向き
    const StreamPoint& pool = kStream[3];
    const StreamPoint& after = kStream[4];
    const float poolBed = field->TryGetHeight(pool.m_x, pool.m_z).value_or(0.0f);
    assets.m_poolCenter = Engine::Vector3(pool.m_x, poolBed + pool.m_depth, pool.m_z);
    const Engine::Vector3 downstream(after.m_x - pool.m_x, 0.0f, after.m_z - pool.m_z);
    assets.m_downstream = downstream.Length() > 0.0f ? downstream / downstream.Length() : Engine::Vector3(0.0f, 0.0f, -1.0f);
    assets.m_field = std::make_shared<const Engine::TerrainHeightField>(std::move(*field));
    assets.m_meshes = std::make_shared<const Engine::TerrainMeshSet>(std::move(*meshes));
    assets.m_surfaceMaps = std::move(surfaceMaps);
    return assets;
}
