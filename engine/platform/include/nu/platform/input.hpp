#pragma once

#include "nu/math/math.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace nu {

/// Keys the engine tracks. New keys are appended before Count so existing values keep their meaning.
enum class Key : uint16_t {
    Unknown = 0,
    W,
    A,
    S,
    D,
    Q,
    E,
    R,
    F,
    Space,
    LeftShift,
    LeftCtrl,
    Escape,
    F1,
    F2,
    Tab,
    F12,
    F11,
    Enter,
    // v0.8: the rest of a keyboard, so controls can be rebound.
    B,
    C,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    T,
    U,
    V,
    X,
    Y,
    Z,
    Num0,
    Num1,
    Num2,
    Num3,
    Num4,
    Num5,
    Num6,
    Num7,
    Num8,
    Num9,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    Up,
    Down,
    Left,
    Right,
    RightShift,
    RightCtrl,
    LeftAlt,
    RightAlt,
    CapsLock,
    Backquote,
    Minus,
    Equals,
    LeftBracket,
    RightBracket,
    Backslash,
    Semicolon,
    Apostrophe,
    Comma,
    Period,
    Slash,
    Backspace,
    Insert,
    Delete,
    Home,
    End,
    PageUp,
    PageDown,
    Count
};

enum class MouseButton : uint8_t {
    Left = 0,
    Right,
    Middle,
    X1, ///< "Mouse 4" (side button, back)
    X2, ///< "Mouse 5" (side button, forward)
    Count
};

/// One physical key or mouse button, as stored in a control binding.
struct InputBinding {
    enum class Device : uint8_t {
        None,
        Key,
        Mouse
    };
    Device device = Device::None;
    uint16_t code = 0;

    [[nodiscard]] static constexpr InputBinding key(Key k) { return {Device::Key, static_cast<uint16_t>(k)}; }
    [[nodiscard]] static constexpr InputBinding mouse(MouseButton b) {
        return {Device::Mouse, static_cast<uint16_t>(b)};
    }
    [[nodiscard]] constexpr bool valid() const { return device != Device::None; }
    friend constexpr bool operator==(const InputBinding&, const InputBinding&) = default;
};

/// Full name for menus ("Left Shift", "Mouse 4"); "-" for an unbound binding.
[[nodiscard]] const char* inputBindingName(InputBinding binding);
/// Short label for HUD key badges ("Shift", "LMB").
[[nodiscard]] const char* inputBindingLabel(InputBinding binding);
/// Stable id for settings files ("key:left_shift", "mouse:x1", "none").
[[nodiscard]] std::string inputBindingId(InputBinding binding);
/// Inverse of inputBindingId. Returns false (and leaves `out` alone) for an unknown id.
[[nodiscard]] bool parseInputBinding(std::string_view id, InputBinding& out);

class Input {
public:
    Input();

    void beginFrame();
    void handleEvent(const SDL_Event& event);

    [[nodiscard]] bool keyDown(Key key) const;
    /// Rising edge latched until `clearPressedLatches()` (survives frames with no fixed step).
    [[nodiscard]] bool keyPressed(Key key) const;
    /// Same as keyPressed, but clears the latch for that key.
    [[nodiscard]] bool consumeKeyPressed(Key key);
    [[nodiscard]] bool keyReleased(Key key) const;
    /// Clears key and mouse press latches (not the last-press capture).
    void clearPressedLatches();

    [[nodiscard]] bool mouseDown(MouseButton button) const;
    /// Per-frame edge (true only in the frame the button went down).
    [[nodiscard]] bool mousePressed(MouseButton button) const;

    // Bindings: a key or mouse button, read the same way. "Pressed" is latched like keyPressed.
    [[nodiscard]] bool bindingDown(InputBinding binding) const;
    [[nodiscard]] bool bindingPressed(InputBinding binding) const;
    [[nodiscard]] bool consumeBindingPressed(InputBinding binding);

    /// The most recent key or mouse button that went down, for "press a key" rebinding. Kept
    /// until taken (clearPressedLatches does not drop it); taking it clears it.
    [[nodiscard]] std::optional<InputBinding> takeLastPress();
    void clearLastPress() { lastPress_.reset(); }

    [[nodiscard]] Vec2 mousePosition() const { return mousePos_; }
    [[nodiscard]] Vec2 mouseDelta() const { return mouseDelta_; }
    [[nodiscard]] float scrollDelta() const { return scrollDelta_; }

    /// Keys for moveAxis(): forward, back, left, right (default W, S, A, D).
    void setMoveBindings(InputBinding forward, InputBinding back, InputBinding left, InputBinding right);
    [[nodiscard]] Vec2 moveAxis() const;   // move bindings / left stick
    /// Degrees to turn this frame: mouse motion since the last frame, plus the right stick held for `seconds`.
    [[nodiscard]] Vec2 lookAxis(float seconds) const;

    void setRelativeMouse(bool enabled);
    [[nodiscard]] bool relativeMouse() const { return relativeMouse_; }

    /// Multiplier on mouse look (1.0 = default).
    void setLookSensitivity(float sensitivity);
    [[nodiscard]] float lookSensitivity() const { return lookSensitivity_; }

private:
    static int keyIndex(Key key);
    static Key mapScancode(SDL_Scancode sc);

    std::array<bool, static_cast<size_t>(Key::Count)> keys_{};
    std::array<bool, static_cast<size_t>(Key::Count)> keysPrev_{};
    std::array<bool, static_cast<size_t>(Key::Count)> pressedLatch_{};
    std::array<bool, static_cast<size_t>(MouseButton::Count)> mouse_{};
    std::array<bool, static_cast<size_t>(MouseButton::Count)> mousePrev_{};
    std::array<bool, static_cast<size_t>(MouseButton::Count)> mouseLatch_{};
    std::optional<InputBinding> lastPress_{};
    std::array<InputBinding, 4> moveBindings_{InputBinding::key(Key::W), InputBinding::key(Key::S),
                                              InputBinding::key(Key::A), InputBinding::key(Key::D)};

    Vec2 mousePos_{};
    Vec2 mouseDelta_{};
    float scrollDelta_ = 0.0f;
    bool relativeMouse_ = false;
    float lookSensitivity_ = 1.0f;

    SDL_Gamepad* gamepad_ = nullptr;
};

} // namespace nu
