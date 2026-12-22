#include "nu/platform/input.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>

namespace nu {

Input::Input() {
    int count = 0;
    const SDL_JoystickID* pads = SDL_GetGamepads(&count);
    if (pads && count > 0) {
        gamepad_ = SDL_OpenGamepad(pads[0]);
        if (gamepad_) {
            NU_LOG_INFO("Gamepad connected: {}", SDL_GetGamepadName(gamepad_));
        }
    }
}

void Input::beginFrame() {
    keysPrev_ = keys_;
    mousePrev_ = mouse_;
    mouseDelta_ = Vec2{0.0f, 0.0f};
    scrollDelta_ = 0.0f;
}

void Input::handleEvent(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        const Key key = mapScancode(event.key.scancode);
        const int idx = keyIndex(key);
        if (idx > 0) {
            const auto i = static_cast<size_t>(idx);
            if (event.type == SDL_EVENT_KEY_DOWN) {
                if (!event.key.repeat && !keys_[i]) {
                    pressedLatch_[i] = true;
                    lastPress_ = InputBinding::key(key);
                }
                keys_[i] = true;
            } else {
                keys_[i] = false;
            }
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        MouseButton btn = MouseButton::Count;
        if (event.button.button == SDL_BUTTON_LEFT) {
            btn = MouseButton::Left;
        } else if (event.button.button == SDL_BUTTON_RIGHT) {
            btn = MouseButton::Right;
        } else if (event.button.button == SDL_BUTTON_MIDDLE) {
            btn = MouseButton::Middle;
        } else if (event.button.button == SDL_BUTTON_X1) {
            btn = MouseButton::X1;
        } else if (event.button.button == SDL_BUTTON_X2) {
            btn = MouseButton::X2;
        }
        if (btn != MouseButton::Count) {
            const auto i = static_cast<size_t>(btn);
            const bool down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (down && !mouse_[i]) {
                mouseLatch_[i] = true;
                lastPress_ = InputBinding::mouse(btn);
            }
            mouse_[i] = down;
        }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION:
        mousePos_ = Vec2{event.motion.x, event.motion.y};
        mouseDelta_ += Vec2{event.motion.xrel, event.motion.yrel};
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        scrollDelta_ += event.wheel.y;
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        if (!gamepad_) {
            gamepad_ = SDL_OpenGamepad(event.gdevice.which);
        }
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (gamepad_ && SDL_GetGamepadID(gamepad_) == event.gdevice.which) {
            SDL_CloseGamepad(gamepad_);
            gamepad_ = nullptr;
        }
        break;
    default:
        break;
    }
}

bool Input::keyDown(Key key) const {
    return keys_[static_cast<size_t>(keyIndex(key))];
}

bool Input::keyPressed(Key key) const {
    const int i = keyIndex(key);
    return pressedLatch_[static_cast<size_t>(i)];
}

bool Input::consumeKeyPressed(Key key) {
    const int i = keyIndex(key);
    const auto idx = static_cast<size_t>(i);
    if (!pressedLatch_[idx]) {
        return false;
    }
    pressedLatch_[idx] = false;
    return true;
}

void Input::clearPressedLatches() {
    pressedLatch_.fill(false);
    mouseLatch_.fill(false);
}

bool Input::keyReleased(Key key) const {
    const int i = keyIndex(key);
    return !keys_[static_cast<size_t>(i)] && keysPrev_[static_cast<size_t>(i)];
}

bool Input::mouseDown(MouseButton button) const {
    return mouse_[static_cast<size_t>(button)];
}

bool Input::mousePressed(MouseButton button) const {
    const auto i = static_cast<size_t>(button);
    return mouse_[i] && !mousePrev_[i];
}

bool Input::bindingDown(InputBinding binding) const {
    switch (binding.device) {
    case InputBinding::Device::Key:
        return binding.code < static_cast<uint16_t>(Key::Count) && keys_[binding.code];
    case InputBinding::Device::Mouse:
        return binding.code < static_cast<uint16_t>(MouseButton::Count) && mouse_[binding.code];
    default:
        return false;
    }
}

bool Input::bindingPressed(InputBinding binding) const {
    switch (binding.device) {
    case InputBinding::Device::Key:
        return binding.code < static_cast<uint16_t>(Key::Count) && pressedLatch_[binding.code];
    case InputBinding::Device::Mouse:
        return binding.code < static_cast<uint16_t>(MouseButton::Count) && mouseLatch_[binding.code];
    default:
        return false;
    }
}

bool Input::consumeBindingPressed(InputBinding binding) {
    if (!bindingPressed(binding)) {
        return false;
    }
    if (binding.device == InputBinding::Device::Key) {
        pressedLatch_[binding.code] = false;
    } else {
        mouseLatch_[binding.code] = false;
    }
    return true;
}

std::optional<InputBinding> Input::takeLastPress() {
    const std::optional<InputBinding> press = lastPress_;
    lastPress_.reset();
    return press;
}

void Input::setMoveBindings(InputBinding forward, InputBinding back, InputBinding left, InputBinding right) {
    moveBindings_ = {forward, back, left, right};
}

Vec2 Input::moveAxis() const {
    Vec2 axis{0.0f, 0.0f};
    if (bindingDown(moveBindings_[0])) {
        axis.y += 1.0f;
    }
    if (bindingDown(moveBindings_[1])) {
        axis.y -= 1.0f;
    }
    if (bindingDown(moveBindings_[2])) {
        axis.x -= 1.0f;
    }
    if (bindingDown(moveBindings_[3])) {
        axis.x += 1.0f;
    }

    if (gamepad_) {
        const float lx = SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
        const float ly = SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
        constexpr float dead = 0.2f;
        if (std::fabs(lx) > dead) {
            axis.x += lx;
        }
        if (std::fabs(ly) > dead) {
            axis.y -= ly; // SDL Y+ is down
        }
    }

    const float len = glm::length(axis);
    if (len > 1.0f) {
        axis /= len;
    }
    return axis;
}

Vec2 Input::lookAxis(float seconds) const {
    Vec2 axis = mouseDelta_ * (0.12f * lookSensitivity_);
    const float stick = 360.0f * seconds * lookSensitivity_;
    if (gamepad_) {
        const float rx = SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHTX) / 32767.0f;
        const float ry = SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHTY) / 32767.0f;
        constexpr float dead = 0.15f;
        if (std::fabs(rx) > dead) {
            axis.x += rx * stick;
        }
        if (std::fabs(ry) > dead) {
            axis.y += ry * stick;
        }
    }
    return axis;
}

