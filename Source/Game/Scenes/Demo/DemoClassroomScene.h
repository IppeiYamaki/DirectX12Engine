#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>

#include "Engine/Graphics/Resources/AssetPreload.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

namespace Engine {
    class SaveStore;
}

/// @brief 撮影用の Scene「Classroom」（ポートフォリオの「DirectX12 フレームワーク」のページの頭の絵と、作品の一覧のカードのサムネイル）。
///        Blender の公式のデモファイル Classroom（Christophe Seux、CC0）を glTF に書き出した部屋を、元の大きさで置き、窓から差す日の光（レイの影）、
///        天井の蛍光灯の位置の下向きスポット、物の接する所と隅の AO、S 字の出口の曲線、MSAA で描く。
/// @note  部屋のモデルは、git に入れない手元の資産（`Assets/Private/`）なので、パスは利用者のフォルダの `photo_classroom.json` に書く
///        （`{ "format": "photo_classroom", "version": 1, "data": { "model": "<Assets からの相対パス>" } }`。FW12-AST-001）。無ければ Warn を 1 回出し、
///        空だけの Scene のまま動く（「撮影」の見出しに書き方を出す）。モデルは裏で読み、読み終えたフレームに置く（読む間は「撮影」の見出しに「読み込み中」）。
///        書き出し方は LT12 の `tests/tools/export_classroom.py`（README の「撮影用の Scene」の節）。
///        数字のキー: 1 影の付け方（レイの影 ⇄ シャドウマップ）、2 遮蔽（AO）、3 出口の曲線（S 字 ⇄ 切るだけ）、4 MSAA（4x ⇄ なし）。C でカメラを 4 か所
///        （Blender の場面のカメラ、教室の後ろから、窓ぎわの机、黒板の側の角から窓と後ろ）に替える。人形の置き場所を 2 つ空けてある。
///        空から作る環境の光（9e1c）を on にして、日の当たらない所を照らす。
class DemoClassroomScene final : public PhotoScene {
public:
    explicit DemoClassroomScene(const PhotoContext& context);

    /// @brief 利用者のフォルダの photo_classroom.json に書いた、部屋のモデルのパス（Assets からの相対）。無い・読めないときは std::nullopt（読めない
    ///        理由は Warn で出す。ファイルが無いのは Warn にしない）。
    [[nodiscard]] static std::optional<std::filesystem::path> FindModelPath(Engine::SaveStore& saveStore);

    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void OnUpdate(float deltaTime) override;

    /// @brief 読み終えた部屋のモデルを置く（キャッシュから受け取る）。
    void PlaceRoom();
    /// @brief 天井の蛍光灯、黒板の灯り、窓ぎわの補いの灯りを置く。
    void CreateLamps();
    /// @brief 今の影の付け方・AO・出口の曲線をカメラと太陽に当て、状態の文を入れる。
    void ApplyState();

    std::optional<std::filesystem::path> m_modelPath;
    Engine::PreloadHandle m_preload;
    Engine::GameObjectHandle m_sun;
    bool m_isRoomPlaced = false;
    bool m_isRayTraced = true;
    bool m_isAoOn = true;
    bool m_isFilmic = true;
    bool m_isMsaaOn = true;
};
