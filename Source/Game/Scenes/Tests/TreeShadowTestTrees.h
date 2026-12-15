#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "Engine/Scene/Components/VegetationComponent.h"

namespace Engine {
    class GraphicsDevice;
} // namespace Engine

/// @brief 木の影のテストの Scene（TreeShadowTestScene）の木の形（手続きの木のコナラとスギ。変種ごとに LOD 3 段。樹皮と葉を別の型に入れる。T1）。
struct TreeShadowTestTrees final {
    std::vector<Engine::VegetationMeshVariant> m_bark;   ///< 樹皮（不透明）の変種
    std::vector<Engine::VegetationMeshVariant> m_leaves; ///< 葉の板（切り抜き）の変種
};

/// @brief 木の影のテストの Scene の木の形を作る（GameMain が、その Scene を初めて開いたときに 1 回だけ呼ぶ。フレームの外）。
/// @param device 作る GraphicsDevice
/// @return 作った形（1 つでも作れなければ std::nullopt。Error は Mesh が出す）
[[nodiscard]] std::optional<TreeShadowTestTrees> TryCreateTreeShadowTestTrees(Engine::GraphicsDevice& device);
