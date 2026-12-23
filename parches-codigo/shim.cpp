// SFML 2 shim for Witch Blast: SDL2 (window/input/audio/image/ttf) + GLES2.
// See ../shim-report.md for the covered API, button order and limitations.
#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_mixer.h>
#include <SDL_ttf.h>
#include <GLES2/gl2.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace { unsigned g_reqW=960,g_reqH=540,g_physW=640,g_physH=480; }
extern "C" { void __real_glViewport(int,int,int,int); }
namespace sf {
const Color Color::Black(0, 0, 0, 255);
const Color Color::White(255, 255, 255, 255);
const Color Color::Red(255, 0, 0, 255);
const Color Color::Green(0, 255, 0, 255);
const Color Color::Blue(0, 0, 255, 255);
const Color Color::Yellow(255, 255, 0, 255);
const Color Color::Magenta(255, 0, 255, 255);
const Color Color::Cyan(0, 255, 255, 255);
const Color Color::Transparent(0, 0, 0, 0);
const Transform Transform::Identity;
const RenderStates RenderStates::Default;
const Time Time::Zero;
} // namespace sf

namespace {

using namespace sf;

Int64 nowUs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return Int64(ts.tv_sec) * 1000000 + ts.tv_nsec / 1000;
}
bool envFlag(const char* name) {
    const char* v = std::getenv(name);
    return v && v[0] && std::strcmp(v, "0") != 0;
}
int envInt(const char* name, int dflt) {
    const char* v = std::getenv(name);
    return v ? std::atoi(v) : dflt;
}

// ---------------------------------------------------------------- input state
struct Pad {
    SDL_GameController* gc;
    SDL_Joystick* joy;      // fallback when no controller mapping
    SDL_JoystickID instance;
    Pad() : gc(NULL), joy(NULL), instance(-1) {}
};
struct Input {
    bool sdlInit;
    bool keys[Keyboard::KeyCount];
    bool mouseBtn[Mouse::ButtonCount];
    int mouseX, mouseY;
    bool focus;
    std::deque<Event> queue;
    std::vector<Pad> pads;
    // test hooks (host): WB_AUTOKEY="2000:Return,4000:Down"
    struct AutoKey { Int64 atUs; Keyboard::Key key; bool done; };
    std::vector<AutoKey> autoKeys;
    std::vector<std::pair<Int64, Keyboard::Key> > autoRelease;
    Int64 startUs;
    Input() : sdlInit(false), mouseX(0), mouseY(0), focus(true), startUs(nowUs()) {
        std::memset(keys, 0, sizeof(keys));
        std::memset(mouseBtn, 0, sizeof(mouseBtn));
    }
};
Input& in() { static Input s; return s; }

Keyboard::Key keyFromName(const std::string& n) {
    struct E { const char* name; Keyboard::Key key; };
    static const E table[] = {
        {"Escape", Keyboard::Escape}, {"Return", Keyboard::Return}, {"Enter", Keyboard::Return},
        {"Space", Keyboard::Space}, {"Up", Keyboard::Up}, {"Down", Keyboard::Down},
        {"Left", Keyboard::Left}, {"Right", Keyboard::Right}, {"Tab", Keyboard::Tab},
        {"BackSpace", Keyboard::BackSpace}, {"LShift", Keyboard::LShift},
        {"RShift", Keyboard::RShift}, {"LControl", Keyboard::LControl},
        {"RControl", Keyboard::RControl}, {"LAlt", Keyboard::LAlt},
    };
    for (std::size_t i = 0; i < sizeof(table)/sizeof(table[0]); i++)
        if (n == table[i].name) return table[i].key;
    if (n.size() == 1 && n[0] >= 'A' && n[0] <= 'Z')
        return Keyboard::Key(Keyboard::A + (n[0] - 'A'));
    if (n.size() == 1 && n[0] >= '0' && n[0] <= '9')
        return Keyboard::Key(Keyboard::Num0 + (n[0] - '0'));
    return Keyboard::Unknown;
}

void openPad(int deviceIndex) {
    Pad p;
    if (SDL_IsGameController(deviceIndex)) {
        p.gc = SDL_GameControllerOpen(deviceIndex);
        if (p.gc) p.instance = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p.gc));
    }
    if (!p.gc) {
        p.joy = SDL_JoystickOpen(deviceIndex);
        if (p.joy) p.instance = SDL_JoystickInstanceID(p.joy);
    }
    if (!p.gc && !p.joy) return;
    // reuse a freed slot so indices stay stable
    for (std::size_t i = 0; i < in().pads.size(); i++)
        if (!in().pads[i].gc && !in().pads[i].joy) { in().pads[i] = p; return; }
    in().pads.push_back(p);
}

bool ensureSDL() {
    if (in().sdlInit) return true;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "[shim] SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    in().sdlInit = true;
    SDL_GameControllerEventState(SDL_ENABLE);
    SDL_JoystickEventState(SDL_ENABLE);
    for (int i = 0; i < SDL_NumJoysticks(); i++) openPad(i);
    // parse WB_AUTOKEY once
    if (const char* spec = std::getenv("WB_AUTOKEY")) {
        std::string s(spec);
        std::size_t pos = 0;
        while (pos < s.size()) {
            std::size_t comma = s.find(',', pos);
            std::string item = s.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
            std::size_t colon = item.find(':');
            if (colon != std::string::npos) {
                Input::AutoKey ak;
                ak.atUs = in().startUs + Int64(std::atoi(item.substr(0, colon).c_str())) * 1000;
                ak.key = keyFromName(item.substr(colon + 1));
                ak.done = false;
                if (ak.key != Keyboard::Unknown) in().autoKeys.push_back(ak);
            }
            if (comma == std::string::npos) break;
            pos = comma + 1;
        }
    }
    return true;
}

Keyboard::Key mapScancode(SDL_Scancode sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z)
        return Keyboard::Key(Keyboard::A + (sc - SDL_SCANCODE_A));
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9)
        return Keyboard::Key(Keyboard::Num1 + (sc - SDL_SCANCODE_1));
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12)
        return Keyboard::Key(Keyboard::F1 + (sc - SDL_SCANCODE_F1));
    if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9)
        return Keyboard::Key(Keyboard::Numpad1 + (sc - SDL_SCANCODE_KP_1));
    switch (sc) {
        case SDL_SCANCODE_0: return Keyboard::Num0;
        case SDL_SCANCODE_ESCAPE: return Keyboard::Escape;
        case SDL_SCANCODE_LCTRL: return Keyboard::LControl;
        case SDL_SCANCODE_LSHIFT: return Keyboard::LShift;
        case SDL_SCANCODE_LALT: return Keyboard::LAlt;
        case SDL_SCANCODE_LGUI: return Keyboard::LSystem;
        case SDL_SCANCODE_RCTRL: return Keyboard::RControl;
        case SDL_SCANCODE_RSHIFT: return Keyboard::RShift;
        case SDL_SCANCODE_RALT: return Keyboard::RAlt;
        case SDL_SCANCODE_RGUI: return Keyboard::RSystem;
        case SDL_SCANCODE_MENU: return Keyboard::Menu;
        case SDL_SCANCODE_LEFTBRACKET: return Keyboard::LBracket;
        case SDL_SCANCODE_RIGHTBRACKET: return Keyboard::RBracket;
        case SDL_SCANCODE_SEMICOLON: return Keyboard::SemiColon;
        case SDL_SCANCODE_COMMA: return Keyboard::Comma;
        case SDL_SCANCODE_PERIOD: return Keyboard::Period;
        case SDL_SCANCODE_APOSTROPHE: return Keyboard::Quote;
        case SDL_SCANCODE_SLASH: return Keyboard::Slash;
        case SDL_SCANCODE_BACKSLASH: return Keyboard::BackSlash;
        case SDL_SCANCODE_GRAVE: return Keyboard::Tilde;
        case SDL_SCANCODE_EQUALS: return Keyboard::Equal;
        case SDL_SCANCODE_MINUS: return Keyboard::Dash;
        case SDL_SCANCODE_SPACE: return Keyboard::Space;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return Keyboard::Return;
        case SDL_SCANCODE_BACKSPACE: return Keyboard::BackSpace;
        case SDL_SCANCODE_TAB: return Keyboard::Tab;
        case SDL_SCANCODE_PAGEUP: return Keyboard::PageUp;
        case SDL_SCANCODE_PAGEDOWN: return Keyboard::PageDown;
        case SDL_SCANCODE_END: return Keyboard::End;
        case SDL_SCANCODE_HOME: return Keyboard::Home;
        case SDL_SCANCODE_INSERT: return Keyboard::Insert;
        case SDL_SCANCODE_DELETE: return Keyboard::Delete;
        case SDL_SCANCODE_KP_PLUS: return Keyboard::Add;
        case SDL_SCANCODE_KP_MINUS: return Keyboard::Subtract;
        case SDL_SCANCODE_KP_MULTIPLY: return Keyboard::Multiply;
        case SDL_SCANCODE_KP_DIVIDE: return Keyboard::Divide;
        case SDL_SCANCODE_LEFT: return Keyboard::Left;
        case SDL_SCANCODE_RIGHT: return Keyboard::Right;
        case SDL_SCANCODE_UP: return Keyboard::Up;
        case SDL_SCANCODE_DOWN: return Keyboard::Down;
        case SDL_SCANCODE_KP_0: return Keyboard::Numpad0;
        case SDL_SCANCODE_PAUSE: return Keyboard::Pause;
        default: return Keyboard::Unknown;
    }
}

