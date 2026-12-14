#pragma once

#include <memory>
#include <span>
#include <string_view>

#include "Game/Photo/PhotoSceneId.h"

namespace Engine {
    class Scene;
} // namespace Engine

struct PhotoContext;

/// @brief 撮影用の Scene の名前と定義のファイル（Debug のプロジェクトの窓の「場面」に並べる）。
struct PhotoSceneInfo {
    PhotoSceneId m_id;
    std::string_view m_name;           ///< C++ のクラスの名前（訳さない）
    std::string_view m_definitionPath; ///< 定義のファイル（リポジトリからの / 区切りの相対パス）
};

/// @brief 撮影用の Scene の一覧（PhotoSceneId の順）。
[[nodiscard]] std::span<const PhotoSceneInfo> GetPhotoSceneInfos();

/// @brief 撮影用の Scene を作る。
/// @param id      どの Scene か
/// @param context 材料と司令（借用）
/// @return 作った Scene（SceneManager::Request に渡す。まだ OnLoad を呼んでいない）
[[nodiscard]] std::unique_ptr<Engine::Scene> CreatePhotoScene(PhotoSceneId id, const PhotoContext& context);
