#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Render/MaterialDebugView.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Photo/PhotoSceneId.h"

namespace Engine {
    class CameraComponent;
    class GameObject;
    class LightComponent;
    class Material;
    class Mesh;
} // namespace Engine

class PhotoController;
struct PhotoKit;

/// @brief 撮影用の Scene を作るときに渡す物（どちらも借用。GameMain が持ち、撮影の Scene より長く生きる）。
struct PhotoContext {
    const PhotoKit* m_kit = nullptr;         ///< 形の Mesh、シェーダー、字体
    PhotoController* m_controller = nullptr; ///< 数字のキーを読み、RenderSystem の設定を当てる司令（OnLoad で自分を登録する）
};

/// @brief 撮影の Scene が、今の見せ方に合わせて RenderSystem に当ててほしい設定（Scene から RenderSystem には届かないので、PhotoController が当てる）。
/// @note  値の無い欄は変えない。PhotoController は、最初に変えたときの元の値を覚え、撮影の Scene を出るときに戻す（MSAA の数は終了時に settings.json に残るため）。
struct PhotoRenderOverrides {
    std::optional<std::uint32_t> m_msaaSampleCount;               ///< 場面の的の 1 画素のサンプルの数（1 は MSAA なし）
    std::optional<Engine::MaterialDebugView> m_materialDebugView; ///< 材質の値を色で見る表示
    std::optional<bool> m_isParallelRecordingEnabled;             ///< 並べて記録する（影の束をワーカーで）
    std::optional<bool> m_isOcclusionCullingEnabled;              ///< 遮蔽のカリングをするか（値があれば、Scene の間だけ RenderSystem に置く。DOD-2 の ⑧'）
    std::optional<bool> m_isFrustumCullingEnabled;                ///< 視錐台のカリングをするか（値があれば、Debug の窓の「撮影」の見出しに、見えた数と切った数を出す）
    std::optional<float> m_lodBias;                               ///< LOD の品質の偏り（Application::SetLodBias。終了時に settings.json に残るので、出るときに戻す）
    std::optional<bool> m_isPathTraced;                           ///< メインの視点をパストレースで描くか（RenderSystem::SetPathTracedView。Debug と Development だけ効き、
                                                                  ///< 使えない GPU と Release ではラスターのまま。値が変わったときだけ入れるので、その後に Game の窓の「表示」で選んだ描き方は残る）
};

/// @brief 撮影のカメラの、用意した置き場所 1 つ。
struct PhotoCameraPose {
    Engine::Vector3 m_position;         ///< カメラの位置
    Engine::Vector3 m_target;           ///< 見る点（カメラの操作の注視点にもなる）
    float m_fieldOfViewDegrees = 50.0f; ///< 縦の画角（度）
};

/// @brief ポートフォリオの写真を撮るための Scene（撮影用の Scene）の土台。技術の項目ごとに 1 つ派生させる（Debug のプロジェクトの窓の「場面」から選ぶ）。
/// @note  DirectX11_Framework の撮影用の Scene（ShowcaseScene）と同じ形にそろえる（Scene の切り替えだけ、← → でなくプロジェクトの窓。札は出さない）。
///        共通にすること:
///        - 画面には何も重ねない（題名・説明の板・ボタン・札の UI は作らない）。Scene の名前と使えるキーと、数字のキーで切り替えた後の状態は、Debug の
///          「デバッグ」の窓の「撮影」の見出しに出す（GetHeading、GetKeyHelp、GetStatusText。ユーザーの頼みで、DirectX11_Framework の札はやめた）。
///        - 比べのキー: 数字のキー 1〜5 を押したフレームに OnVariantKey を呼ぶ（on と off を同じカメラで撮り比べる切り替えに使う。変えるのは 1 つの設定だけ）。
///        - カメラ: MainCamera に Engine::SceneViewCameraController を付け、Game の窓の絵の上で、マウスとキーで動かせる（再生の間）。C で、用意した置き場所へ移る。
///        - 作る手伝い: 平行光源、形、材質、人形の置き場所。
///        数字のキーと C は、Scene の Update でなく PhotoController（GameMain の OnUpdate。Debug の一時停止の間も呼ばれる）が読む。止めたまま数字のキーを
///        押すと、変わるのはその設定だけになる（乱れる物（物理で落ちる箱など）は置かず、動く物は時間だけで決める）。
///        派生は、物を組む BuildScene と、数字のキーの OnVariantKey を書く。カメラ（MainCamera）・ブルーム・空・ディザは、この土台が OnLoad で作る
///        （派生は GetCamera で値を直す）。
class PhotoScene : public Engine::Scene {
public:
    ~PhotoScene() override;