// Virtual button order exposed as sf::Joystick buttons (documented):
// 0=A(south) 1=B(east) 2=X(west) 3=Y(north) 4=LB 5=RB 6=LT 7=RT
// 8=Back/Select 9=Start 10=L3 11=R3 12=DpadUp 13=DpadDown 14=DpadLeft
// 15=DpadRight 16=Guide.  (SDL positional naming; on RG Nintendo labels
// 0..3 are B,A,Y,X -- the diamond positions match the game's defaults.)
const int kVirtualButtons = 17;
bool padButton(const Pad& p, unsigned int button) {
    if (p.gc) {
        switch (button) {
            case 0: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_A);
            case 1: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_B);
            case 2: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_X);
            case 3: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_Y);
            case 4: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
            case 5: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
            case 6: return SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000;
            case 7: return SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000;
            case 8: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_BACK);
            case 9: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_START);
            case 10: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_LEFTSTICK);
            case 11: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_RIGHTSTICK);
            case 12: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_UP);
            case 13: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
            case 14: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
            case 15: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
            case 16: return SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_GUIDE);
            default: return false;
        }
    }
    if (p.joy) return SDL_JoystickGetButton(p.joy, int(button)) != 0;
    return false;
}
float normAxis(Sint16 v) {
    float f = v / 327.67f;
    if (f > 100.0f) f = 100.0f;
    if (f < -100.0f) f = -100.0f;
    return f;
}
float padAxis(const Pad& p, Joystick::Axis axis) {
    if (p.gc) {
        float dpadX = (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) ? 100.0f : 0.0f)
                    - (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT) ? 100.0f : 0.0f);
        float dpadY = (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN) ? 100.0f : 0.0f)
                    - (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_UP) ? 100.0f : 0.0f);
        switch (axis) {
            case Joystick::X: { float v = normAxis(SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_LEFTX));
                                return dpadX != 0 ? dpadX : v; }
            case Joystick::Y: { float v = normAxis(SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_LEFTY));
                                return dpadY != 0 ? dpadY : v; }
            case Joystick::Z: return normAxis(SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT))
                                    - normAxis(SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
            case Joystick::R: return normAxis(SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_RIGHTY));
            case Joystick::U: return normAxis(SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_RIGHTX));
            case Joystick::V: return normAxis(SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_RIGHTY));
            case Joystick::PovX: return dpadX;
            case Joystick::PovY: return dpadY;
        }
    }
    if (p.joy) {
        int n = SDL_JoystickNumAxes(p.joy);
        int idx = -1;
        switch (axis) {
            case Joystick::X: idx = 0; break;
            case Joystick::Y: idx = 1; break;
            case Joystick::Z: idx = 2; break;
            case Joystick::R: idx = 3; break;
            case Joystick::U: idx = 4; break;
            case Joystick::V: idx = 5; break;
            case Joystick::PovX: case Joystick::PovY: {
                if (SDL_JoystickNumHats(p.joy) > 0) {
                    Uint8 h = SDL_JoystickGetHat(p.joy, 0);
                    if (axis == Joystick::PovX)
                        return (h & SDL_HAT_RIGHT) ? 100.0f : (h & SDL_HAT_LEFT) ? -100.0f : 0.0f;
                    return (h & SDL_HAT_DOWN) ? 100.0f : (h & SDL_HAT_UP) ? -100.0f : 0.0f;
                }
                return 0.0f;
            }
        }
        float v = (idx >= 0 && idx < n) ? normAxis(SDL_JoystickGetAxis(p.joy, idx)) : 0.0f;
        if ((axis == Joystick::X || axis == Joystick::Y) && SDL_JoystickNumHats(p.joy) > 0) {
            float pov = padAxis(p, axis == Joystick::X ? Joystick::PovX : Joystick::PovY);
            if (pov != 0) return pov;
        }
        return v;
    }
    return 0.0f;
}
int padIndexByInstance(SDL_JoystickID id) {
    for (std::size_t i = 0; i < in().pads.size(); i++)
        if ((in().pads[i].gc || in().pads[i].joy) && in().pads[i].instance == id) return int(i);
    return -1;
}
int virtualButtonFromSDL(Uint8 b) {
    switch (b) {
        case SDL_CONTROLLER_BUTTON_A: return 0;
        case SDL_CONTROLLER_BUTTON_B: return 1;
        case SDL_CONTROLLER_BUTTON_X: return 2;
        case SDL_CONTROLLER_BUTTON_Y: return 3;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return 4;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return 5;
        case SDL_CONTROLLER_BUTTON_BACK: return 8;
        case SDL_CONTROLLER_BUTTON_START: return 9;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return 10;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return 11;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return 12;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return 13;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return 14;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return 15;
        case SDL_CONTROLLER_BUTTON_GUIDE: return 16;
        default: return -1;
    }
}

void pushKeyEvent(Event::EventType type, Keyboard::Key code) {
    Event e; e.type = type; e.key.code = code;
    e.key.alt = in().keys[Keyboard::LAlt] || in().keys[Keyboard::RAlt];
    e.key.control = in().keys[Keyboard::LControl] || in().keys[Keyboard::RControl];
    e.key.shift = in().keys[Keyboard::LShift] || in().keys[Keyboard::RShift];
    e.key.system = in().keys[Keyboard::LSystem] || in().keys[Keyboard::RSystem];
    in().queue.push_back(e);
}

