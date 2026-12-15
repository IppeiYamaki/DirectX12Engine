#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>

namespace Engine {
    class Font;
    class GraphicsDevice;
    class Mesh;
    class Shader;
} // namespace Engine

/// @brief 撮影用の Scene が使う形の Mesh（大きさ 1 の形。Transform の大きさで伸ばす）。GameMain が OnInitialize で 1 回作り、撮影の Scene を作るたびに分け合う。
/// @note  DemoScene の DemoMeshes は見本の大きさ（半径 0.25 の球など）なので使わず、撮影用は大きさ 1 にそろえる（置き方の数を読みやすくする）。
struct PhotoMeshes {
    std::shared_ptr<Engine::Mesh> m_cube;     ///< 1 辺 1 の立方体
    std::shared_ptr<Engine::Mesh> m_sphere;   ///< 直径 1 の球（近くから撮るので、分け方を細かくする）
    std::shared_ptr<Engine::Mesh> m_cylinder; ///< 直径 1、高さ 1 の円柱
    std::shared_ptr<Engine::Mesh> m_torus;    ///< 外の直径 1.4 のトーラス（輪の太さの半径 0.2）
    std::shared_ptr<Engine::Mesh> m_plane;    ///< 1 辺 1 の平面（+Y が表）
    /// LOD の段の球とトーラス（段 0 から粗い順。分け方 48 → 16 → 6。大きさは m_sphere・m_torus と同じ。DemoLodScene の LodGroup）
    std::array<std::shared_ptr<Engine::Mesh>, 3> m_lodSpheres;
    std::array<std::shared_ptr<Engine::Mesh>, 3> m_lodToruses;
};

struct PhotoSakuraAssets;
struct PhotoWaterAssets;
struct RenderBaselineTerrainAssets;
struct TreeShadowTestTrees;

/// @brief 撮影用の Scene の材料（形の Mesh、標準の Lit・Toon・Pbr のシェーダー、UI の字体）。GameMain が持ち、撮影の Scene に借用で渡す。
struct PhotoKit {
    PhotoMeshes m_meshes;
    std::shared_ptr<Engine::Shader> m_litShader;
    std::shared_ptr<Engine::Shader> m_toonShader;
    std::shared_ptr<Engine::Shader> m_pbrShader;
    std::shared_ptr<Engine::Font> m_uiFont; ///< 見本の UI の字体（SceneFlow が持つ物と同じ。無い PC では nullptr）
    std::shared_ptr<Engine::Shader> m_terrainShader;         ///< 標準の Terrain のシェーダー（地形の層を混ぜる。桜とたき火の Scene）
    std::shared_ptr<Engine::Shader> m_mtoonShader;           ///< 標準の MToon のシェーダー（VRM の人形。人形の Scene）
    /// 桜とたき火の Scene の地形・桜・草木を返す（初めて呼んだときに 1 回だけ作る。Debug で数十秒かかるので起動では作らない。作れなければ nullptr で、Scene は平らな
    /// 仮の地面で描く）。GameMain がどの構成でも入れる（Release では数秒）。Scene の OnLoad（フレームの外）から呼ぶ
    std::function<std::shared_ptr<const PhotoSakuraAssets>()> m_loadSakuraAssets;
    /// 水面と滝の Scene の地形・小川・滝を返す（m_loadSakuraAssets と同じ形。初めて呼んだときに 1 回だけ作る。作れなければ nullptr）
    std::function<std::shared_ptr<const PhotoWaterAssets>()> m_loadWaterAssets;
    /// 木の影のテストの Scene（TreeShadowTestScene）の木の形を返す（m_loadSakuraAssets と同じ形。初めて呼んだときに 1 回だけ作る。作れなければ nullptr）。
    /// Release でも重さを測るので、GameMain がどの構成でも入れる（T1）
    std::function<std::shared_ptr<const TreeShadowTestTrees>()> m_loadTreeShadowTrees;
    /// 描画の基準の場面（RenderBaselineTestScene）の地形の視点の地形・小川・草木を返す（m_loadSakuraAssets と同じ形。初めて呼んだときに 1 回だけ作る。
    /// 作れなければ nullptr）。Release でも基準の絵を撮るので、GameMain がどの構成でも入れる
    std::function<std::shared_ptr<const RenderBaselineTerrainAssets>()> m_loadRenderBaselineTerrain;
};

/// @brief 撮影用の形の Mesh を作る。
/// @param device 作る GraphicsDevice
/// @return 作った Mesh（1 つでも作れなければ std::nullopt。Error は Mesh が出す）
[[nodiscard]] std::optional<PhotoMeshes> TryCreatePhotoMeshes(Engine::GraphicsDevice& device);