    /// @brief 数字のキー 1〜5 を押したフレームに、PhotoController が呼ぶ（OnVariantKey へ渡す）。
    /// @param index 押したキー（0 が 1 のキー、4 が 5 のキー）
    void HandleVariantKey(std::size_t index);

    /// @brief カメラを、用意した次の置き場所へ移す（最後の次は最初。C。動かした後でも、置き場所へ戻れる）。
    void NextCamera();

    /// @brief 今の見せ方に合わせて RenderSystem に当てる設定（既定は何も変えない）。
    [[nodiscard]] virtual PhotoRenderOverrides GetRenderOverrides() const { return {}; }

    /// @brief 撮る絵の番号と Scene の名前、数字のキーの説明（Debug の窓の「撮影」の見出しに出す）。
    [[nodiscard]] const std::wstring& GetHeading() const { return m_heading; }
    [[nodiscard]] const std::wstring& GetKeyHelp() const { return m_keyHelp; }

    /// @brief 数字のキーで切り替えた後の状態（ShowStatus で入れた文。まだ切り替えていなければ空。Debug の窓の「撮影」の見出しに出す）。
    [[nodiscard]] const std::wstring& GetStatusText() const { return m_statusText; }

    /// @brief 今のカメラの置き場所の番号と数。
    [[nodiscard]] std::size_t GetCameraPoseIndex() const { return m_cameraPoseIndex; }
    [[nodiscard]] std::size_t GetCameraPoseCount() const { return m_cameraPoses.size(); }

    /// @brief どの撮影の Scene か。
    [[nodiscard]] PhotoSceneId GetId() const { return m_id; }

#if ENGINE_DEBUG_TOOLS
    /// @brief □（停止）で作り直す、同じ撮影の Scene（8c-2b）。
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const final;
#endif

protected:
    /// @param id      どの撮影の Scene か（Debug の □（停止）で作り直すときに使う）
    /// @param context 材料と司令（借用）
    /// @param heading 撮る絵の番号と Scene の名前
    /// @param keyHelp その Scene の数字のキーの説明（無ければ空）
    PhotoScene(PhotoSceneId id, const PhotoContext& context, std::wstring heading, std::wstring keyHelp);

    /// @brief 物を組む（OnLoad から 1 回。カメラはもうある）。最後に SetCameraPoses で、用意した置き場所を決める。
    virtual void BuildScene() = 0;

    /// @brief 数字のキー 1〜5 を押したフレームに呼ばれる（見せ方を 1 つ切り替え、ShowStatus で切り替えた後の状態を入れる）。
    /// @param index 押したキー（0 が 1 のキー、4 が 5 のキー）
    virtual void OnVariantKey([[maybe_unused]] std::size_t index) {}

    /// @brief MainCamera に空とブルームを付けるか（既定は付ける。読み込みの画面のように、背景の色だけを描く Scene は false）。
    [[nodiscard]] virtual bool UsesSky() const { return true; }

    /// @brief 数字のキーで切り替えた後の状態の文を入れる（画面には出さず、Debug の窓の「撮影」の見出しに出す。前の文は替える）。
    void ShowStatus(std::wstring text) { m_statusText = std::move(text); }

    /// @brief カメラの用意した置き場所を決め、最初の置き場所に置く（BuildScene の中で呼ぶ。空なら今の位置のまま）。
    void SetCameraPoses(std::vector<PhotoCameraPose> poses);

