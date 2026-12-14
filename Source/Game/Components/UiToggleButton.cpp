#include "Game/Components/UiToggleButton.h"

#include "Engine/Platform/Input.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Scene/Scene.h"

UiToggleButton::UiToggleButton(Engine::GameObjectHandle target, const Engine::Vector4& pressedColor) : m_target(target), m_pressedColor(pressedColor) {}

void UiToggleButton::Describe(Engine::TypeBuilder<UiToggleButton>& t) {
    // 出し入れする物（物の欄。Scene のファイルには物の ID で書く。エンジン化の E2 ②）
    ENGINE_PROPERTY(t, "target", GetTarget, SetTarget).Label("出し入れする物", "Target");
    // 押している間に直した色は、すぐ UiImage に入れる（入れないと、次に押すまで見た目が変わらない。セッターは色を覚えるだけなので、入れた後の手当てで行う）
    ENGINE_PROPERTY(t, "pressedColor", GetPressedColor, SetPressedColor)
        .Label("押している間の色", "Pressed color")
        .ColorRgb()
        .OnChanged([](UiToggleButton& button) {
            if (!button.m_isPressed) {
                return;
            }
            if (Engine::UiImage* image = button.GetGameObject().FindComponent<Engine::UiImage>()) {
                image->SetColor(button.m_pressedColor);
            }
        });
    // 押しているかはマウスで決まる、その瞬間の状態なので、読むだけにする（読むだけの欄は書かれないので、書く関数は何もしない）
    t.Property("pressed", &UiToggleButton::IsPressed, [](UiToggleButton&, bool) {}).Label("押している", "Pressed").ReadOnly();
}

void UiToggleButton::OnDisable() { EndPress(); }

void UiToggleButton::Update([[maybe_unused]] float deltaTime) {
    Engine::UiImage* image = GetGameObject().FindComponent<Engine::UiImage>();
    if (image == nullptr) {
        return;
    }
    const Engine::Input& input = GetInput();
    const bool isAltDown = input.IsKeyDown(Engine::Key::Alt);
    if (m_isPressed) {
        // 押している間に Alt が来たら（カメラの操作の Component を付けたゲームでは、回り込みに移る）か、ボタンの UiImage が止まったら、押しを取り消す
        if (isAltDown || !image->IsActiveAndEnabled()) {
            EndPress();
            return;
        }
    }
    else {
        // Alt か、ほかのボタンを押している間の左は、押し始めにしない（Alt + 左は、カメラの操作の Component を付けたときの回り込みと同じ組み合わせ）
        if (!input.IsMousePressed(Engine::MouseButton::Left) || isAltDown || input.IsMouseDown(Engine::MouseButton::Right) ||
            input.IsMouseDown(Engine::MouseButton::Middle)) {
            return;
        }
        if (!image->IsScreenPointInside(input.GetMousePosition())) {
            return;
        }
        // 押していないときの色は押し始めに覚える（押していない間にインスペクターやコードで変えた色も、離したときに戻せるように）
        m_idleColor = image->GetColor();
        m_isPressed = true;
        image->SetColor(m_pressedColor);
    }
    // 左が離れたら押しを終える（押して同じフレームに離したタップも、ここで 1 回のクリックになる。押している間にマウスを取られたときも、
    // IsMouseDown が false になるので終えるが、離しが来ないので出し入れはしない）
    if (input.IsMouseDown(Engine::MouseButton::Left)) {
        return;
    }
    const bool isClicked = input.IsMouseReleased(Engine::MouseButton::Left) && image->IsScreenPointInside(input.GetMousePosition());
    EndPress();
    if (!isClicked) {
        return;
    }
    // ボタンの上で離したら、相手の GameObject を出し入れする（板の UiImage と字の UiText を一緒に。相手が消えていれば何もしない）
    if (Engine::GameObject* target = GetScene().Resolve(m_target)) {
        target->SetActive(!target->IsActive());
    }
}

void UiToggleButton::EndPress() {
    if (!m_isPressed) {
        return;
    }
    m_isPressed = false;
    if (Engine::UiImage* image = GetGameObject().FindComponent<Engine::UiImage>()) {
        image->SetColor(m_idleColor);
    }
}

ENGINE_REGISTER_COMPONENT(UiToggleButton, "Game");