void Input::setRelativeMouse(bool enabled) {
    relativeMouse_ = enabled;
    SDL_SetWindowRelativeMouseMode(SDL_GetMouseFocus(), enabled);
}

void Input::setLookSensitivity(float sensitivity) {
    lookSensitivity_ = std::clamp(sensitivity, 0.1f, 3.0f);
}

int Input::keyIndex(Key key) {
    return static_cast<int>(key);
}

namespace {

struct KeyInfo {
    SDL_Scancode scancode;
    Key key;
    const char* id;    ///< Settings file id (after "key:"); nullptr for an alias scancode.
    const char* name;  ///< Menu name.
    const char* label; ///< HUD badge; nullptr = same as name.
};

// Every scancode the engine maps. One row per scancode; a Key can have alias rows (keypad Enter).
constexpr KeyInfo kKeys[] = {
    {SDL_SCANCODE_W, Key::W, "w", "W", nullptr},
    {SDL_SCANCODE_A, Key::A, "a", "A", nullptr},
    {SDL_SCANCODE_S, Key::S, "s", "S", nullptr},
    {SDL_SCANCODE_D, Key::D, "d", "D", nullptr},
    {SDL_SCANCODE_Q, Key::Q, "q", "Q", nullptr},
    {SDL_SCANCODE_E, Key::E, "e", "E", nullptr},
    {SDL_SCANCODE_R, Key::R, "r", "R", nullptr},
    {SDL_SCANCODE_F, Key::F, "f", "F", nullptr},
    {SDL_SCANCODE_B, Key::B, "b", "B", nullptr},
    {SDL_SCANCODE_C, Key::C, "c", "C", nullptr},
    {SDL_SCANCODE_G, Key::G, "g", "G", nullptr},
    {SDL_SCANCODE_H, Key::H, "h", "H", nullptr},
    {SDL_SCANCODE_I, Key::I, "i", "I", nullptr},
    {SDL_SCANCODE_J, Key::J, "j", "J", nullptr},
    {SDL_SCANCODE_K, Key::K, "k", "K", nullptr},
    {SDL_SCANCODE_L, Key::L, "l", "L", nullptr},
    {SDL_SCANCODE_M, Key::M, "m", "M", nullptr},
    {SDL_SCANCODE_N, Key::N, "n", "N", nullptr},
    {SDL_SCANCODE_O, Key::O, "o", "O", nullptr},
    {SDL_SCANCODE_P, Key::P, "p", "P", nullptr},
    {SDL_SCANCODE_T, Key::T, "t", "T", nullptr},
    {SDL_SCANCODE_U, Key::U, "u", "U", nullptr},
    {SDL_SCANCODE_V, Key::V, "v", "V", nullptr},
    {SDL_SCANCODE_X, Key::X, "x", "X", nullptr},
    {SDL_SCANCODE_Y, Key::Y, "y", "Y", nullptr},
    {SDL_SCANCODE_Z, Key::Z, "z", "Z", nullptr},
    {SDL_SCANCODE_0, Key::Num0, "0", "0", nullptr},
    {SDL_SCANCODE_1, Key::Num1, "1", "1", nullptr},
    {SDL_SCANCODE_2, Key::Num2, "2", "2", nullptr},
    {SDL_SCANCODE_3, Key::Num3, "3", "3", nullptr},
    {SDL_SCANCODE_4, Key::Num4, "4", "4", nullptr},
    {SDL_SCANCODE_5, Key::Num5, "5", "5", nullptr},
    {SDL_SCANCODE_6, Key::Num6, "6", "6", nullptr},
    {SDL_SCANCODE_7, Key::Num7, "7", "7", nullptr},
    {SDL_SCANCODE_8, Key::Num8, "8", "8", nullptr},
    {SDL_SCANCODE_9, Key::Num9, "9", "9", nullptr},
    {SDL_SCANCODE_F1, Key::F1, "f1", "F1", nullptr},
    {SDL_SCANCODE_F2, Key::F2, "f2", "F2", nullptr},
    {SDL_SCANCODE_F3, Key::F3, "f3", "F3", nullptr},
    {SDL_SCANCODE_F4, Key::F4, "f4", "F4", nullptr},
    {SDL_SCANCODE_F5, Key::F5, "f5", "F5", nullptr},
    {SDL_SCANCODE_F6, Key::F6, "f6", "F6", nullptr},
    {SDL_SCANCODE_F7, Key::F7, "f7", "F7", nullptr},
    {SDL_SCANCODE_F8, Key::F8, "f8", "F8", nullptr},
    {SDL_SCANCODE_F9, Key::F9, "f9", "F9", nullptr},
    {SDL_SCANCODE_F10, Key::F10, "f10", "F10", nullptr},
    {SDL_SCANCODE_F11, Key::F11, "f11", "F11", nullptr},
    {SDL_SCANCODE_F12, Key::F12, "f12", "F12", nullptr},
    {SDL_SCANCODE_SPACE, Key::Space, "space", "Space", nullptr},
    {SDL_SCANCODE_LSHIFT, Key::LeftShift, "left_shift", "Left Shift", "Shift"},
    {SDL_SCANCODE_RSHIFT, Key::RightShift, "right_shift", "Right Shift", "R Shift"},
    {SDL_SCANCODE_LCTRL, Key::LeftCtrl, "left_ctrl", "Left Ctrl", "Ctrl"},
    {SDL_SCANCODE_RCTRL, Key::RightCtrl, "right_ctrl", "Right Ctrl", "R Ctrl"},
    {SDL_SCANCODE_LALT, Key::LeftAlt, "left_alt", "Left Alt", "Alt"},
    {SDL_SCANCODE_RALT, Key::RightAlt, "right_alt", "Right Alt", "R Alt"},
    {SDL_SCANCODE_CAPSLOCK, Key::CapsLock, "caps_lock", "Caps Lock", "Caps"},
    {SDL_SCANCODE_ESCAPE, Key::Escape, "escape", "Esc", nullptr},
    {SDL_SCANCODE_TAB, Key::Tab, "tab", "Tab", nullptr},
    {SDL_SCANCODE_RETURN, Key::Enter, "enter", "Enter", nullptr},
    {SDL_SCANCODE_KP_ENTER, Key::Enter, nullptr, nullptr, nullptr},
    {SDL_SCANCODE_UP, Key::Up, "up", "Up Arrow", "Up"},
    {SDL_SCANCODE_DOWN, Key::Down, "down", "Down Arrow", "Down"},
    {SDL_SCANCODE_LEFT, Key::Left, "left", "Left Arrow", "Left"},
    {SDL_SCANCODE_RIGHT, Key::Right, "right", "Right Arrow", "Right"},
    {SDL_SCANCODE_GRAVE, Key::Backquote, "backquote", "`", nullptr},
    {SDL_SCANCODE_MINUS, Key::Minus, "minus", "Minus", "-"},
    {SDL_SCANCODE_EQUALS, Key::Equals, "equals", "=", nullptr},
    {SDL_SCANCODE_LEFTBRACKET, Key::LeftBracket, "left_bracket", "[", nullptr},
    {SDL_SCANCODE_RIGHTBRACKET, Key::RightBracket, "right_bracket", "]", nullptr},
    {SDL_SCANCODE_BACKSLASH, Key::Backslash, "backslash", "\\", nullptr},
    {SDL_SCANCODE_SEMICOLON, Key::Semicolon, "semicolon", ";", nullptr},
    {SDL_SCANCODE_APOSTROPHE, Key::Apostrophe, "apostrophe", "'", nullptr},
    {SDL_SCANCODE_COMMA, Key::Comma, "comma", ",", nullptr},
    {SDL_SCANCODE_PERIOD, Key::Period, "period", ".", nullptr},
    {SDL_SCANCODE_SLASH, Key::Slash, "slash", "/", nullptr},
    {SDL_SCANCODE_BACKSPACE, Key::Backspace, "backspace", "Backspace", "Bksp"},
    {SDL_SCANCODE_INSERT, Key::Insert, "insert", "Insert", "Ins"},
    {SDL_SCANCODE_DELETE, Key::Delete, "delete", "Delete", "Del"},
    {SDL_SCANCODE_HOME, Key::Home, "home", "Home", nullptr},
    {SDL_SCANCODE_END, Key::End, "end", "End", nullptr},
    {SDL_SCANCODE_PAGEUP, Key::PageUp, "page_up", "Page Up", "PgUp"},
    {SDL_SCANCODE_PAGEDOWN, Key::PageDown, "page_down", "Page Down", "PgDn"},
};

struct MouseInfo {
    MouseButton button;
    const char* id;
    const char* name;
    const char* label;
};

constexpr MouseInfo kMouse[] = {
    {MouseButton::Left, "left", "Left Mouse", "LMB"},
    {MouseButton::Right, "right", "Right Mouse", "RMB"},
    {MouseButton::Middle, "middle", "Middle Mouse", "MMB"},
    {MouseButton::X1, "x1", "Mouse 4", "M4"},
    {MouseButton::X2, "x2", "Mouse 5", "M5"},
};

const KeyInfo* findKey(Key key) {
    for (const KeyInfo& k : kKeys) {
        if (k.key == key && k.id != nullptr) {
            return &k;
        }
    }
    return nullptr;
}

const MouseInfo* findMouse(MouseButton button) {
    for (const MouseInfo& m : kMouse) {
        if (m.button == button) {
            return &m;
        }
    }
    return nullptr;
}

} // namespace