    /// @brief 材料。
    [[nodiscard]] const PhotoKit& GetKit() const { return *m_context.m_kit; }

    /// @brief 材料と司令（ほかの撮影の Scene を作って切り替えるときに渡す）。
    [[nodiscard]] const PhotoContext& GetContext() const { return m_context; }

    /// @brief MainCamera の CameraComponent（OnLoad の後はいつもある）。
    [[nodiscard]] Engine::CameraComponent& GetCamera();

    /// @brief MainCamera の GameObject。
    [[nodiscard]] Engine::GameObject& GetCameraObject();

    /// @brief 平行光源（太陽）を作る。
    /// @param direction 光の進む向き（正規化しなくてよい）
    /// @param intensity 強さ
    /// @return 作った LightComponent（影の距離などは呼ぶ側が直す）
    Engine::LightComponent& CreateSun(const Engine::Vector3& direction, float intensity = 1.0f);

    /// @brief 太陽の高さと方角から、光の進む向きを作る。
    /// @param elevationDegrees 地平線からの高さ（度）
    /// @param azimuthDegrees   方角（度。0 で +Z（奥）の空、90 で +X（右）の空）
    /// @return 光の進む向き（太陽から地面へ。長さ 1）
    [[nodiscard]] static Engine::Vector3 ComputeSunlightDirection(float elevationDegrees, float azimuthDegrees);

    /// @brief 形の Mesh と Material で、描く物を作る。
    /// @return 作った GameObject（この Scene が持つ。参照はそのフレームの中だけ）
    Engine::GameObject& CreateMeshObject(std::string name, const std::shared_ptr<Engine::Mesh>& mesh, std::shared_ptr<Engine::Material> material,
        const Engine::Vector3& position, const Engine::Vector3& scale = Engine::Vector3::One(), const Engine::Quaternion& rotation = Engine::Quaternion::Identity());

    /// @brief 標準の Lit の Material。
    [[nodiscard]] std::shared_ptr<Engine::Material> MakeLit(const Engine::Vector4& color) const;

    /// @brief 標準の Pbr の Material。
    [[nodiscard]] std::shared_ptr<Engine::Material> MakePbr(const Engine::Vector4& color, float metallic, float roughness) const;

    /// @brief 標準の Toon の Material（見本のトゥーンのランプを貼る）。
    [[nodiscard]] std::shared_ptr<Engine::Material> MakeToon(const Engine::Vector4& color);

    /// @brief 人形の置き場所（空の GameObject）を作る。FBX と VRM の読み込みが入ったら、ここに人形を置く（自作の PMX の人形は使わない）。
    /// @param name     名前（例 "DollSlot_XBot"。階層の窓で見つけやすくする）
    /// @param position 足元の位置
    /// @param facing   人形の前（+Z）を向ける点（同じ高さの点を向く）
    /// @return 作った GameObject の持ち手
    Engine::GameObjectHandle CreateDollSlot(std::string name, const Engine::Vector3& position, const Engine::Vector3& facing);

    /// @brief on / off の言葉（状態の文に使う）。
    [[nodiscard]] static const wchar_t* OnOff(bool isOn) { return isOn ? L"on" : L"off"; }

private:
    void OnLoad() final;
    void OnUnload() final;

    /// @brief 今の置き場所にカメラを置く（カメラの操作の注視点も、置き場所の見る点にする）。
    void ApplyCameraPose();

    PhotoSceneId m_id;
    PhotoContext m_context;
    std::wstring m_heading;
    std::wstring m_keyHelp;
    Engine::GameObjectHandle m_camera;
    std::vector<PhotoCameraPose> m_cameraPoses;
    std::size_t m_cameraPoseIndex = 0;
    bool m_isAttached = false; ///< PhotoController に登録したか（OnLoad で登録し、OnUnload と壊すときに外す）
    std::wstring m_statusText; ///< 数字のキーで切り替えた後の状態（ShowStatus）
};
