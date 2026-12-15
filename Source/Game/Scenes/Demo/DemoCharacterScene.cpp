#include "Game/Scenes/Demo/DemoCharacterScene.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cwctype>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Animation/HumanoidBones.h"
#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Platform/SaveStore.h"
#include "Engine/Render/ShadowTechnique.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Json.h"
#include "Engine/Utility/Logger.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 利用者のフォルダの、並べる人形と動きの一覧のファイル（SaveStore の名前と形式）。
    constexpr std::string_view kListName = "photo_characters";
    constexpr std::string_view kListFormat = "photo_characters";
    /// @brief 並べる数の上限（台に横 1 列で並ぶ数）。
    constexpr std::size_t kMaxCharacterCount = 3;
    /// @brief 人形の間（m）、台の直径と高さ（m）。
    constexpr float kSpacing = 1.2f;
    constexpr float kStageDiameter = 6.0f;
    constexpr float kStageHeight = 0.08f;
    /// @brief 背の高さがこの範囲の外のモデルは、kFitHeight に縮める（単位の違う FBX など）。範囲の中なら大きさのまま。
    constexpr float kMinNaturalHeight = 1.0f;
    constexpr float kMaxNaturalHeight = 2.5f;
    constexpr float kFitHeight = 1.75f;
    /// @brief 太陽（高さ 35°。足元の影が長めに出る）と影の距離。
    constexpr float kSunElevationDegrees = 35.0f;
    constexpr float kSunAzimuthDegrees = -38.0f;
    constexpr float kSunIntensity = 1.8f;
    constexpr float kShadowDistance = 12.0f;
    /// @brief 「止める」の歩きのフレーム（30 fps。腕が胴の横を通るフレーム）。
    constexpr float kStopFrame = 12.0f;
    /// @brief 動きの名前（キー 1 の順）。
    constexpr std::array<const wchar_t*, 3> kMotionNames = { L"歩く", L"回る", L"止める" };
    /// @brief 人形が向く点（カメラの 1 か所目の方。同じ高さの点を向くので傾かない）。
    const Engine::Vector3 kFacingPoint(0.0f, 0.0f, -6.0f);

    /// @brief 一覧のファイルの中身。
    struct CharacterList {
        std::vector<std::filesystem::path> m_models;
        std::filesystem::path m_walk;
        std::filesystem::path m_spin;
    };

    [[nodiscard]] std::filesystem::path ToPath(const Engine::JsonValue* value) {
        if (value == nullptr || !value->IsString() || value->GetString().empty()) {
            return {};
        }
        return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(value->GetString().data()), value->GetString().size()));
    }

    [[nodiscard]] CharacterList LoadCharacterList(Engine::SaveStore& saveStore) {
        CharacterList list;
        if (!saveStore.HasFile(kListName)) {
            return list; // 無いのはふつう（案内は BuildScene が出す）
        }
        const std::optional<Engine::SaveDocument> document = saveStore.TryLoad(kListName, kListFormat);
        if (!document.has_value()) {
            return list; // 読めない理由は SaveStore が Warn で出す
        }
        if (const Engine::JsonValue* models = document->m_data.Find("models"); models != nullptr && models->IsArray()) {
            for (std::size_t i = 0; i < models->GetSize() && list.m_models.size() < kMaxCharacterCount; ++i) {
                std::filesystem::path path = ToPath(models->At(i));
                if (!path.empty()) {
                    list.m_models.push_back(std::move(path));
                }
            }
        }
        else {
            ENGINE_LOG_WARN("photo_characters.json: data.models is not an array; no character is shown.");
        }
        if (const Engine::JsonValue* motions = document->m_data.Find("motions"); motions != nullptr && motions->IsObject()) {
            list.m_walk = ToPath(motions->Find("walk"));
            list.m_spin = ToPath(motions->Find("spin"));
        }
        return list;
    }

    /// @brief 腰の骨のトラックか（人型の印が hips か、名前空間の印（最後の ':' まで）を外した名前が "Hips"）。
    [[nodiscard]] bool IsHipsTrack(const Engine::MotionSampledBoneTrack& track) {
        if (track.m_humanoidBone == Engine::HumanoidBone::Hips) {
            return true;
        }
        const std::string_view name = track.m_name;
        const std::size_t colon = name.rfind(':');
        return (colon == std::string_view::npos ? name : name.substr(colon + 1)) == "Hips";
    }

    /// @brief 腰の前後と左右の移動を 0 にした写しを作る（その場で動かす。腰の上下の移動と回転はそのまま）。腰のほかの骨の移動も 0 にする（休みの位置からの
    ///        差なのでほぼ 0 で、人型の移しでも置かれない（9m6））。小数のフレームのクリップでなければ、そのまま返す。
    [[nodiscard]] std::shared_ptr<const Engine::MotionClip> MakeInPlace(const std::shared_ptr<const Engine::MotionClip>& clip) {
        if (clip == nullptr || clip->GetKind() != Engine::MotionClipKind::Sampled) {
            return clip;
        }
        std::vector<Engine::MotionSampledBoneTrack> tracks(clip->GetSampledTracks().begin(), clip->GetSampledTracks().end());
        for (Engine::MotionSampledBoneTrack& track : tracks) {
            const bool isHips = IsHipsTrack(track);
            for (Engine::MotionSampledBoneKey& key : track.m_keys) {
                key.m_translation.x = 0.0f;
                key.m_translation.z = 0.0f;
                if (!isHips) {
                    key.m_translation.y = 0.0f;
                }
            }
        }
        std::vector<Engine::MotionSampledMorphTrack> morphTracks(clip->GetSampledMorphTracks().begin(), clip->GetSampledMorphTracks().end());
        return std::make_shared<const Engine::MotionClip>(Engine::MotionClip::CreateSampled(clip->GetSourcePath(), clip->GetModelName(), std::move(tracks),
            std::move(morphTracks), clip->GetHumanoidHipsHeight()));
    }

    [[nodiscard]] bool IsVrm(const std::filesystem::path& path) {
        std::wstring extension = path.extension().wstring();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        return extension == L".vrm";
    }
} // namespace