Key Input::mapScancode(SDL_Scancode sc) {
    for (const KeyInfo& k : kKeys) {
        if (k.scancode == sc) {
            return k.key;
        }
    }
    return Key::Unknown;
}

const char* inputBindingName(InputBinding binding) {
    if (binding.device == InputBinding::Device::Key) {
        if (const KeyInfo* k = findKey(static_cast<Key>(binding.code))) {
            return k->name;
        }
    } else if (binding.device == InputBinding::Device::Mouse) {
        if (const MouseInfo* m = findMouse(static_cast<MouseButton>(binding.code))) {
            return m->name;
        }
    }
    return "-";
}

const char* inputBindingLabel(InputBinding binding) {
    if (binding.device == InputBinding::Device::Key) {
        if (const KeyInfo* k = findKey(static_cast<Key>(binding.code))) {
            return k->label != nullptr ? k->label : k->name;
        }
    } else if (binding.device == InputBinding::Device::Mouse) {
        if (const MouseInfo* m = findMouse(static_cast<MouseButton>(binding.code))) {
            return m->label;
        }
    }
    return "-";
}

std::string inputBindingId(InputBinding binding) {
    if (binding.device == InputBinding::Device::Key) {
        if (const KeyInfo* k = findKey(static_cast<Key>(binding.code))) {
            return std::string("key:") + k->id;
        }
    } else if (binding.device == InputBinding::Device::Mouse) {
        if (const MouseInfo* m = findMouse(static_cast<MouseButton>(binding.code))) {
            return std::string("mouse:") + m->id;
        }
    }
    return "none";
}

bool parseInputBinding(std::string_view id, InputBinding& out) {
    if (id == "none") {
        out = InputBinding{};
        return true;
    }
    if (id.starts_with("key:")) {
        const std::string_view rest = id.substr(4);
        for (const KeyInfo& k : kKeys) {
            if (k.id != nullptr && rest == k.id) {
                out = InputBinding::key(k.key);
                return true;
            }
        }
    } else if (id.starts_with("mouse:")) {
        const std::string_view rest = id.substr(6);
        for (const MouseInfo& m : kMouse) {
            if (rest == m.id) {
                out = InputBinding::mouse(m.button);
                return true;
            }
        }
    }
    return false;
}

} // namespace nu