void pumpEvents() {
    if (!ensureSDL()) return;
    // auto-key test hook
    Int64 now = nowUs();
    for (std::size_t i = 0; i < in().autoKeys.size(); i++) {
        Input::AutoKey& ak = in().autoKeys[i];
        if (!ak.done && now >= ak.atUs) {
            ak.done = true;
            in().keys[ak.key] = true;
            pushKeyEvent(Event::KeyPressed, ak.key);
            in().autoRelease.push_back(std::make_pair(now + 150000, ak.key));
        }
    }
    for (std::size_t i = 0; i < in().autoRelease.size();) {
        if (now >= in().autoRelease[i].first) {
            in().keys[in().autoRelease[i].second] = false;
            pushKeyEvent(Event::KeyReleased, in().autoRelease[i].second);
            in().autoRelease.erase(in().autoRelease.begin() + i);
        } else i++;
    }
    // Virtual mouse (right stick) + JoystickMoved menu navigation.
    {
        static Int64 lastAxisUs = 0; static float vmouseX = 320, vmouseY = 240; static bool r3was = false;
        if (now - lastAxisUs > 16000 && !in().pads.empty() && in().pads[0].gc) {
            float dt = lastAxisUs ? (now - lastAxisUs) / 1000000.0f : 0.016f;
            lastAxisUs = now;
            float rx = padAxis(in().pads[0], Joystick::U), ry = padAxis(in().pads[0], Joystick::V);
            if (std::abs(rx) > 18 || std::abs(ry) > 18) {
                vmouseX += rx * 4.0f * dt; vmouseY += ry * 4.0f * dt;
                if (vmouseX < 0) vmouseX = 0; if (vmouseY < 0) vmouseY = 0;
                if (vmouseX > 2000) vmouseX = 2000; if (vmouseY > 2000) vmouseY = 2000;
                in().mouseX = int(vmouseX); in().mouseY = int(vmouseY);
                Event e; e.type = Event::MouseMoved; e.mouseMove.x = in().mouseX; e.mouseMove.y = in().mouseY;
                in().queue.push_back(e);
            }
            bool r3 = padButton(in().pads[0], 11);
            if (r3 != r3was) {
                r3was = r3; in().mouseBtn[Mouse::Left] = r3;
                Event e; e.type = r3 ? Event::MouseButtonPressed : Event::MouseButtonReleased;
                e.mouseButton.button = Mouse::Left; e.mouseButton.x = in().mouseX; e.mouseButton.y = in().mouseY;
                in().queue.push_back(e);
            }
            static Int64 lastNavUs = 0;
            if (now - lastNavUs > 220000) {
                const Joystick::Axis axes[4] = {Joystick::X, Joystick::Y, Joystick::PovX, Joystick::PovY};
                for (int i = 0; i < 4; i++) {
                    float v = padAxis(in().pads[0], axes[i]);
                    if (std::abs(v) >= 95) {
                        Event e; e.type = Event::JoystickMoved; e.joystickMove.joystickId = 0;
                        e.joystickMove.axis = axes[i]; e.joystickMove.position = v > 0 ? 100.0f : -100.0f;
                        in().queue.push_back(e); lastNavUs = now;
                    }
                }
            }
        }
    }
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        Event e;
        switch (ev.type) {
            case SDL_QUIT:
                e.type = Event::Closed; in().queue.push_back(e); break;
            case SDL_WINDOWEVENT:
                switch (ev.window.event) {
                    case SDL_WINDOWEVENT_CLOSE:
                        e.type = Event::Closed; in().queue.push_back(e); break;
                    case SDL_WINDOWEVENT_RESIZED:
                    case SDL_WINDOWEVENT_SIZE_CHANGED:
                        e.type = Event::Resized;
                        e.size.width = unsigned(ev.window.data1);
                        e.size.height = unsigned(ev.window.data2);
                        in().queue.push_back(e); break;
                    case SDL_WINDOWEVENT_FOCUS_GAINED:
                        in().focus = true; e.type = Event::GainedFocus; in().queue.push_back(e); break;
                    case SDL_WINDOWEVENT_FOCUS_LOST:
                        in().focus = false; e.type = Event::LostFocus; in().queue.push_back(e); break;
                    case SDL_WINDOWEVENT_ENTER:
                        e.type = Event::MouseEntered; in().queue.push_back(e); break;
                    case SDL_WINDOWEVENT_LEAVE:
                        e.type = Event::MouseLeft; in().queue.push_back(e); break;
                    default: break;
                }
                break;
            case SDL_KEYDOWN: case SDL_KEYUP: {
                Keyboard::Key k = mapScancode(ev.key.keysym.scancode);
                if (k != Keyboard::Unknown) {
                    bool down = ev.type == SDL_KEYDOWN;
                    bool was = in().keys[k];
                    in().keys[k] = down;
                    if (down && was && !envFlag("WB_KEY_REPEAT")) break; // SFML default: repeat on; game doesn't care
                    pushKeyEvent(down ? Event::KeyPressed : Event::KeyReleased, k);
                }
                break;
            }
            case SDL_TEXTINPUT: {
                // decode first UTF-8 codepoint (game only uses < 128)
                const unsigned char* s = reinterpret_cast<const unsigned char*>(ev.text.text);
                Uint32 cp = 0;
                if (s[0] < 0x80) cp = s[0];
                else if ((s[0] & 0xE0) == 0xC0) cp = ((s[0] & 0x1F) << 6) | (s[1] & 0x3F);
                else if ((s[0] & 0xF0) == 0xE0) cp = ((s[0] & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
                else if ((s[0] & 0xF8) == 0xF0) cp = ((s[0] & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
                if (cp) { e.type = Event::TextEntered; e.text.unicode = cp; in().queue.push_back(e); }
                break;
            }
            case SDL_MOUSEMOTION:
                in().mouseX = ev.motion.x; in().mouseY = ev.motion.y;
                e.type = Event::MouseMoved; e.mouseMove.x = ev.motion.x; e.mouseMove.y = ev.motion.y;
                in().queue.push_back(e); break;
            case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
                int b = ev.button.button == SDL_BUTTON_LEFT ? Mouse::Left
                      : ev.button.button == SDL_BUTTON_RIGHT ? Mouse::Right
                      : ev.button.button == SDL_BUTTON_MIDDLE ? Mouse::Middle
                      : ev.button.button == SDL_BUTTON_X1 ? Mouse::XButton1 : Mouse::XButton2;
                in().mouseBtn[b] = ev.type == SDL_MOUSEBUTTONDOWN;
                in().mouseX = ev.button.x; in().mouseY = ev.button.y;
                e.type = ev.type == SDL_MOUSEBUTTONDOWN ? Event::MouseButtonPressed : Event::MouseButtonReleased;
                e.mouseButton.button = Mouse::Button(b);
                e.mouseButton.x = ev.button.x; e.mouseButton.y = ev.button.y;
                in().queue.push_back(e); break;
            }
            case SDL_MOUSEWHEEL:
                e.type = Event::MouseWheelMoved;
                e.mouseWheel.delta = ev.wheel.y;
                e.mouseWheel.x = in().mouseX; e.mouseWheel.y = in().mouseY;
                in().queue.push_back(e); break;
            case SDL_CONTROLLERDEVICEADDED: {
                openPad(ev.cdevice.which);
                int idx = padIndexByInstance(SDL_JoystickGetDeviceInstanceID(ev.cdevice.which));
                e.type = Event::JoystickConnected;
                e.joystickConnect.joystickId = unsigned(idx < 0 ? 0 : idx);
                in().queue.push_back(e); break;
            }
            case SDL_CONTROLLERDEVICEREMOVED: case SDL_JOYDEVICEADDED: case SDL_JOYDEVICEREMOVED: {
                if (ev.type == SDL_JOYDEVICEADDED) {
                    if (!SDL_IsGameController(ev.jdevice.which)) openPad(ev.jdevice.which);
                    break;
                }
                SDL_JoystickID id = ev.type == SDL_CONTROLLERDEVICEREMOVED ? ev.cdevice.which : ev.jdevice.which;
                int idx = padIndexByInstance(id);
                if (idx >= 0) {
                    if (in().pads[idx].gc) SDL_GameControllerClose(in().pads[idx].gc);
                    if (in().pads[idx].joy) SDL_JoystickClose(in().pads[idx].joy);
                    in().pads[idx] = Pad();
                    e.type = Event::JoystickDisconnected;
                    e.joystickConnect.joystickId = unsigned(idx);
                    in().queue.push_back(e);
                }
                break;
            }
            case SDL_CONTROLLERBUTTONDOWN: case SDL_CONTROLLERBUTTONUP: {
                int idx = padIndexByInstance(ev.cbutton.which);
                int vb = virtualButtonFromSDL(ev.cbutton.button);
                if (idx >= 0 && vb >= 0) {
                    e.type = ev.type == SDL_CONTROLLERBUTTONDOWN ? Event::JoystickButtonPressed
                                                                 : Event::JoystickButtonReleased;
                    e.joystickButton.joystickId = unsigned(idx);
                    e.joystickButton.button = unsigned(vb);
                    in().queue.push_back(e);
                    // M.A.R.S. menus navigate natively with joystick buttons;
                    // only Start also sends Escape (pause/abort).
                    if (idx == 0 && vb == 9) {
                        Keyboard::Key k = Keyboard::Escape;
                        bool down = ev.type == SDL_CONTROLLERBUTTONDOWN;
                        in().keys[k] = down;
                        pushKeyEvent(down ? Event::KeyPressed : Event::KeyReleased, k);
                    }
                }
                break;
            }
            case SDL_JOYBUTTONDOWN: case SDL_JOYBUTTONUP: {
                int idx = padIndexByInstance(ev.jbutton.which);
                if (idx >= 0 && !in().pads[idx].gc) {
                    e.type = ev.type == SDL_JOYBUTTONDOWN ? Event::JoystickButtonPressed
                                                          : Event::JoystickButtonReleased;
                    e.joystickButton.joystickId = unsigned(idx);
                    e.joystickButton.button = ev.jbutton.button;
                    in().queue.push_back(e);
                }
                break;
            }
            default: break;
        }
    }
}

// ---------------------------------------------------------------- GL renderer
struct GLState {
    bool ready;
    GLuint program, vbo, whiteTex;
    GLint aPos, aUv, aCol, uTex;
    GLState() : ready(false), program(0), vbo(0), whiteTex(0) {}
};
GLState& gls() { static GLState s; return s; }

GLuint compileShader(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512]; glGetShaderInfoLog(sh, sizeof(log), NULL, log);
        std::fprintf(stderr, "[shim] shader compile failed: %s\n", log);
    }
    return sh;
}
bool initGL() {
    if (gls().ready) return true;
    const char* vs =
        "attribute vec2 aPos;\nattribute vec2 aUv;\nattribute vec4 aCol;\n"
        "varying vec2 vUv;\nvarying vec4 vCol;\n"
        "void main(){ vUv=aUv; vCol=aCol; gl_Position=vec4(aPos,0.0,1.0); }\n";
    const char* fs = envFlag("MARS_GL_DESKTOP") ?
        "uniform sampler2D uTex;\n"
        "varying vec2 vUv;\nvarying vec4 vCol;\n"
        "void main(){ gl_FragColor = texture2D(uTex, vUv) * vCol; }\n" :
        "precision mediump float;\nuniform sampler2D uTex;\n"
        "varying vec2 vUv;\nvarying vec4 vCol;\n"
        "void main(){ gl_FragColor = texture2D(uTex, vUv) * vCol; }\n";
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, v); glAttachShader(prog, f);
    glBindAttribLocation(prog, 0, "aPos");
    glBindAttribLocation(prog, 1, "aUv");
    glBindAttribLocation(prog, 2, "aCol");
    glLinkProgram(prog);
    GLint ok = 0; glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512]; glGetProgramInfoLog(prog, sizeof(log), NULL, log);
        std::fprintf(stderr, "[shim] program link failed: %s\n", log);
        return false;
    }
    gls().program = prog;
    gls().aPos = 0; gls().aUv = 1; gls().aCol = 2;
    gls().uTex = glGetUniformLocation(prog, "uTex");
    glGenBuffers(1, &gls().vbo);
    unsigned char white[4] = {255, 255, 255, 255};
    glGenTextures(1, &gls().whiteTex);
    glBindTexture(GL_TEXTURE_2D, gls().whiteTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    gls().ready = true;
    std::fprintf(stderr, "[shim] GLES renderer: %s / %s\n",
                 glGetString(GL_RENDERER), glGetString(GL_VERSION));
    return true;
}

GLenum blendFactor(BlendMode::Factor f) {
    switch (f) {
        case BlendMode::Zero: return GL_ZERO;
        case BlendMode::One: return GL_ONE;
        case BlendMode::SrcColor: return GL_SRC_COLOR;
        case BlendMode::OneMinusSrcColor: return GL_ONE_MINUS_SRC_COLOR;
        case BlendMode::DstColor: return GL_DST_COLOR;
        case BlendMode::OneMinusDstColor: return GL_ONE_MINUS_DST_COLOR;
        case BlendMode::SrcAlpha: return GL_SRC_ALPHA;
        case BlendMode::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
        case BlendMode::DstAlpha: return GL_DST_ALPHA;
        case BlendMode::OneMinusDstAlpha: return GL_ONE_MINUS_DST_ALPHA;
    }
    return GL_ONE;
}
GLenum blendEquation(BlendMode::Equation e) {
    switch (e) {
        case BlendMode::Subtract: return GL_FUNC_SUBTRACT;
        case BlendMode::ReverseSubtract: return GL_FUNC_REVERSE_SUBTRACT;
        default: return GL_FUNC_ADD;
    }
}

// Textures created before a GL context exists keep their pixels here and are
// uploaded when the window is created (the game loads after create(), but
// this keeps the shim safe for any order).
struct PendingTex { Texture* tex; std::vector<Uint8> rgba; unsigned w, h; };
std::vector<PendingTex>& pending() { static std::vector<PendingTex> v; return v; }
void dropPending(Texture* t) {
    for (std::size_t i = 0; i < pending().size(); i++)
        if (pending()[i].tex == t) { pending().erase(pending().begin() + i); return; }
}

struct BatchVert { float x, y, u, v, r, g, b, a; };
struct Batch {
    std::vector<BatchVert> verts;
    GLuint tex;
    BlendMode blend;
    GLenum mode;               // GL_TRIANGLES / GL_LINES / GL_POINTS
    int scissor[4];            // x,y,w,h in GL coords (bottom-left)
    int physW, physH;
    bool active;
    Batch() : tex(0), mode(GL_TRIANGLES), physW(640), physH(480), active(false) { scissor[0]=scissor[1]=scissor[2]=scissor[3]=0; }
};
Batch& batch() { static Batch b; return b; }

void flushBatch() {
    Batch& b = batch();
    if (!b.active || b.verts.empty()) { b.active = false; b.verts.clear(); return; }
    GLint savedVp[4]; glGetIntegerv(GL_VIEWPORT, savedVp);
    GLint savedProg = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &savedProg);
    glUseProgram(gls().program);
    __real_glViewport(0, 0, b.physW, b.physH);
    glEnable(GL_SCISSOR_TEST);
    glScissor(b.scissor[0], b.scissor[1], b.scissor[2], b.scissor[3]); // coords fisicas: sin wrap (v1.1)
    glEnable(GL_BLEND);
    glBlendFuncSeparate(blendFactor(b.blend.colorSrcFactor), blendFactor(b.blend.colorDstFactor),
                        blendFactor(b.blend.alphaSrcFactor), blendFactor(b.blend.alphaDstFactor));
    glBlendEquationSeparate(blendEquation(b.blend.colorEquation), blendEquation(b.blend.alphaEquation));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, b.tex ? b.tex : gls().whiteTex);
    glUniform1i(gls().uTex, 0);
    glBindBuffer(GL_ARRAY_BUFFER, gls().vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(b.verts.size() * sizeof(BatchVert)),
                 &b.verts[0], GL_STREAM_DRAW);
    glEnableVertexAttribArray(GLuint(gls().aPos));
    glEnableVertexAttribArray(GLuint(gls().aUv));
    glEnableVertexAttribArray(GLuint(gls().aCol));
    glVertexAttribPointer(GLuint(gls().aPos), 2, GL_FLOAT, GL_FALSE, sizeof(BatchVert), (void*)0);
    glVertexAttribPointer(GLuint(gls().aUv), 2, GL_FLOAT, GL_FALSE, sizeof(BatchVert), (void*)(2*sizeof(float)));
    glVertexAttribPointer(GLuint(gls().aCol), 4, GL_FLOAT, GL_FALSE, sizeof(BatchVert), (void*)(4*sizeof(float)));
    if (envFlag("WB_DEBUG_GL")) {
        static int dbg = 0;
        if (dbg++ % 600 == 0) {
            GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
            std::fprintf(stderr, "[shim] flush phys=%dx%d viewport=%d,%d %dx%d scissor=%d,%d %dx%d verts=%zu\n",
                         b.physW, b.physH, vp[0], vp[1], vp[2], vp[3],
                         b.scissor[0], b.scissor[1], b.scissor[2], b.scissor[3], b.verts.size());
        }
    }
    glDrawArrays(b.mode, 0, GLsizei(b.verts.size()));
    glDisableVertexAttribArray(GLuint(gls().aPos));
    glDisableVertexAttribArray(GLuint(gls().aUv));
    glDisableVertexAttribArray(GLuint(gls().aCol));
    glDisable(GL_SCISSOR_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(GLuint(savedProg));
    __real_glViewport(savedVp[0], savedVp[1], savedVp[2], savedVp[3]);
    b.verts.clear();
    b.active = false;
}

