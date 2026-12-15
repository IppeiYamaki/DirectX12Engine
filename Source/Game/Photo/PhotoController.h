#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "Engine/Platform/InputActions.h"
#include "Engine/Render/MaterialDebugView.h"

namespace Engine {
    class Application;
    class RenderSystem;
    enum class RenderViewId : std::uint8_t; ///< 視点の番号（定義は RenderFrame.h）
} // namespace Engine

class PhotoScene;
struct PhotoRenderOverrides;

/// @brief 撮影用の Scene の数字のキー（見せ方の切り替え）と C（カメラの置き場所）を読んで Scene に伝え、RenderSystem の設定（MSAA の数、
///        材質の値の表示、並べて記録、視錐台のカリング）と LOD の偏りを当てる司令。GameMain が持つ。
/// @note  GameMain::OnUpdate から毎フレーム Update を呼ぶ（Debug の一時停止と停止の間も呼ばれるので、止めたまま切り替えられる）。撮影の Scene は
///        OnLoad で Attach、OnUnload で Detach する。今の Scene が登録した撮影の Scene のときだけ、操作の組 Photo を有効にする。
///        RenderSystem の設定は、最初に変えたときの元の値を覚え、撮影の Scene を出たとき（と終了の前の RestoreRenderSettings）に戻す。
class PhotoController final {
public:
    /// @brief 数字のキーの数（1〜5）。
    static constexpr std::size_t kVariantKeyCount = 5;

    PhotoController() = default;
    PhotoController(const PhotoController&) = delete;
    PhotoController& operator=(const PhotoController&) = delete;

    /// @brief 操作の持ち手を引く（GameMain::RegisterInputActions の後に 1 回）。組 Photo は無効にしておく。
    void Initialize(Engine::InputActions& actions);

    /// @brief 撮影の Scene を登録する（PhotoScene::OnLoad から）。
    void Attach(PhotoScene& scene);

    /// @brief 撮影の Scene の登録を外す（PhotoScene::OnUnload と、壊すときから。ほかの Scene なら何もしない）。
    void Detach(const PhotoScene& scene);

    /// @brief 数字のキーと C を読み、RenderSystem と LOD の偏りの設定を当てる（GameMain::OnUpdate から毎フレーム）。
    /// @param application RenderSystem と今の Scene を引く
    void Update(Engine::Application& application);

    /// @brief 変えた RenderSystem と LOD の偏りの設定を元に戻す（撮影の Scene を出たときと、終了の前の設定の保存の前）。
    void RestoreRenderSettings(Engine::Application& application);

    /// @brief 今の撮影の Scene（今の Scene が撮影の Scene でなければ nullptr）。
    [[nodiscard]] const PhotoScene* FindActiveScene() const { return m_activeScene; }

private:
    /// @brief Scene の頼む設定を当てる（変わった欄だけ。元の値を覚えていなければ覚える）。
    void ApplyRenderOverrides(Engine::Application& application, const PhotoRenderOverrides& overrides);

    PhotoScene* m_scene = nullptr;             ///< 登録した撮影の Scene（OnLoad から OnUnload まで）
    const PhotoScene* m_activeScene = nullptr; ///< このフレームの今の Scene が m_scene のとき、その Scene
    Engine::InputActions* m_actions = nullptr; ///< 借用（組の有効と無効を替える）
    Engine::InputActionMapId m_map;
    std::array<Engine::InputActionId, kVariantKeyCount> m_variantActions;
    Engine::InputActionId m_nextCameraAction;
    bool m_isMapEnabled = false;

    // 変える前の RenderSystem の値（変えた欄だけ。戻したら空）
    std::optional<std::uint32_t> m_savedMsaaSampleCount;
    std::optional<Engine::MaterialDebugView> m_savedMaterialDebugView;
    std::optional<Engine::MaterialDebugView> m_appliedMaterialDebugView; ///< 撮影の Scene の値を最後に入れたときの値（同じ値の間は入れ直さない。Game の窓の「表示」で選んだ値を残すため）
    std::optional<bool> m_savedParallelRecording;
    std::optional<bool> m_savedOcclusionCulling; ///< 撮影の Scene が遮蔽のカリングを置く前の値（DOD-2 の ⑧'）
    std::optional<bool> m_savedFrustumCulling;
    std::optional<float> m_savedLodBias;
#if ENGINE_DEBUG_TOOLS
    std::optional<std::optional<Engine::RenderViewId>> m_savedPathTracedView; ///< 撮影の Scene がパストレースを置く前の視点（外側が空なら、まだ変えていない）
    std::optional<bool> m_appliedPathTraced; ///< 撮影の Scene の値を最後に入れたときの値（同じ値の間は入れ直さない。Game の窓の「表示」で選んだ描き方を残すため）
#endif
};
