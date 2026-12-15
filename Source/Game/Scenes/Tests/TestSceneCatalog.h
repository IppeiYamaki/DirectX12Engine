#pragma once

#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "Game/Scenes/Tests/TestSceneId.h"

namespace Engine {
    class Scene;
} // namespace Engine

struct PhotoKit;

/// @brief テストの Scene に渡す材料（借用。形の Mesh、シェーダー、字体は、撮影用の Scene の材料 PhotoKit を借りる）。
struct TestContext {
    const PhotoKit* m_kit = nullptr; ///< 形の Mesh、シェーダー、字体
    std::string m_variant;           ///< 見せ方の名前（最初の Scene のときだけ。回帰テストの組の variant か、起動の引数 --scene-variant=<名前>。空なら Scene の
                                     ///< 既定。使わない Scene は読まない。Application::FindSceneVariant）
};

/// @brief テストの Scene の名前と定義のファイル（Debug のプロジェクトの窓の「場面」の「テスト」に並べ、起動の引数 --scene=<名前> でも引く）。
struct TestSceneInfo {
    TestSceneId m_id;
    std::string_view m_name;           ///< C++ のクラスの名前（訳さない。<要件>TestScene）
    std::string_view m_definitionPath; ///< 定義のファイル（リポジトリからの / 区切りの相対パス）
};

/// @brief テストの Scene の一覧（TestSceneId の順。まだ 1 つも無ければ空）。
[[nodiscard]] std::span<const TestSceneInfo> GetTestSceneInfos();

/// @brief テストの Scene を作る。
/// @param id      どの Scene か
/// @param context 材料（借用）
/// @return 作った Scene（SceneManager::Request に渡す。まだ OnLoad を呼んでいない）
[[nodiscard]] std::unique_ptr<Engine::Scene> CreateTestScene(TestSceneId id, const TestContext& context);