// Letterboxed destination rect (window pixels, top-left origin) for a view.
struct DstRect { float x, y, w, h; };
DstRect dstRectFor(const View& view, unsigned physW, unsigned physH) {
    FloatRect vp = view.getViewport();
    float vx = vp.left * physW, vy = vp.top * physH;
    float vw = vp.width * physW, vh = vp.height * physH;
    if (vp.left != 0 || vp.top != 0 || vp.width != 1 || vp.height != 1) {
        DstRect d; d.x = vx; d.y = vy; d.w = vw; d.h = vh; return d; // explicit viewport (M.A.R.S.)
    }
    float aspect = view.getSize().y != 0 ? view.getSize().x / view.getSize().y : 1.0f;
    if (aspect < 0) aspect = -aspect;
    float w = vw, h = vw / aspect;
    if (h > vh) { h = vh; w = vh * aspect; }
    DstRect d; d.x = vx + (vw - w) / 2; d.y = vy + (vh - h) / 2; d.w = w; d.h = h;
    return d;
}
Vector2f worldToWindowPx(const View& view, const DstRect& d, const Vector2f& p) {
    float dx = p.x - view.getCenter().x;
    float dy = p.y - view.getCenter().y;
    float rot = view.getRotation();
    if (rot != 0) {
        float rad = -rot * 3.14159265358979323846f / 180.0f;
        float c = std::cos(rad), s = std::sin(rad);
        float rx = dx * c - dy * s, ry = dx * s + dy * c;
        dx = rx; dy = ry;
    }
    float sx = view.getSize().x != 0 ? d.w / view.getSize().x : 1.0f;
    float sy = view.getSize().y != 0 ? d.h / view.getSize().y : 1.0f;
    return Vector2f(d.x + d.w / 2 + dx * sx, d.y + d.h / 2 + dy * sy);
}

} // anonymous namespace

