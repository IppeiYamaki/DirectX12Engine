#pragma once

#include <array>
#include <memory>
#include <optional>

namespace Engine {
    class GraphicsDevice;
    class Texture;
} // namespace Engine

/// @brief 手続きで作った表面の絵 1 組（どれも継ぎ目なく並ぶ）。
struct PhotoSurfaceTextures {
    std::shared_ptr<Engine::Texture> m_baseColor; ///< 基本色（色の絵）
    std::shared_ptr<Engine::Texture> m_normal;    ///< 法線（データの絵。G が上）
    std::shared_ptr<Engine::Texture> m_surface;   ///< 詰めた絵（データの絵。R 遮蔽、G 粗さ、B 高さ）
};

/// @brief 手続きで作ったたき火の絵。
struct PhotoFireTextures {
    std::shared_ptr<Engine::Texture> m_emberBaseColor;         ///< 熾きの基本色（炭の色）
    std::shared_ptr<Engine::Texture> m_emberEmissive;          ///< 熾きの発光（炭の割れ目が光る）
    std::shared_ptr<Engine::Texture> m_charBaseColor;          ///< 焦げた薪の基本色（円柱の v = 0（上の端）が黒い炭、v = 1 へ樹皮の茶へ戻る）
    std::shared_ptr<Engine::Texture> m_charEmissive;           ///< 焦げた薪の割れ目の発光（v = 0 の端ほど強い。薪の上の端を火に向けて置く）
};

/// @brief 土の絵を作る（土の塊、細かい粒、ひび、小石。2048×2048）。
/// @return 作れなければ std::nullopt（理由は Texture が Error で出す）
[[nodiscard]] std::optional<PhotoSurfaceTextures> TryCreatePhotoDirtTextures(Engine::GraphicsDevice& device);

/// @brief 桜の樹皮の絵を作る（1 本ずつ途切れる縦の割れ目、細かい筋、皮目。2048×2048）。
/// @return 作れなければ std::nullopt（理由は Texture が Error で出す）
[[nodiscard]] std::optional<PhotoSurfaceTextures> TryCreatePhotoBarkTextures(Engine::GraphicsDevice& device);

/// @brief たき火の絵を作る（熾きと焦げた薪。どちらも 512×512）。
/// @return 作れなければ std::nullopt（理由は Texture が Error で出す）
[[nodiscard]] std::optional<PhotoFireTextures> TryCreatePhotoFireTextures(Engine::GraphicsDevice& device);
