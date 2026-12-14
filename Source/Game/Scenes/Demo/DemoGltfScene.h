#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

#include "Engine/Graphics/Resources/AssetPreload.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

namespace Engine {
    class SaveStore;
} // namespace Engine

/// @brief 撮影用の Scene「glTF のモデル」（写真 12 の 1 枚目）。glTF のモデルを台の上に並べる（大きさは、モデルの境界の箱を台の上の 1 辺に収める）。
/// @note  並べるのは、リポジトリの見本（Models/GltfCrate、GltfPair、GltfPbr）と、利用者のフォルダの photo_gltf.json に書いたモデル（手元にだけ置く CC0 の
///        モデルなど。パスはコードに書かない。FW12-AST-001）。photo_gltf.json の形は { "format": "photo_gltf", "version": 1, "data": { "models": [ "<Assets からの
///        相対パス>", ... ] } }（ファイルが無ければ見本だけ）。DemoLoadingScene が、同じ一覧を裏で読んでからこの Scene へ切り替える。
///        数字のキー: 1 回す・止める（台の上のモデルを、ゆっくり回す。入ったときは回す）。
class DemoGltfScene final : public PhotoScene {
public:
    explicit DemoGltfScene(const PhotoContext& context);

    /// @brief 並べるモデルのパス（見本の後に photo_gltf.json の物）。
    [[nodiscard]] static std::vector<std::filesystem::path> CollectModelPaths(Engine::SaveStore& saveStore);

    /// @brief 並べるモデルの裏読みの頼み。
    [[nodiscard]] static std::vector<Engine::AssetRequest> CollectPreloadRequests(Engine::SaveStore& saveStore);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    std::vector<Engine::GameObjectHandle> m_pivots; ///< 台の上でモデルを回す空の親（Spinner を付けてある）
    bool m_isSpinning = true;                       ///< 回すか
};