namespace sf {

// ------------------------------------------------------------------ System
Clock::Clock() : m_startUs(nowUs()) {}
Time Clock::getElapsedTime() const { return microseconds(nowUs() - m_startUs); }
Time Clock::restart() { Time t = getElapsedTime(); m_startUs = nowUs(); return t; }
void sleep(Time duration) {
    Int64 us = duration.asMicroseconds();
    if (us <= 0) return;
    struct timespec ts;
    ts.tv_sec = time_t(us / 1000000);
    ts.tv_nsec = long((us % 1000000) * 1000);
    nanosleep(&ts, NULL);
}

std::vector<VideoMode> VideoMode::getFullscreenModes() {
    std::vector<VideoMode> modes;
    modes.push_back(getDesktopMode());
    if (modes[0].width != 640 || modes[0].height != 480) modes.push_back(VideoMode(640, 480, 32));
    return modes;
}
VideoMode VideoMode::getDesktopMode() {
    if (ensureSDL()) {
        SDL_DisplayMode dm;
        if (SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.w > 0)
            return VideoMode(unsigned(dm.w), unsigned(dm.h), 32);
    }
    return VideoMode(640, 480, 32);
}

bool Keyboard::isKeyPressed(Key key) {
    if (key < 0 || key >= KeyCount) return false;
    pumpEvents();
    return in().keys[key];
}
bool Mouse::isButtonPressed(Button button) {
    if (button < 0 || button >= ButtonCount) return false;
    pumpEvents();
    return in().mouseBtn[button];
}
Vector2i Mouse::getPosition() { pumpEvents(); return Vector2i(in().mouseX, in().mouseY); }
Vector2i Mouse::getPosition(const Window&) { return getPosition(); }
void Mouse::setPosition(const Vector2i& p) { in().mouseX = p.x; in().mouseY = p.y; }
void Mouse::setPosition(const Vector2i& p, const Window&) { setPosition(p); }

bool Joystick::isConnected(unsigned int joystick) {
    pumpEvents();
    return joystick < in().pads.size() && (in().pads[joystick].gc || in().pads[joystick].joy);
}
unsigned int Joystick::getButtonCount(unsigned int joystick) {
    pumpEvents();
    if (joystick >= in().pads.size()) return 0;
    if (in().pads[joystick].gc) return kVirtualButtons;
    if (in().pads[joystick].joy) return unsigned(SDL_JoystickNumButtons(in().pads[joystick].joy));
    return 0;
}
bool Joystick::hasAxis(unsigned int joystick, Axis axis) {
    pumpEvents();
    if (joystick >= in().pads.size()) return false;
    if (in().pads[joystick].gc) return true;
    if (in().pads[joystick].joy) {
        if (axis == PovX || axis == PovY) return SDL_JoystickNumHats(in().pads[joystick].joy) > 0;
        return int(axis) < SDL_JoystickNumAxes(in().pads[joystick].joy);
    }
    return false;
}
bool Joystick::isButtonPressed(unsigned int joystick, unsigned int button) {
    pumpEvents();
    if (joystick >= in().pads.size()) return false;
    return padButton(in().pads[joystick], button);
}
float Joystick::getAxisPosition(unsigned int joystick, Axis axis) {
    pumpEvents();
    if (joystick >= in().pads.size()) return 0.0f;
    return padAxis(in().pads[joystick], axis);
}

// ------------------------------------------------------------------ Image
void Image::create(unsigned int w, unsigned int h, const Color& color) {
    m_w = w; m_h = h;
    m_pixels.assign(std::size_t(w) * h * 4, 0);
    for (std::size_t i = 0; i + 3 < m_pixels.size(); i += 4) {
        m_pixels[i] = color.r; m_pixels[i+1] = color.g;
        m_pixels[i+2] = color.b; m_pixels[i+3] = color.a;
    }
}
void Image::create(unsigned int w, unsigned int h, const Uint8* pixels) {
    m_w = w; m_h = h;
    m_pixels.assign(pixels, pixels + std::size_t(w) * h * 4);
}
bool Image::loadFromFile(const std::string& filename) {
    SDL_Surface* surf = IMG_Load(filename.c_str());
    if (!surf) {
        std::fprintf(stderr, "[shim] Image load failed %s: %s\n", filename.c_str(), IMG_GetError());
        return false;
    }
    SDL_Surface* rgba = SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(surf);
    if (!rgba) return false;
    m_w = unsigned(rgba->w); m_h = unsigned(rgba->h);
    m_pixels.resize(std::size_t(m_w) * m_h * 4);
    for (unsigned y = 0; y < m_h; y++)
        std::memcpy(&m_pixels[std::size_t(y) * m_w * 4],
                    static_cast<const Uint8*>(rgba->pixels) + std::size_t(y) * rgba->pitch,
                    std::size_t(m_w) * 4);
    SDL_FreeSurface(rgba);
    return true;
}
bool Image::saveToFile(const std::string& filename) const {
    if (!m_w || !m_h) return false;
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormatFrom(
        const_cast<Uint8*>(&m_pixels[0]), int(m_w), int(m_h), 32,
        int(m_w) * 4, SDL_PIXELFORMAT_RGBA32);
    if (!surf) return false;
    int rc = IMG_SavePNG(surf, filename.c_str());
    SDL_FreeSurface(surf);
    return rc == 0;
}
void Image::setPixel(unsigned int x, unsigned int y, const Color& c) {
    if (x >= m_w || y >= m_h) return;
    std::size_t i = (std::size_t(y) * m_w + x) * 4;
    m_pixels[i] = c.r; m_pixels[i+1] = c.g; m_pixels[i+2] = c.b; m_pixels[i+3] = c.a;
}
Color Image::getPixel(unsigned int x, unsigned int y) const {
    if (x >= m_w || y >= m_h) return Color();
    std::size_t i = (std::size_t(y) * m_w + x) * 4;
    return Color(m_pixels[i], m_pixels[i+1], m_pixels[i+2], m_pixels[i+3]);
}
void Image::copy(const Image& src, unsigned int destX, unsigned int destY,
                 const IntRect& srcRect, bool applyAlpha) {
    IntRect r = srcRect;
    if (r.width == 0 && r.height == 0) r = IntRect(0, 0, int(src.m_w), int(src.m_h));
    for (int y = 0; y < r.height; y++) {
        for (int x = 0; x < r.width; x++) {
            int sx = r.left + x, sy = r.top + y;
            unsigned dx = destX + unsigned(x), dy = destY + unsigned(y);
            if (sx < 0 || sy < 0 || sx >= int(src.m_w) || sy >= int(src.m_h)) continue;
            if (dx >= m_w || dy >= m_h) continue;
            Color c = src.getPixel(unsigned(sx), unsigned(sy));
            if (applyAlpha && c.a < 255) {
                Color d = getPixel(dx, dy);
                float a = c.a / 255.0f;
                c = Color(Uint8(c.r * a + d.r * (1 - a)), Uint8(c.g * a + d.g * (1 - a)),
                          Uint8(c.b * a + d.b * (1 - a)), Uint8(c.a + d.a * (1 - a)));
            }
            setPixel(dx, dy, c);
        }
    }
}
void Image::flipHorizontally() {
    for (unsigned y = 0; y < m_h; y++)
        for (unsigned x = 0; x < m_w / 2; x++) {
            Color a = getPixel(x, y), b = getPixel(m_w - 1 - x, y);
            setPixel(x, y, b); setPixel(m_w - 1 - x, y, a);
        }
}
void Image::flipVertically() {
    std::vector<Uint8> row(std::size_t(m_w) * 4);
    for (unsigned y = 0; y < m_h / 2; y++) {
        Uint8* a = &m_pixels[std::size_t(y) * m_w * 4];
        Uint8* b = &m_pixels[std::size_t(m_h - 1 - y) * m_w * 4];
        std::memcpy(&row[0], a, row.size());
        std::memcpy(a, b, row.size());
        std::memcpy(b, &row[0], row.size());
    }
}

// ------------------------------------------------------------------ Texture
Texture::Texture() : m_gl(0), m_w(0), m_h(0), m_smooth(false), m_repeated(false) {}
Texture::Texture(const Texture& o) : m_gl(0), m_w(0), m_h(0), m_smooth(o.m_smooth), m_repeated(o.m_repeated) {
    if (o.m_gl && gls().ready) {
        Image img = o.copyToImage();
        if (img.getSize().x) loadFromImage(img);
    }
}
Texture& Texture::operator=(const Texture& o) {
    if (this != &o) {
        if (m_gl && gls().ready) glDeleteTextures(1, &m_gl);
        m_gl = 0; m_w = m_h = 0; m_smooth = o.m_smooth; m_repeated = o.m_repeated;
        dropPending(this);
        if (o.m_gl && gls().ready) {
            Image img = o.copyToImage();
            if (img.getSize().x) loadFromImage(img);
        }
    }
    return *this;
}
Texture::~Texture() {
    dropPending(this);
    if (m_gl && gls().ready) glDeleteTextures(1, &m_gl);
}
void Texture::adoptGL(unsigned int gl, unsigned int w, unsigned int h) {
    if (m_gl && gls().ready) glDeleteTextures(1, &m_gl);
    dropPending(this);
    m_gl = gl; m_w = w; m_h = h;
}
void Texture::releaseGL() { m_gl = 0; }
void Texture::upload(const Uint8* rgba, unsigned int w, unsigned int h) {
    m_w = w; m_h = h;
    if (!gls().ready) {
        dropPending(this);
        PendingTex p; p.tex = this; p.w = w; p.h = h;
        p.rgba.assign(rgba, rgba + std::size_t(w) * h * 4);
        pending().push_back(p);
        return;
    }
    if (!m_gl) glGenTextures(1, &m_gl);
    glBindTexture(GL_TEXTURE_2D, m_gl);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, m_repeated ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, m_repeated ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GLsizei(w), GLsizei(h), 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}
bool Texture::create(unsigned int w, unsigned int h) {
    std::vector<Uint8> px(std::size_t(w) * h * 4, 0);
    upload(px.empty() ? NULL : &px[0], w, h);
    return true;
}
bool Texture::loadFromImage(const Image& image, const IntRect& area) {
    if (!image.getSize().x) return false;
    if (area.width == 0 && area.height == 0) {
        upload(image.getPixelsPtr(), image.getSize().x, image.getSize().y);
        return true;
    }
    Image sub;
    sub.create(unsigned(std::abs(area.width)), unsigned(std::abs(area.height)));
    sub.copy(image, 0, 0, area);
    upload(sub.getPixelsPtr(), sub.getSize().x, sub.getSize().y);
    return true;
}
bool Texture::loadFromFile(const std::string& filename, const IntRect& area) {
    Image img;
    if (!img.loadFromFile(filename)) return false;
    return loadFromImage(img, area);
}
void Texture::update(const Image& image) { loadFromImage(image); }
void Texture::update(const Uint8* pixels) { if (m_w && m_h) upload(pixels, m_w, m_h); }
void Texture::update(const Uint8* pixels, unsigned int w, unsigned int h, unsigned int x, unsigned int y) {
    if (!gls().ready || !m_gl) return;
    glBindTexture(GL_TEXTURE_2D, m_gl);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, GLint(x), GLint(y), GLsizei(w), GLsizei(h),
                    GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}
Image Texture::copyToImage() const {
    Image img;
    if (!m_gl || !gls().ready || !m_w) return img;
    // GLES2 has no glGetTexImage: render to FBO and read back.
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_gl, 0);
    std::vector<Uint8> px(std::size_t(m_w) * m_h * 4);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
        glReadPixels(0, 0, GLsizei(m_w), GLsizei(m_h), GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    img.create(m_w, m_h, &px[0]);
    img.flipVertically();
    return img;
}
void Texture::setSmooth(bool smooth) {
    m_smooth = smooth;
    if (m_gl && gls().ready) {
        glBindTexture(GL_TEXTURE_2D, m_gl);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    }
}
void Texture::setRepeated(bool repeated) {
    m_repeated = repeated;
    if (m_gl && gls().ready) {
        glBindTexture(GL_TEXTURE_2D, m_gl);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeated ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeated ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    }
}

// ------------------------------------------------------------------ View
Transform View::getTransform() const {
    // world -> normalized [-1,1] (aspect handled by renderer viewport)
    float sx = m_size.x != 0 ? 2.0f / m_size.x : 1.0f;
    float sy = m_size.y != 0 ? -2.0f / m_size.y : 1.0f;
    float rad = -m_rot * 3.14159265358979323846f / 180.0f;
    float c = std::cos(rad), s = std::sin(rad);
    Transform t(c * sx, -s * sx, 0, s * sy, c * sy, 0);
    Vector2f o = t.transformPoint(m_center);
    return Transform(t.getMatrix()[0], t.getMatrix()[1], -o.x,
                     t.getMatrix()[3], t.getMatrix()[4], -o.y);
}

// ------------------------------------------------------------------ Font/Text
struct Font::Cache { std::map<unsigned int, TTF_Font*> bySize; };
Font::Font() : m_cache(new Cache()) {}
Font::~Font() {
    for (std::map<unsigned int, TTF_Font*>::iterator it = m_cache->bySize.begin();
         it != m_cache->bySize.end(); ++it)
        TTF_CloseFont(it->second);
    delete m_cache;
}
Font::Font(const Font& o) : m_path(o.m_path), m_cache(new Cache()) {}
Font& Font::operator=(const Font& o) {
    if (this != &o) m_path = o.m_path;
    return *this;
}
bool Font::loadFromFile(const std::string& filename) {
    if (TTF_WasInit() == 0 && TTF_Init() != 0) {
        std::fprintf(stderr, "[shim] TTF_Init failed: %s\n", TTF_GetError());
        return false;
    }
    TTF_Font* probe = TTF_OpenFont(filename.c_str(), 16);
    if (!probe) {
        std::fprintf(stderr, "[shim] Font load failed %s: %s\n", filename.c_str(), TTF_GetError());
        return false;
    }
    TTF_CloseFont(probe);
    m_path = filename;
    return true;
}
void* Font::ttfFont(unsigned int size) const {
    std::map<unsigned int, TTF_Font*>::iterator it = m_cache->bySize.find(size);
    if (it != m_cache->bySize.end()) return it->second;
    TTF_Font* f = TTF_OpenFont(m_path.c_str(), int(size));
    if (f) m_cache->bySize[size] = f;
    return f;
}

namespace {
// Global rendered-text cache: the game reuses one sf::Text for every string,
// so caching per-Text would re-upload a texture on every write() call.
struct TextCacheEntry { Texture tex; float w, h; };
std::map<std::string, TextCacheEntry*>& textCache() {
    static std::map<std::string, TextCacheEntry*> c;
    return c;
}
const std::size_t kTextCacheMax = 512;
} // namespace

void Text::ensureRendered() const {
    if (!m_dirty) return;
    m_dirty = false;
    m_w = 0; m_h = float(m_size); m_bearingY = 0;
    if (!m_font || m_string.isEmpty()) return;
    TTF_Font* font = static_cast<TTF_Font*>(m_font->ttfFont(m_size));
    if (!font) return;
    int style = TTF_STYLE_NORMAL;
    if (m_style & Bold) style |= TTF_STYLE_BOLD;
    if (m_style & Italic) style |= TTF_STYLE_ITALIC;
    if (m_style & Underlined) style |= TTF_STYLE_UNDERLINE;
    if (m_style & StrikeThrough) style |= TTF_STYLE_STRIKETHROUGH;
    TTF_SetFontStyle(font, style);
    // multiline: SFML splits on '\n'; measure each line
    std::vector<std::string> lines;
    {
        std::string cur;
        for (std::size_t i = 0; i < m_string.utf8().size(); i++) {
            char c = m_string.utf8()[i];
            if (c == '\n') { lines.push_back(cur); cur.clear(); }
            else if (c != '\r') cur.push_back(c);
        }
        lines.push_back(cur);
    }
    int tw = 0, th = 0;
    for (std::size_t i = 0; i < lines.size(); i++) {
        int lw = 0, lh = 0;
        if (!lines[i].empty() && TTF_SizeUTF8(font, lines[i].c_str(), &lw, &lh) != 0) return;
        tw = std::max(tw, lw);
        th = std::max(th, lh);
    }
    int lineH = th;
    th = lineH * int(lines.size());
    m_w = float(tw); m_h = float(th);
    // SFML's origin sits near the top of the glyph box; SDL_ttf surfaces
    // include ascent padding. Shift up a little so baselines roughly match.
    m_bearingY = float(m_size) * 0.18f;
    std::string key = m_font->path() + "|" + m_string.utf8() + "|" +
                      std::to_string(m_size) + "|" + std::to_string(m_style);
    if (textCache().find(key) != textCache().end()) return;
    SDL_Color white = {255, 255, 255, 255};
    SDL_Surface* rgba = SDL_CreateRGBSurfaceWithFormat(0, tw, th, 32, SDL_PIXELFORMAT_RGBA32);
    if (!rgba) return;
    SDL_SetSurfaceBlendMode(rgba, SDL_BLENDMODE_NONE);
    for (std::size_t i = 0; i < lines.size(); i++) {
        if (lines[i].empty()) continue;
        SDL_Surface* surf = TTF_RenderUTF8_Blended(font, lines[i].c_str(), white);
        if (!surf) continue;
        SDL_Rect dst; dst.x = 0; dst.y = int(i) * lineH; dst.w = surf->w; dst.h = surf->h;
        SDL_SetSurfaceBlendMode(surf, SDL_BLENDMODE_NONE);
        SDL_BlitSurface(surf, NULL, rgba, &dst);
        SDL_FreeSurface(surf);
    }
    if (textCache().size() >= kTextCacheMax) {
        // crude eviction: drop everything (strings re-render on demand)
        for (std::map<std::string, TextCacheEntry*>::iterator it = textCache().begin();
             it != textCache().end(); ++it) delete it->second;
        textCache().clear();
    }
    TextCacheEntry* entry = new TextCacheEntry();
    entry->w = float(rgba->w); entry->h = float(rgba->h);
    std::vector<Uint8> px(std::size_t(rgba->w) * rgba->h * 4);
    for (int y = 0; y < rgba->h; y++)
        std::memcpy(&px[std::size_t(y) * rgba->w * 4],
                    static_cast<const Uint8*>(rgba->pixels) + std::size_t(y) * rgba->pitch,
                    std::size_t(rgba->w) * 4);
    entry->tex.setSmooth(true);
    entry->tex.upload(&px[0], unsigned(rgba->w), unsigned(rgba->h));
    SDL_FreeSurface(rgba);
    textCache()[key] = entry;
}
FloatRect Text::getLocalBounds() const {
    ensureRendered();
    return FloatRect(0, 0, m_w, m_h);
}
void Text::draw(RenderTarget& target, RenderStates states) const {
    ensureRendered();
    if (!m_font || m_string.isEmpty() || m_w <= 0) return;
    std::string key = m_font->path() + "|" + m_string.utf8() + "|" +
                      std::to_string(m_size) + "|" + std::to_string(m_style);
    std::map<std::string, TextCacheEntry*>::iterator it = textCache().find(key);
    if (it == textCache().end()) return;
    TextCacheEntry* e = it->second;
    states.transform = states.transform * getTransform();
    states.texture = &e->tex;
    float y0 = -m_bearingY;
    Vertex quad[4] = {
        Vertex(Vector2f(0, y0), m_color, Vector2f(0, 0)),
        Vertex(Vector2f(e->w, y0), m_color, Vector2f(e->w, 0)),
        Vertex(Vector2f(e->w, y0 + e->h), m_color, Vector2f(e->w, e->h)),
        Vertex(Vector2f(0, y0 + e->h), m_color, Vector2f(0, e->h))
    };
    target.drawVertices(quad, 4, Quads, states);
}

// ------------------------------------------------------------------ Drawables
void Sprite::setTexture(const Texture& texture, bool resetRect) {
    m_texture = &texture;
    if (resetRect || (m_rect.width == 0 && m_rect.height == 0))
        m_rect = IntRect(0, 0, int(texture.getSize().x), int(texture.getSize().y));
}
void Sprite::draw(RenderTarget& target, RenderStates states) const {
    if (!m_texture) return;
    states.transform = states.transform * getTransform();
    states.texture = m_texture;
    float w = float(std::abs(m_rect.width)), h = float(std::abs(m_rect.height));
    float u0 = float(m_rect.left), v0 = float(m_rect.top);
    float u1 = float(m_rect.left + m_rect.width), v1 = float(m_rect.top + m_rect.height);
    Vertex quad[4] = {
        Vertex(Vector2f(0, 0), m_color, Vector2f(u0, v0)),
        Vertex(Vector2f(w, 0), m_color, Vector2f(u1, v0)),
        Vertex(Vector2f(w, h), m_color, Vector2f(u1, v1)),
        Vertex(Vector2f(0, h), m_color, Vector2f(u0, v1))
    };
    target.drawVertices(quad, 4, Quads, states);
}
void Shape::setTexture(const Texture* texture, bool resetRect) {
    m_texture = texture;
    if (texture && (resetRect || (m_texRect.width == 0 && m_texRect.height == 0)))
        m_texRect = IntRect(0, 0, int(texture->getSize().x), int(texture->getSize().y));
}
void Shape::draw(RenderTarget& target, RenderStates states) const {
    states.transform = states.transform * getTransform();
    if (m_texture) states.texture = m_texture;
    std::size_t n = getPointCount();
    if (n < 3) return;
    FloatRect bounds = getLocalBounds();
    std::vector<Vertex> fan;
    fan.reserve(n);
    for (std::size_t i = 0; i < n; i++) {
        Vector2f p = getPoint(i);
        Vector2f uv(0, 0);
        if (m_texture && bounds.width > 0 && bounds.height > 0) {
            uv.x = m_texRect.left + (p.x - bounds.left) / bounds.width * m_texRect.width;
            uv.y = m_texRect.top + (p.y - bounds.top) / bounds.height * m_texRect.height;
        }
        fan.push_back(Vertex(p, m_fill, uv));
    }
    target.drawVertices(&fan[0], n, TriangleFan, states);
    if (m_outlineThickness != 0) {
        // Outline as a line loop slightly expanded from the centroid.
        // (SFML expands along normals; for rectangles this matches well
        // enough at these sizes. Thickness is approximated by drawing the
        // loop twice offset by half thickness.)
        Vector2f c(bounds.left + bounds.width/2, bounds.top + bounds.height/2);
        std::vector<Vertex> loop;
        for (int pass = 0; pass < 2; pass++) {
            float off = m_outlineThickness * (pass == 0 ? 0.5f : 1.0f);
            for (std::size_t i = 0; i <= n; i++) {
                Vector2f p = getPoint(i % n);
                Vector2f d(p.x - c.x, p.y - c.y);
                float len = std::sqrt(d.x*d.x + d.y*d.y);
                if (len > 0) { p.x += d.x / len * off; p.y += d.y / len * off; }
                loop.push_back(Vertex(p, m_outline));
                if (i > 0 && i < n) loop.push_back(loop.back());
            }
        }
        RenderStates os = states; os.texture = NULL;
        target.drawVertices(&loop[0], loop.size(), Lines, os);
    }
}
void VertexArray::draw(RenderTarget& target, RenderStates states) const {
    if (!m_verts.empty())
        target.drawVertices(&m_verts[0], m_verts.size(), m_type, states);
}

// ------------------------------------------------------------------ RenderTarget
void RenderTarget::clear(const Color& color) {
    flushBatch();
    onClear(color);
}
void RenderTarget::draw(const Drawable& drawable, const RenderStates& states) {
    drawable.draw(*this, states);
}
void RenderTarget::draw(const Vertex* vertices, std::size_t count, PrimitiveType type,
                        const RenderStates& states) {
    drawVertices(vertices, count, type, states);
}
void RenderTarget::drawVertices(const Vertex* v, std::size_t n, PrimitiveType type,
                                const RenderStates& states) {
    if (!v || n == 0) return;
    onDraw(v, n, type, states);
}
IntRect RenderTarget::getViewport(const View& view) const {
    Vector2u phys = physicalSize();
    DstRect d = dstRectFor(view, phys.x, phys.y);
    return IntRect(int(d.x), int(d.y), int(d.w), int(d.h));
}
Vector2f RenderTarget::mapPixelToCoords(const Vector2i& point, const View& view) const {
    Vector2u phys = physicalSize();
    DstRect d = dstRectFor(view, phys.x, phys.y);
    float nx = (point.x - (d.x + d.w/2)) / (d.w/2);   // -1..1
    float ny = (point.y - (d.y + d.h/2)) / (d.h/2);
    float dx = nx * view.getSize().x / 2;
    float dy = ny * view.getSize().y / 2;
    float rot = view.getRotation();
    if (rot != 0) {
        float rad = rot * 3.14159265358979323846f / 180.0f;
        float c = std::cos(rad), s = std::sin(rad);
        float rx = dx * c - dy * s, ry = dx * s + dy * c;
        dx = rx; dy = ry;
    }
    return Vector2f(view.getCenter().x + dx, view.getCenter().y + dy);
}
Vector2i RenderTarget::mapCoordsToPixel(const Vector2f& point, const View& view) const {
    Vector2u phys = physicalSize();
    DstRect d = dstRectFor(view, phys.x, phys.y);
    Vector2f px = worldToWindowPx(view, d, point);
    return Vector2i(int(px.x), int(px.y));
}

// ------------------------------------------------------------------ RenderWindow
struct RenderWindow::Impl {
    SDL_Window* win;
    SDL_GLContext ctx;
    bool open;
    unsigned physW, physH;
    unsigned reqW, reqH;
    unsigned framerateLimit;
    Int64 lastDisplayUs;
    Int64 startUs;
    std::vector<int> shotMs;
    std::string shotPath;
    int exitMs;
    Impl() : win(NULL), ctx(NULL), open(false), physW(640), physH(480),
             reqW(970), reqH(720), framerateLimit(0), lastDisplayUs(0),
             startUs(nowUs()), exitMs(0) {}
};

RenderWindow::RenderWindow() : m_impl(new Impl()) {}
RenderWindow::RenderWindow(VideoMode mode, const std::string& title, Uint32 style)
    : m_impl(new Impl()) { create(mode, title, style); }
RenderWindow::~RenderWindow() { close(); delete m_impl; }

void RenderWindow::create(VideoMode mode, const std::string& title, Uint32 style) {
    if (!ensureSDL()) return;
    close();
    m_impl->reqW = mode.width ? mode.width : 970;
    m_impl->reqH = mode.height ? mode.height : 720;
    initViews(m_impl->reqW, m_impl->reqH);

    bool windowed = envFlag("WB_WINDOWED");
    int physW = envInt("WB_WIDTH", windowed ? int(m_impl->reqW) : 640);
    int physH = envInt("WB_HEIGHT", windowed ? int(m_impl->reqH) : 480);
    if (!windowed && !std::getenv("WB_WIDTH") && !envFlag("WB_FULLSCREEN_MODE")) {
        // FULLSCREEN_DESKTOP uses the current display mode (640x480 on the
        // RG panel); asking SDL for a different size makes some drivers
        // report one size while the GL drawable stays at the requested one.
        SDL_DisplayMode dm;
        if (SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.w > 0 && dm.h > 0) {
            physW = dm.w; physH = dm.h;
        }
    }
    (void)style; // port always fullscreen unless WB_WINDOWED (host testing)

    if (envFlag("MARS_GL_DESKTOP")) { // host Mesa test of raw fixed-pipeline GL
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    } else {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    }
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);

    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN;
    // FULLSCREEN_DESKTOP: the CFW is already at the panel's native mode;
    // an exclusive mode switch only causes trouble (fbdev/kmsdrm/Xvfb).
    if (!windowed) flags |= envFlag("WB_FULLSCREEN_MODE") ? SDL_WINDOW_FULLSCREEN
                                                          : SDL_WINDOW_FULLSCREEN_DESKTOP;
    else flags |= SDL_WINDOW_RESIZABLE;
    m_impl->win = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED,
                                   SDL_WINDOWPOS_CENTERED, physW, physH, flags);
    if (!m_impl->win && !windowed) {
        std::fprintf(stderr, "[shim] fullscreen window failed (%s), retrying desktop-fullscreen\n", SDL_GetError());
        flags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN;
        m_impl->win = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, physW, physH, flags);
    }
    if (!m_impl->win) {
        std::fprintf(stderr, "[shim] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return;
    }
    m_impl->ctx = SDL_GL_CreateContext(m_impl->win);
    if (!m_impl->ctx) {
        std::fprintf(stderr, "[shim] SDL_GL_CreateContext (ES2) failed: %s; retrying default profile\n", SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        m_impl->ctx = SDL_GL_CreateContext(m_impl->win);
    }
    if (!m_impl->ctx) {
        std::fprintf(stderr, "[shim] no GL context: %s\n", SDL_GetError());
        return;
    }
    SDL_GL_MakeCurrent(m_impl->win, m_impl->ctx);
    int dw = physW, dh = physH;
    SDL_GL_GetDrawableSize(m_impl->win, &dw, &dh);
    if (dw > 0 && dh > 0) { physW = dw; physH = dh; }
    m_impl->physW = unsigned(physW);
    m_impl->physH = unsigned(physH);
    g_reqW = m_impl->reqW; g_reqH = m_impl->reqH; g_physW = m_impl->physW; g_physH = m_impl->physH;
    m_impl->open = true;
    in().focus = true;
    SDL_ShowCursor(windowed ? SDL_ENABLE : SDL_DISABLE);
    SDL_StartTextInput();
    if (!initGL()) { m_impl->open = false; return; }
    // upload textures that were loaded before the context existed
    std::vector<PendingTex> pend = pending();
    pending().clear();
    for (std::size_t i = 0; i < pend.size(); i++)
        if (!pend[i].rgba.empty())
            pend[i].tex->upload(&pend[i].rgba[0], pend[i].w, pend[i].h);
    std::fprintf(stderr, "[shim] window %ux%u (logical %ux%u) driver=%s\n",
                 m_impl->physW, m_impl->physH, m_impl->reqW, m_impl->reqH,
                 SDL_GetCurrentVideoDriver());
    // test hooks
    m_impl->shotMs.clear();
    if (const char* p = std::getenv("WB_SCREENSHOT")) m_impl->shotPath = p;
    if (const char* s = std::getenv("WB_SCREENSHOT_MS")) {
        std::string str(s); std::size_t pos = 0;
        while (pos < str.size()) {
            std::size_t comma = str.find(',', pos);
            m_impl->shotMs.push_back(std::atoi(str.substr(pos, comma - pos).c_str()));
            if (comma == std::string::npos) break;
            pos = comma + 1;
        }
    }
    m_impl->exitMs = envInt("WB_EXIT_MS", 0);
    m_impl->startUs = nowUs();
}

bool RenderWindow::isOpen() const { return m_impl->open; }
void RenderWindow::close() {
    if (m_impl->ctx) {
        flushBatch();
        SDL_GL_DeleteContext(m_impl->ctx);
        m_impl->ctx = NULL;
        gls().ready = false;
    }
    if (m_impl->win) { SDL_DestroyWindow(m_impl->win); m_impl->win = NULL; }
    m_impl->open = false;
}
bool RenderWindow::pollEvent(Event& event) {
    pumpEvents();
    if (in().queue.empty()) return false;
    event = in().queue.front();
    in().queue.pop_front();
    return true;
}
bool RenderWindow::waitEvent(Event& event) {
    while (!pollEvent(event)) {
        if (!m_impl->open) return false;
        SDL_Delay(5);
    }
    return true;
}
Vector2u RenderWindow::getSize() const { return Vector2u(m_impl->reqW, m_impl->reqH); } // logical (M.A.R.S. UI layout)
Vector2u RenderWindow::physicalSize() const { return Vector2u(m_impl->physW, m_impl->physH); }
bool RenderWindow::hasFocus() const { pumpEvents(); return in().focus; }
void RenderWindow::setFramerateLimit(unsigned int limit) { m_impl->framerateLimit = limit; }
void RenderWindow::setVerticalSyncEnabled(bool enabled) {
    if (m_impl->ctx) SDL_GL_SetSwapInterval(enabled ? 1 : 0);
}
void RenderWindow::setMouseCursorVisible(bool visible) { SDL_ShowCursor(visible ? SDL_ENABLE : SDL_DISABLE); }
void RenderWindow::setKeyRepeatEnabled(bool) {} // repeat events are filtered in pumpEvents
void RenderWindow::setTitle(const std::string& title) {
    if (m_impl->win) SDL_SetWindowTitle(m_impl->win, title.c_str());
}
void RenderWindow::setPosition(const Vector2i& p) {
    if (m_impl->win) SDL_SetWindowPosition(m_impl->win, p.x, p.y);
}
Vector2i RenderWindow::getPosition() const {
    int x = 0, y = 0;
    if (m_impl->win) SDL_GetWindowPosition(m_impl->win, &x, &y);
    return Vector2i(x, y);
}
void RenderWindow::setActive(bool active) {
    if (active && m_impl->win && m_impl->ctx) SDL_GL_MakeCurrent(m_impl->win, m_impl->ctx);
}
void RenderWindow::onClear(const Color& color) {
    if (!gls().ready) return;
    // SDL may finish a fullscreen mode switch (or a resize) after create();
    // keep the physical size in sync with the real drawable.
    if (m_impl->win) {
        int dw = 0, dh = 0;
        SDL_GL_GetDrawableSize(m_impl->win, &dw, &dh);
        if (dw > 0 && dh > 0 && (unsigned(dw) != m_impl->physW || unsigned(dh) != m_impl->physH)) {
            m_impl->physW = unsigned(dw);
            m_impl->physH = unsigned(dh);
            std::fprintf(stderr, "[shim] drawable now %ux%u\n", m_impl->physW, m_impl->physH);
        }
    }
    __real_glViewport(0, 0, GLsizei(m_impl->physW), GLsizei(m_impl->physH));
    if (envFlag("WB_DEBUG_GL")) {
        static int dbg2 = 0;
        if (dbg2++ % 120 == 0 && m_impl->win) {
            int ww=0, wh=0, dw=0, dh=0;
            SDL_GetWindowSize(m_impl->win, &ww, &wh);
            SDL_GL_GetDrawableSize(m_impl->win, &dw, &dh);
            std::fprintf(stderr, "[shim] win=%dx%d drawable=%dx%d phys=%ux%u\n", ww, wh, dw, dh, m_impl->physW, m_impl->physH);
        }
    }
    glDisable(GL_SCISSOR_TEST);
    glClearColor(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}
void RenderWindow::onDraw(const Vertex* v, std::size_t n, PrimitiveType type,
                          const RenderStates& states) {
    if (!gls().ready || !m_impl->open) return;
    DstRect d = dstRectFor(m_view, m_impl->physW, m_impl->physH);
    GLuint texId = states.texture ? states.texture->glId() : 0;
    float texW = states.texture ? float(states.texture->getSize().x) : 1.0f;
    float texH = states.texture ? float(states.texture->getSize().y) : 1.0f;
    if (texW <= 0) texW = 1;
    if (texH <= 0) texH = 1;
    GLenum mode = (type == Lines || type == LineStrip) ? GL_LINES
                : (type == Points) ? GL_POINTS : GL_TRIANGLES;
    int scissor[4] = { int(d.x), int(m_impl->physH - (d.y + d.h)), int(d.w + 0.5f), int(d.h + 0.5f) };
    Batch& b = batch();
    if (b.active && (b.tex != texId || b.mode != mode || b.blend != states.blendMode ||
                     std::memcmp(b.scissor, scissor, sizeof(scissor)) != 0))
        flushBatch();
    if (!b.active) {
        b.active = true; b.tex = texId; b.mode = mode; b.blend = states.blendMode;
        b.physW = int(m_impl->physW); b.physH = int(m_impl->physH);
        std::memcpy(b.scissor, scissor, sizeof(scissor));
    }
    // expand primitive into triangles/lines, transform to NDC on CPU
    std::vector<unsigned int> idx;
    switch (type) {
        case Quads:
            for (std::size_t i = 0; i + 3 < n; i += 4) {
                idx.push_back(unsigned(i)); idx.push_back(unsigned(i+1)); idx.push_back(unsigned(i+2));
                idx.push_back(unsigned(i)); idx.push_back(unsigned(i+2)); idx.push_back(unsigned(i+3));
            }
            break;
        case Triangles: case Lines: case Points:
            for (std::size_t i = 0; i < n; i++) idx.push_back(unsigned(i));
            break;
        case TriangleStrip:
            for (std::size_t i = 0; i + 2 < n; i++) {
                if (i % 2 == 0) { idx.push_back(unsigned(i)); idx.push_back(unsigned(i+1)); idx.push_back(unsigned(i+2)); }
                else { idx.push_back(unsigned(i+1)); idx.push_back(unsigned(i)); idx.push_back(unsigned(i+2)); }
            }
            break;
        case TriangleFan:
            for (std::size_t i = 1; i + 1 < n; i++) {
                idx.push_back(0); idx.push_back(unsigned(i)); idx.push_back(unsigned(i+1));
            }
            break;
        case LineStrip:
            for (std::size_t i = 0; i + 1 < n; i++) {
                idx.push_back(unsigned(i)); idx.push_back(unsigned(i+1));
            }
            break;
    }
    for (std::size_t i = 0; i < idx.size(); i++) {
        const Vertex& vert = v[idx[i]];
        Vector2f world = states.transform.transformPoint(vert.position);
        Vector2f px = worldToWindowPx(m_view, d, world);
        BatchVert bv;
        bv.x = px.x / m_impl->physW * 2.0f - 1.0f;
        bv.y = 1.0f - px.y / m_impl->physH * 2.0f;
        bv.u = vert.texCoords.x / texW;
        bv.v = vert.texCoords.y / texH;
        bv.r = vert.color.r / 255.0f; bv.g = vert.color.g / 255.0f;
        bv.b = vert.color.b / 255.0f; bv.a = vert.color.a / 255.0f;
        b.verts.push_back(bv);
    }
    if (b.verts.size() > 60000) flushBatch();
}
Image RenderWindow::capture() {
    Image img;
    if (!gls().ready) return img;
    flushBatch();
    std::vector<Uint8> px(std::size_t(m_impl->physW) * m_impl->physH * 4);
    glReadPixels(0, 0, GLsizei(m_impl->physW), GLsizei(m_impl->physH),
                 GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    for (std::size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    img.create(m_impl->physW, m_impl->physH, &px[0]);
    img.flipVertically();
    return img;
}
void RenderWindow::display() {
    if (!m_impl->win) return;
    flushBatch();
    Int64 elapsedMs = (nowUs() - m_impl->startUs) / 1000;
    for (std::size_t i = 0; i < m_impl->shotMs.size(); i++) {
        if (m_impl->shotMs[i] >= 0 && elapsedMs >= m_impl->shotMs[i]) {
            int at = m_impl->shotMs[i];
            m_impl->shotMs[i] = -1;
            if (!m_impl->shotPath.empty()) {
                std::string path = m_impl->shotPath;
                std::size_t ph = path.find("{ms}");
                if (ph != std::string::npos) path.replace(ph, 4, std::to_string(at));
                {
                    DstRect d = dstRectFor(m_view, m_impl->physW, m_impl->physH);
                    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
                    std::fprintf(stderr, "[shim] shot phys=%ux%u view center=%.0f,%.0f size=%.0fx%.0f vp=%.2f,%.2f %.2fx%.2f dst=%.0f,%.0f %.0fx%.0f glvp=%d,%d %dx%d\n",
                        m_impl->physW, m_impl->physH, m_view.getCenter().x, m_view.getCenter().y,
                        m_view.getSize().x, m_view.getSize().y,
                        m_view.getViewport().left, m_view.getViewport().top,
                        m_view.getViewport().width, m_view.getViewport().height,
                        d.x, d.y, d.w, d.h, vp[0], vp[1], vp[2], vp[3]);
                }
                Image shot = capture();
                if (shot.saveToFile(path))
                    std::fprintf(stderr, "[shim] screenshot %s at %lld ms\n", path.c_str(), (long long)elapsedMs);
            }
        }
    }
    SDL_GL_SwapWindow(m_impl->win);
    if (m_impl->framerateLimit > 0) {
        Int64 frameUs = 1000000 / m_impl->framerateLimit;
        Int64 now = nowUs();
        if (m_impl->lastDisplayUs && now - m_impl->lastDisplayUs < frameUs)
            sleep(microseconds(frameUs - (now - m_impl->lastDisplayUs)));
        m_impl->lastDisplayUs = nowUs();
    }
    if (m_impl->exitMs > 0 && elapsedMs >= m_impl->exitMs) {
        Event e; e.type = Event::Closed;
        in().queue.push_back(e);
        m_impl->exitMs = 0;
    }
}

// ------------------------------------------------------------------ Audio
namespace {
bool ensureAudio() {
    static int state = 0; // 0 unknown, 1 ok, -1 failed
    if (state != 0) return state > 0;
    if (envFlag("WB_NO_AUDIO")) { state = -1; return false; }
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        std::fprintf(stderr, "[shim] audio init failed: %s\n", SDL_GetError());
        state = -1; return false;
    }
    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 1024) != 0) {
        std::fprintf(stderr, "[shim] Mix_OpenAudio failed: %s\n", Mix_GetError());
        state = -1; return false;
    }
    Mix_AllocateChannels(32);
    state = 1;
    return true;
}
int mixVolume(float v) {
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    return int(v * MIX_MAX_VOLUME / 100.0f);
}
} // namespace

SoundBuffer::SoundBuffer() : m_chunk(NULL), m_durationSec(0) {}
SoundBuffer::~SoundBuffer() { if (m_chunk) Mix_FreeChunk(static_cast<Mix_Chunk*>(m_chunk)); }
SoundBuffer::SoundBuffer(const SoundBuffer&) : m_chunk(NULL), m_durationSec(0) {}
SoundBuffer& SoundBuffer::operator=(const SoundBuffer&) { return *this; }
bool SoundBuffer::loadFromFile(const std::string& filename) {
    if (!ensureAudio()) return false;
    if (m_chunk) { Mix_FreeChunk(static_cast<Mix_Chunk*>(m_chunk)); m_chunk = NULL; }
    Mix_Chunk* chunk = Mix_LoadWAV(filename.c_str());
    if (!chunk) {
        std::fprintf(stderr, "[shim] sound load failed %s: %s\n", filename.c_str(), Mix_GetError());
        return false;
    }
    m_chunk = chunk;
    int freq = 44100, channels = 2; Uint16 format = MIX_DEFAULT_FORMAT;
    Mix_QuerySpec(&freq, &format, &channels);
    int bytesPerSample = (format & 0xFF) / 8;
    if (bytesPerSample <= 0) bytesPerSample = 2;
    m_durationSec = double(chunk->alen) / double(freq * channels * bytesPerSample);
    return true;
}
Time SoundBuffer::getDuration() const { return seconds(float(m_durationSec)); }

Sound::Sound() : m_buffer(NULL), m_channel(-1), m_volume(100), m_pitch(1), m_loop(false), m_paused(false) {}
Sound::Sound(const SoundBuffer& buffer) : m_buffer(&buffer), m_channel(-1), m_volume(100),
                                          m_pitch(1), m_loop(false), m_paused(false) {}
Sound::~Sound() { stop(); }
Sound::Sound(const Sound& o) : m_buffer(o.m_buffer), m_channel(-1), m_volume(o.m_volume),
                               m_pitch(o.m_pitch), m_loop(o.m_loop), m_paused(false) {}
Sound& Sound::operator=(const Sound& o) {
    stop();
    m_buffer = o.m_buffer; m_volume = o.m_volume; m_pitch = o.m_pitch; m_loop = o.m_loop;
    return *this;
}
void Sound::setBuffer(const SoundBuffer& buffer) { stop(); m_buffer = &buffer; }
void Sound::play() {
    if (!m_buffer || !m_buffer->chunk() || !ensureAudio()) return;
    if (m_paused && m_channel >= 0 && Mix_Paused(m_channel)) {
        Mix_Resume(m_channel);
        m_paused = false;
        return;
    }
    m_channel = Mix_PlayChannel(-1, static_cast<Mix_Chunk*>(m_buffer->chunk()), m_loop ? -1 : 0);
    if (m_channel >= 0) Mix_Volume(m_channel, mixVolume(m_volume));
    m_paused = false;
}
void Sound::pause() {
    if (m_channel >= 0 && Mix_Playing(m_channel)) { Mix_Pause(m_channel); m_paused = true; }
}
void Sound::stop() {
    if (m_channel >= 0 && m_buffer && Mix_GetChunk(m_channel) == m_buffer->chunk())
        Mix_HaltChannel(m_channel);
    m_channel = -1;
    m_paused = false;
}
Sound::Status Sound::getStatus() const {
    if (m_channel < 0 || !m_buffer) return Stopped;
    if (Mix_GetChunk(m_channel) != m_buffer->chunk()) return Stopped;
    if (Mix_Paused(m_channel)) return Paused;
    if (Mix_Playing(m_channel)) return Playing;
    return Stopped;
}
void Sound::setVolume(float volume) {
    m_volume = volume;
    if (m_channel >= 0) Mix_Volume(m_channel, mixVolume(volume));
}
void Sound::setPitch(float pitch) { m_pitch = pitch; } // SDL_mixer: no pitch shift

Music::Music() : m_music(NULL), m_volume(100), m_pitch(1), m_loop(false), m_paused(false), m_started(false) {}
Music::~Music() { stop(); if (m_music) Mix_FreeMusic(static_cast<Mix_Music*>(m_music)); }
Music::Music(const Music&) : m_music(NULL), m_volume(100), m_pitch(1), m_loop(false), m_paused(false), m_started(false) {}
Music& Music::operator=(const Music&) { return *this; }
bool Music::openFromFile(const std::string& filename) {
    if (!ensureAudio()) return false;
    stop();
    if (m_music) { Mix_FreeMusic(static_cast<Mix_Music*>(m_music)); m_music = NULL; }
    Mix_Music* mus = Mix_LoadMUS(filename.c_str());
    if (!mus) {
        std::fprintf(stderr, "[shim] music load failed %s: %s\n", filename.c_str(), Mix_GetError());
        return false;
    }
    m_music = mus;
    m_started = false;
    m_paused = false;
    return true;
}
void Music::play() {
    if (!m_music || !ensureAudio()) return;
    if (m_paused && Mix_PausedMusic()) { Mix_ResumeMusic(); m_paused = false; return; }
    Mix_VolumeMusic(mixVolume(m_volume));
    if (Mix_PlayMusic(static_cast<Mix_Music*>(m_music), m_loop ? -1 : 0) == 0) {
        m_started = true;
        m_paused = false;
    }
}
void Music::pause() {
    if (Mix_PlayingMusic() && !Mix_PausedMusic()) { Mix_PauseMusic(); m_paused = true; }
}
void Music::stop() {
    if (m_started || Mix_PlayingMusic()) Mix_HaltMusic();
    m_started = false;
    m_paused = false;
}
Music::Status Music::getStatus() const {
    if (Mix_PausedMusic() && m_started) return Paused;
    if (Mix_PlayingMusic()) return Playing;
    return Stopped;
}
void Music::setVolume(float volume) {
    m_volume = volume;
    if (ensureAudio()) Mix_VolumeMusic(mixVolume(volume));
}
void Music::setLoop(bool loop) { m_loop = loop; }

} // namespace sf

// ---- raw-GL viewport scaling: game renders logical 960x540, panel 640x480
extern "C" {
void __real_glViewport(int,int,int,int);
static void scaleRect(int x,int y,int w,int h,int& ox,int& oy,int& ow,int& oh){
  float sc = std::min(float(g_physW)/float(g_reqW), float(g_physH)/float(g_reqH));
  int offx = int((g_physW - g_reqW*sc)/2), offy = int((g_physH - g_reqH*sc)/2);
  ox = offx + int(x*sc); oy = offy + int(y*sc); ow = int(w*sc); oh = int(h*sc);
}
void __wrap_glViewport(int x,int y,int w,int h){ int a,b,c,d; scaleRect(x,y,w,h,a,b,c,d); __real_glViewport(a,b,c,d); }
// Sin __wrap_glScissor: el juego nunca llama glScissor, y sin referencia
// plana lld no renombra __real_glScissor -> glScissor (v1 murio al cargar
// en RG con "undefined symbol: __real_glScissor"). El shim llama glScissor
// directo con coordenadas fisicas del panel.
} // extern C