DemoCharacterScene::DemoCharacterScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Character, context, L"4 人形（X Bot と VRoid）",
          L"1: 動き（歩く → 回る → 止める）　2: 揺れ on ⇄ off　3: シャドウマップ ⇄ レイの影　4: VRM の材質（MToon ⇄ PBR）　5: 腕の押し出し（自動 ⇄ 切る）") {}

void DemoCharacterScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(kSunElevationDegrees, kSunAzimuthDegrees), kSunIntensity);
    sun.SetShadowDistance(kShadowDistance);
    m_sun = sun.GetGameObject().GetHandle();

    CreateMeshObject("Ground", meshes.m_plane, MakePbr(Engine::Vector4(0.56f, 0.55f, 0.52f, 1.0f), 0.0f, 0.9f), Engine::Vector3(0.0f, 0.0f, 0.0f),
        Engine::Vector3(60.0f, 1.0f, 60.0f));
    CreateMeshObject("Stage", meshes.m_cylinder, MakePbr(Engine::Vector4(0.42f, 0.42f, 0.44f, 1.0f), 0.0f, 0.7f),
        Engine::Vector3(0.0f, kStageHeight * 0.5f, 0.0f), Engine::Vector3(kStageDiameter, kStageHeight, kStageDiameter));

    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const CharacterList list = LoadCharacterList(GetServices().GetSaveStore());
    if (!list.m_walk.empty()) {
        m_walk = MakeInPlace(assets.LoadMotion(list.m_walk)); // 読めない理由は AssetManager が Error で出す
    }
    if (!list.m_spin.empty()) {
        m_spin = MakeInPlace(assets.LoadMotion(list.m_spin));
    }

    // 真ん中から順に置く（1 体目は左、2 体目は真ん中、3 体目は右。数が少なければ真ん中に寄せる）
    const float firstX = -static_cast<float>(list.m_models.size() - (list.m_models.empty() ? 0 : 1)) * kSpacing * 0.5f;
    float maxHeight = 0.0f;
    Engine::Vector3 faceTarget(0.0f, 1.4f, 0.0f); // 顔と髪を見る点（最後に置いた人形の頭。並べ方では右の VRoid）
    Engine::Vector3 chestTarget(0.0f, 1.1f, 0.0f); // 腕と胴を見る点（最後に置いた人形の胸）
    for (std::size_t i = 0; i < list.m_models.size(); ++i) {
        const std::filesystem::path& path = list.m_models[i];
        Engine::Model pbr = assets.LoadModel(path, GetKit().m_pbrShader);
        if (pbr.m_mesh == nullptr) {
            continue; // 読めない理由は AssetManager が Error で出す
        }
        Character character;
        character.m_pbr = pbr.m_materials;
        character.m_isVrm = IsVrm(path);
        if (character.m_isVrm && GetKit().m_mtoonShader != nullptr) {
            character.m_mtoon = assets.LoadModel(path, GetKit().m_mtoonShader).m_materials;
        }
        // 背の高さが人の範囲の外なら（単位の違う FBX など）kFitHeight に縮め、底を台の上の面に置く
        const Engine::Vector3 boundsMin = pbr.m_mesh->GetLocalBoundsMin();
        const Engine::Vector3 boundsMax = pbr.m_mesh->GetLocalBoundsMax();
        const float height = boundsMax.y - boundsMin.y;
        const float scale = (height > 1.0e-4f && (height < kMinNaturalHeight || height > kMaxNaturalHeight)) ? kFitHeight / height : 1.0f;
        maxHeight = std::max(maxHeight, height * scale);
        const Engine::Vector3 position(firstX + static_cast<float>(i) * kSpacing, kStageHeight - boundsMin.y * scale, 0.0f);
        faceTarget = Engine::Vector3(position.x, kStageHeight + height * scale * 0.88f, 0.0f);
        chestTarget = Engine::Vector3(position.x, kStageHeight + height * scale * 0.62f, 0.0f);

        Engine::GameObject& object = CreateObject(std::format("Character{}", i));
        Engine::Transform& transform = object.GetTransform();
        transform.SetLocalPosition(position);
        transform.SetLocalScale(Engine::Vector3(scale, scale, scale));
        transform.LookAt(Engine::Vector3(kFacingPoint.x + position.x, position.y, kFacingPoint.z));
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(pbr.m_mesh);
        renderer.SetMaterials(character.m_mtoon.empty() ? character.m_pbr : character.m_mtoon);
        // 骨・モーフ・揺れものの表をまとめて置き、動きを付ける（VRoid は人型の移しで、Mixamo の骨の名前の動きが付く）
        Engine::Animator& animator = object.AddComponent<Engine::Animator>();
        animator.SetModel(pbr.m_mesh);
        animator.SetMotionLooping(true);
        character.m_object = object.GetHandle();
        m_characters.push_back(std::move(character));
    }
    if (m_characters.empty()) {
        ENGINE_LOG_WARN("DemoCharacterScene: no character is listed in photo_characters.json (or none could be read); only the stage is shown.");
        ShowStatus(L"人形が無い。利用者のフォルダの photo_characters.json に書く");
    }

    // カメラ: 全員、顔と髪の揺れ（右の人形の斜め前から）、足元の影、腕と胴（右の人形の上半身を前から。腕の押し出し）
    SetCameraPoses({
        { Engine::Vector3(0.0f, std::max(maxHeight, 1.2f) * 0.85f, -4.6f), Engine::Vector3(0.0f, 0.95f, 0.0f), 45.0f },
        { faceTarget + Engine::Vector3(0.7f, 0.05f, -1.2f), faceTarget + Engine::Vector3(0.0f, -0.08f, 0.0f), 40.0f },
        { Engine::Vector3(1.8f, 0.6f, -2.6f), Engine::Vector3(0.2f, 0.1f, 0.4f), 50.0f },
        { chestTarget + Engine::Vector3(0.35f, 0.05f, -1.7f), chestTarget, 40.0f },
    });
    ApplyState();
}

void DemoCharacterScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_motionIndex = (m_motionIndex + 1) % kMotionNames.size();
        break;
    case 1:
        m_isSpringBoneEnabled = !m_isSpringBoneEnabled;
        break;
    case 2:
        m_isRayTraced = !m_isRayTraced;
        break;
    case 3:
        m_isMToon = !m_isMToon;
        break;
    case 4:
        m_isArmPushOn = !m_isArmPushOn;
        break;
    default:
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"動き: {}　揺れ {}　影: {}　VRM: {}　腕の押し出し: {}", kMotionNames[m_motionIndex], OnOff(m_isSpringBoneEnabled),
        m_isRayTraced ? L"レイの影" : L"シャドウマップ", m_isMToon ? L"MToon" : L"PBR", m_isArmPushOn ? L"自動" : L"切る"));
}

void DemoCharacterScene::ApplyState() {
    if (Engine::GameObject* sun = Resolve(m_sun)) {
        sun->GetComponent<Engine::LightComponent>().SetShadowTechnique(m_isRayTraced ? Engine::ShadowTechnique::RayTraced : Engine::ShadowTechnique::ShadowMap);
    }
    const std::shared_ptr<const Engine::MotionClip>& motion = m_motionIndex == 1 ? m_spin : m_walk;
    const bool isStopped = m_motionIndex == 2;
    for (const Character& character : m_characters) {
        Engine::GameObject* object = Resolve(character.m_object);
        if (object == nullptr) {
            continue;
        }
        Engine::Animator& animator = object->GetComponent<Engine::Animator>();
        if (animator.GetMotion() != motion) {
            animator.SetMotion(motion);
            if (motion != nullptr) {
                animator.SetMotionFrame(0.0f);
                animator.PlayMotion();
            }
        }
        // 止める: 歩きの決まったフレームに置いて止める（LateUpdate は回るので、腕の押し出しの on と off はこの姿勢に効く）。止めるのをやめたら続きから再生する
        if (motion != nullptr) {
            if (isStopped) {
                animator.SetMotionFrame(kStopFrame);
                animator.PauseMotion();
            }
            else if (!animator.IsMotionPlaying()) {
                animator.PlayMotion();
            }
        }
        animator.SetArmBodyPushMode(m_isArmPushOn ? Engine::ArmBodyPushMode::Auto : Engine::ArmBodyPushMode::Off);
        // 揺れものを止めると、次の LateUpdate から揺れものなしで計算する（髪とスカートは動きの姿勢のまま）
        animator.SetSpringBoneEnabled(m_isSpringBoneEnabled);
        if (!character.m_mtoon.empty()) {
            object->GetComponent<Engine::MeshRenderer>().SetMaterials(m_isMToon ? character.m_mtoon : character.m_pbr);
        }
    }
}
