#include "Game/Photo/PhotoController.h"

#include <cstddef>

#include "Engine/Core/Application.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Scene/World.h"
#include "Game/GameActions.h"
#include "Game/Photo/PhotoScene.h"

void PhotoController::Initialize(Engine::InputActions& actions) {
    m_actions = &actions;
    const std::optional<Engine::InputActionMapId> map = actions.FindMap(GameActions::kPhotoMap);
    ENGINE_ASSERT(map.has_value(), "The input action map Photo is not registered (GameMain::RegisterInputActions).");
    m_map = map.value_or(Engine::InputActionMapId{});
    m_variantActions = { GameActions::Find(actions, GameActions::kPhotoVariant1), GameActions::Find(actions, GameActions::kPhotoVariant2),
        GameActions::Find(actions, GameActions::kPhotoVariant3), GameActions::Find(actions, GameActions::kPhotoVariant4), GameActions::Find(actions, GameActions::kPhotoVariant5) };
    m_nextCameraAction = GameActions::Find(actions, GameActions::kPhotoNextCamera);
    // 撮影の Scene の間だけ有効にする（Play の組と同じ C キーもあるが、Play の Hop を読むのは DemoScene だけなので、撮影用の Scene では C はカメラにだけ効く）
    if (m_map.IsValid()) {
        actions.SetMapEnabled(m_map, false);
    }
    m_isMapEnabled = false;
}

void PhotoController::Attach(PhotoScene& scene) { m_scene = &scene; }

void PhotoController::Detach(const PhotoScene& scene) {
    if (m_scene == &scene) {
        m_scene = nullptr;
    }
    if (m_activeScene == &scene) {
        m_activeScene = nullptr;
    }
}

void PhotoController::Update(Engine::Application& application) {
    // 今の Scene が、登録した撮影の Scene のときだけ動く（切り替えの予約の間も、今の Scene で決める）
    const Engine::Scene* current = application.GetWorld().GetSceneManager().FindCurrent();
    PhotoScene* scene = (m_scene != nullptr && current == m_scene) ? m_scene : nullptr;
    // 前のフレームから続けて今の Scene か（替わったフレームは、数字のキーと C を読まない。替わったフレームは、Scene の Component の OnStart より前に
    // ここが呼ばれるので、見せ方を変えても、その後の OnStart が元に戻すことがある。下ろした Scene は Detach が m_activeScene から外す）
    const bool wasActive = scene != nullptr && scene == m_activeScene;
    m_activeScene = scene;

    // 組 Photo は撮影の Scene の間だけ有効（替えたのは、次のフレームの InputActions::Update から効く）
    const bool shouldEnableMap = scene != nullptr;
    if (m_actions != nullptr && m_map.IsValid() && shouldEnableMap != m_isMapEnabled) {
        m_actions->SetMapEnabled(m_map, shouldEnableMap);
        m_isMapEnabled = shouldEnableMap;
    }

    if (scene == nullptr) {
        // 撮影の Scene を出た: 変えた設定を戻す
        RestoreRenderSettings(application);
        return;
    }

    if (m_actions != nullptr && m_isMapEnabled && wasActive) {
        const Engine::InputActions& actions = *m_actions;
        // 数字のキー 1〜5: その Scene の見せ方を 1 つ切り替える。C: カメラを、用意した次の置き場所へ
        for (std::size_t i = 0; i < m_variantActions.size(); ++i) {
            if (actions.IsPressed(m_variantActions[i])) {
                scene->HandleVariantKey(i);
            }
        }
        if (actions.IsPressed(m_nextCameraAction)) {
            scene->NextCamera();
        }
    }

    ApplyRenderOverrides(application, scene->GetRenderOverrides());
}

