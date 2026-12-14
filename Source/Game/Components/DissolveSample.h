#pragma once

#include <memory>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    class Material;
    class Shader;
} // namespace Engine

/// @brief Game のシェーダー（Assets/Shaders/DissolvePS.hlsl。AssetManager::LoadShader で読む）の見本。同じ GameObject の MeshRenderer の Material の一覧を、元の一覧と、
///        溶ける Material の一覧（元の Material ごとに Material::CloneWithShader で、値とテクスチャはそのまま、シェーダーだけを替えた写し）で切り替え、on の間は
///        閾値を時間で動かして Material::SetCustomParameter で渡す（8h）。
/// @note  g_custom[0] = (閾値 0〜1, 縁の幅, 模様の大きさ, 0)、g_custom[1] = 縁の色（RGB。1 を超えるとブルームでにじむ）。意味は Assets/Shaders/Dissolve.hlsli と対。
///        溶けるシェーダーは Lit の光の式（LitPixel.hlsli）なので、Toon の Material に付けると Toon の陰は付かない（Lit の陰になる）。溶けた穴は影には出ない
///        （影は、切り抜きの Material のテクスチャのアルファだけで開く）。写しは最初に on にしたときの値で作るので、その後に元の Material を直しても写しには届かない
///        （材質モーフ（Animator）は、そのとき MeshRenderer に置いてある方の Material に書かれる）。DemoScene では T キーで切り替える（Release でも効く）。
class DissolveSample final : public Engine::Component {
public:
    /// @param dissolveShader LoadShader で読んだ溶けるシェーダー（nullptr はアサート）
    /// @param startsEnabled  最初（OnStart）から見本を on にするか（既定の絵を変えないために DemoScene は false。絵を撮る差分が true にする）
    DissolveSample(std::shared_ptr<Engine::Shader> dissolveShader, bool startsEnabled);

    /// @brief 既定の値（溶けるシェーダーなし、始めは off）で作る。値はセッターで入れる（エンジン化の E0 ②）。シェーダーが無い間は on にできない（Warn）。
    DissolveSample() = default;

    /// @brief 欄の表（溶けるシェーダー（資産の欄。エンジン化の E2 ②）、on / off、OnStart で on にするか、周期、縁の幅、模様の大きさ、縁の色。インスペクター、
    ///        コードとしてコピー、保存に使う。エンジン化の E1）。
    static void Describe(Engine::TypeBuilder<DissolveSample>& t);

    /// @brief 溶けるシェーダー。off の間にだけ替えられる（作った写しの Material を捨て、次に on にするときに作り直す）。
    void SetDissolveShader(std::shared_ptr<Engine::Shader> dissolveShader);
    [[nodiscard]] const std::shared_ptr<Engine::Shader>& GetDissolveShader() const { return m_dissolveShader; }

    /// @brief OnStart で on にするか（OnStart の後に替えても、今の状態は変えない）。
    void SetStartsEnabled(bool startsEnabled) { m_startsEnabled = startsEnabled; }
    [[nodiscard]] bool GetStartsEnabled() const { return m_startsEnabled; }

    /// @brief 見本を on / off する（MeshRenderer の Material の一覧を、溶ける一覧か元の一覧に替える。OnStart の前に呼んでもよい）。
    void SetDissolveEnabled(bool isEnabled);
    [[nodiscard]] bool IsDissolveEnabled() const { return m_isDissolveEnabled; }

    /// @brief 閾値を動かす時間を進めておく（秒。撮影用の Scene が、物ごとに溶け方の段をずらすため。既定 0。on の間なら、すぐ値に当てる）。
    void SetElapsedSeconds(float seconds);

private:
    void OnStart() override;
    void Update(float deltaTime) override;

    /// @brief 元の Material の一覧を MeshRenderer から取り、溶ける写しの一覧を作る（1 回だけ。MeshRenderer か Material が無ければ Error を出して作らない）。
    /// @return 作れたか（作ってあれば true）
    [[nodiscard]] bool EnsureMaterials();

    /// @brief 今の閾値と縁の値を、溶ける写しの自由な値に書く。
    void ApplyParameters();

    std::shared_ptr<Engine::Shader> m_dissolveShader;
    std::vector<std::shared_ptr<Engine::Material>> m_originalMaterials; ///< 元の一覧（off のときに戻す。サブメッシュの順。nullptr の番号もある）
    std::vector<std::shared_ptr<Engine::Material>> m_dissolveMaterials; ///< 溶ける写しの一覧（on のときに置く。元が nullptr の番号は nullptr）
    bool m_startsEnabled = false;
    bool m_isDissolveEnabled = false;
    float m_time = 0.0f;                             ///< on になってからの秒（閾値を動かす）
    float m_period = 5.0f;                           ///< 閾値が 1 往復する秒
    float m_edgeWidth = 0.06f;                       ///< 縁の幅（ノイズの値の幅）
    float m_noiseScale = 6.0f;                       ///< 模様の大きさ（UV に掛ける。大きいほど細かい）
    Engine::Vector3 m_edgeColor{ 2.5f, 0.9f, 0.2f }; ///< 縁の色（RGB。1 を超えるとブルームでにじむ）
};