void PhotoController::ApplyRenderOverrides(Engine::Application& application, const PhotoRenderOverrides& overrides) {
    Engine::RenderSystem& renderSystem = application.GetRenderSystem();
    // MSAA の数（フレームの外。GameMain::OnUpdate は RenderSystem::Draw の前なので、ここで場面の的を作り直してよい）
    if (overrides.m_msaaSampleCount.has_value()) {
        if (!m_savedMsaaSampleCount.has_value()) {
            m_savedMsaaSampleCount = renderSystem.GetMsaaSampleCount();
        }
        if (renderSystem.GetMsaaSampleCount() != *overrides.m_msaaSampleCount && renderSystem.IsMsaaSampleCountSupported(*overrides.m_msaaSampleCount)) {
            renderSystem.SetMsaaSampleCount(*overrides.m_msaaSampleCount);
        }
    }
    else if (m_savedMsaaSampleCount.has_value()) {
        renderSystem.SetMsaaSampleCount(*m_savedMsaaSampleCount);
        m_savedMsaaSampleCount.reset();
    }

    if (overrides.m_materialDebugView.has_value()) {
        if (!m_savedMaterialDebugView.has_value()) {
            m_savedMaterialDebugView = renderSystem.GetMaterialDebugView();
        }
        // 撮影の Scene の値が変わったとき（入ったときと、数字のキーで替えたとき）だけ入れる。その後に Game の窓の「表示」で選んだ値は、毎フレーム上書きしない
        if (m_appliedMaterialDebugView != overrides.m_materialDebugView) {
            renderSystem.SetMaterialDebugView(*overrides.m_materialDebugView);
            m_appliedMaterialDebugView = overrides.m_materialDebugView;
        }
    }
    else if (m_savedMaterialDebugView.has_value()) {
        renderSystem.SetMaterialDebugView(*m_savedMaterialDebugView);
        m_savedMaterialDebugView.reset();
        m_appliedMaterialDebugView.reset();
    }

    if (overrides.m_isParallelRecordingEnabled.has_value()) {
        if (!m_savedParallelRecording.has_value()) {
            m_savedParallelRecording = renderSystem.IsParallelRecordingEnabled();
        }
        renderSystem.SetParallelRecordingEnabled(*overrides.m_isParallelRecordingEnabled);
    }
    else if (m_savedParallelRecording.has_value()) {
        renderSystem.SetParallelRecordingEnabled(*m_savedParallelRecording);
        m_savedParallelRecording.reset();
    }

    if (overrides.m_isOcclusionCullingEnabled.has_value()) {
        if (!m_savedOcclusionCulling.has_value()) {
            m_savedOcclusionCulling = renderSystem.IsOcclusionCullingEnabled();
        }
        renderSystem.SetOcclusionCullingEnabled(*overrides.m_isOcclusionCullingEnabled);
    }
    else if (m_savedOcclusionCulling.has_value()) {
        renderSystem.SetOcclusionCullingEnabled(*m_savedOcclusionCulling);
        m_savedOcclusionCulling.reset();
    }

    if (overrides.m_isFrustumCullingEnabled.has_value()) {
        if (!m_savedFrustumCulling.has_value()) {
            m_savedFrustumCulling = renderSystem.IsFrustumCullingEnabled();
        }
        renderSystem.SetFrustumCullingEnabled(*overrides.m_isFrustumCullingEnabled);
    }
    else if (m_savedFrustumCulling.has_value()) {
        renderSystem.SetFrustumCullingEnabled(*m_savedFrustumCulling);
        m_savedFrustumCulling.reset();
    }

#if ENGINE_DEBUG_TOOLS
    // パストレースの視点（材質の表示と同じく、撮影の Scene の値が変わったときだけ入れる。使えない GPU では RenderSystem が std::nullopt のままにする）
    if (overrides.m_isPathTraced.has_value()) {
        if (!m_savedPathTracedView.has_value()) {
            m_savedPathTracedView = renderSystem.GetPathTracedView();
        }
        if (m_appliedPathTraced != overrides.m_isPathTraced) {
            renderSystem.SetPathTracedView(*overrides.m_isPathTraced ? std::optional<Engine::RenderViewId>(Engine::RenderViewId::Main) : std::nullopt);
            m_appliedPathTraced = overrides.m_isPathTraced;
        }
    }
    else if (m_savedPathTracedView.has_value()) {
        renderSystem.SetPathTracedView(*m_savedPathTracedView);
        m_savedPathTracedView.reset();
        m_appliedPathTraced.reset();
    }
#endif

    // LOD の偏り（終了時に settings.json の graphics.lodBias に残るので、撮影の Scene を出るときと保存の前に戻す）
    if (overrides.m_lodBias.has_value()) {
        if (!m_savedLodBias.has_value()) {
            m_savedLodBias = application.GetLodBias();
        }
        if (application.GetLodBias() != *overrides.m_lodBias) {
            application.SetLodBias(*overrides.m_lodBias);
        }
    }
    else if (m_savedLodBias.has_value()) {
        application.SetLodBias(*m_savedLodBias);
        m_savedLodBias.reset();
    }
}

void PhotoController::RestoreRenderSettings(Engine::Application& application) { ApplyRenderOverrides(application, PhotoRenderOverrides{}); }
