#include "sprint_config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace link_sprint {
namespace {

std::string Trim(std::string s) {
    auto not_space = [](unsigned char ch) { return !std::isspace(ch); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    return s;
}

std::string ToLowerAscii(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool ParseBool(const std::string& value, bool fallback) {
    const std::string v = ToLowerAscii(Trim(value));
    if (v == "1" || v == "true" || v == "yes" || v == "sim" || v == "on") {
        return true;
    }
    if (v == "0" || v == "false" || v == "no" || v == "nao" || v == "off") {
        return false;
    }
    return fallback;
}

float ParseFloat(const std::string& value, float fallback, float min_val, float max_val) {
    const std::string v = Trim(value);
    if (v.empty()) {
        return fallback;
    }
    char* end = nullptr;
    const float parsed = std::strtof(v.c_str(), &end);
    if (end == v.c_str() || *end != '\0') {
        return fallback;
    }
    return std::clamp(parsed, min_val, max_val);
}

void ClampConfig(SprintConfig& cfg) {
    cfg.speed_multiplier = std::clamp(cfg.speed_multiplier, 0.50f, 5.00f);
    cfg.fov_boost = std::clamp(cfg.fov_boost, -30.0f, 60.0f);
    cfg.fov_max = std::clamp(cfg.fov_max, 60.0f, 150.0f);
    cfg.fov_enter_speed = std::clamp(cfg.fov_enter_speed, 0.5f, 60.0f);
    cfg.fov_exit_speed = std::clamp(cfg.fov_exit_speed, 0.5f, 60.0f);
    cfg.min_move_speed = std::clamp(cfg.min_move_speed, 0.0f, 10.0f);
    cfg.epona_fov_boost = std::clamp(cfg.epona_fov_boost, -30.0f, 60.0f);
}

const char* kDefaultIniContent =
R"(# LinkSprint - Configuracao do Mod de Corrida para Ship of Harkinian
# Edite os valores abaixo; com hot_reload = true, as mudancas aplicam em ~0.5s sem reiniciar o jogo.

[LinkSprint]
# Ativa ou desativa o mod (true / false)
enabled = true

# Tecla para correr no teclado (padrao: Shift).
# Opcoes: Shift, LShift, RShift, Ctrl, LCtrl, RCtrl, Alt, LAlt, RAlt,
#         Space, Tab, CapsLock, Mouse4, Mouse5, A-Z, 0-9, F1-F12 ou codigo hex (ex: 0x10)
sprint_key = Shift

# Ativar corrida no controle (true / false)
gamepad_sprint_enabled = true

# Botao do controle para correr (padrao: X).
# Opcoes: None, X, Y, A, B, LB, RB, LT, RT, L3, R3, Back, Start, DPadUp, DPadDown, DPadLeft, DPadRight
gamepad_sprint_button = X

# Rolar entao correr: apos rolar, o Link continua correndo enquanto voce se mover (true / false)
roll_then_sprint = true

# Modo da tecla: hold (segurar para correr) ou toggle (apertar para ligar/desligar)
sprint_mode = hold

# Multiplicador de velocidade ao correr (1.0 = normal, 1.2 = +20%, 2.0 = dobro; faixa 0.5..5.0)
speed_multiplier = 1.2

# Aumentar o campo de visao (FOV) enquanto corre (true / false)
fov_enabled = true

# Desativar aumento de FOV em cenas pre-renderizadas (lojas, casas, etc.) para nao distorcer o 3D
disable_fov_in_prerendered = true

# Quantos graus somar ao FOV base durante a corrida (faixa -30..60)
fov_boost = 15.0

# Limite maximo de FOV total em graus (faixa 60..150)
fov_max = 120.0

# Suavizacao da transicao de FOV ao comecar (enter) e parar (exit) de correr (faixa 0.5..60.0)
fov_enter_speed = 10.0
fov_exit_speed = 8.0

# Velocidade minima do Link para ativar corrida/FOV (evita efeito parado)
min_move_speed = 0.5

# Aumentar o campo de visao (FOV) ao usar o dash/cenourinhas da Epona (true / false)
epona_fov_enabled = true

# Quantos graus somar ao FOV base durante o dash/cenourinhas da Epona (faixa -30..60)
epona_fov_boost = 15.0

# Recarregar este arquivo automaticamente durante o jogo (true / false)
hot_reload = true

# Gravar log de diagnostico em LinkSprint.log na pasta do jogo (true / false)
log_to_file = false
)";

} // namespace

int ParseVirtualKeyName(const std::string& text, int fallback_vk) {
    const std::string key = ToLowerAscii(Trim(text));
    if (key.empty()) {
        return fallback_vk;
    }

    if (key == "shift") return VK_SHIFT;
    if (key == "lshift" || key == "leftshift" || key == "left_shift") return VK_LSHIFT;
    if (key == "rshift" || key == "rightshift" || key == "right_shift") return VK_RSHIFT;
    if (key == "ctrl" || key == "control") return VK_CONTROL;
    if (key == "lctrl" || key == "leftctrl" || key == "lcontrol") return VK_LCONTROL;
    if (key == "rctrl" || key == "rightctrl" || key == "rcontrol") return VK_RCONTROL;
    if (key == "alt" || key == "menu") return VK_MENU;
    if (key == "lalt" || key == "leftalt") return VK_LMENU;
    if (key == "ralt" || key == "rightalt") return VK_RMENU;
    if (key == "space" || key == "spacebar") return VK_SPACE;
    if (key == "tab") return VK_TAB;
    if (key == "capslock" || key == "caps") return VK_CAPITAL;
    if (key == "enter" || key == "return") return VK_RETURN;
    if (key == "backspace") return VK_BACK;
    if (key == "mouse4" || key == "xbutton1") return VK_XBUTTON1;
    if (key == "mouse5" || key == "xbutton2") return VK_XBUTTON2;
    if (key == "up") return VK_UP;
    if (key == "down") return VK_DOWN;
    if (key == "left") return VK_LEFT;
    if (key == "right") return VK_RIGHT;

    if (key.size() == 1) {
        const unsigned char c = static_cast<unsigned char>(key[0]);
        if (c >= 'a' && c <= 'z') {
            return 'A' + (c - 'a');
        }
        if (c >= '0' && c <= '9') {
            return c;
        }
    }

    if (key.size() >= 2 && key[0] == 'f') {
        char* end = nullptr;
        const long fn = std::strtol(key.c_str() + 1, &end, 10);
        if (end != key.c_str() + 1 && *end == '\0' && fn >= 1 && fn <= 24) {
            return VK_F1 + static_cast<int>(fn - 1);
        }
    }

    if (key.rfind("0x", 0) == 0 && key.size() > 2) {
        char* end = nullptr;
        const long vk = std::strtol(key.c_str(), &end, 16);
        if (end != key.c_str() && *end == '\0' && vk > 0 && vk <= 0xFF) {
            return static_cast<int>(vk);
        }
    }

    return fallback_vk;
}

std::string FormatVirtualKeyName(int vk) {
    switch (vk) {
        case VK_SHIFT: return "Shift";
        case VK_LSHIFT: return "LShift";
        case VK_RSHIFT: return "RShift";
        case VK_CONTROL: return "Ctrl";
        case VK_LCONTROL: return "LCtrl";
        case VK_RCONTROL: return "RCtrl";
        case VK_MENU: return "Alt";
        case VK_LMENU: return "LAlt";
        case VK_RMENU: return "RAlt";
        case VK_SPACE: return "Space";
        case VK_TAB: return "Tab";
        case VK_CAPITAL: return "CapsLock";
        case VK_RETURN: return "Enter";
        case VK_BACK: return "Backspace";
        case VK_XBUTTON1: return "Mouse4";
        case VK_XBUTTON2: return "Mouse5";
        case VK_UP: return "Up";
        case VK_DOWN: return "Down";
        case VK_LEFT: return "Left";
        case VK_RIGHT: return "Right";
        default: break;
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::string(1, static_cast<char>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return "F" + std::to_string((vk - VK_F1) + 1);
    }
    std::ostringstream out;
    out << "0x" << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << (vk & 0xFF);
    return out.str();
}

GamepadButton ParseGamepadButtonName(const std::string& text, GamepadButton fallback) {
    const std::string k = ToLowerAscii(Trim(text));
    if (k.empty()) return fallback;
    if (k == "none" || k == "nenhum") return GamepadButton::None;
    if (k == "x") return GamepadButton::X;
    if (k == "y") return GamepadButton::Y;
    if (k == "a") return GamepadButton::A;
    if (k == "b") return GamepadButton::B;
    if (k == "lb" || k == "l" || k == "l1") return GamepadButton::LB;
    if (k == "rb" || k == "r" || k == "r1") return GamepadButton::RB;
    if (k == "lt" || k == "l2") return GamepadButton::LT;
    if (k == "rt" || k == "r2") return GamepadButton::RT;
    if (k == "l3" || k == "ls") return GamepadButton::L3;
    if (k == "r3" || k == "rs") return GamepadButton::R3;
    if (k == "back" || k == "select" || k == "view") return GamepadButton::Back;
    if (k == "start" || k == "menu") return GamepadButton::Start;
    if (k == "dpadup" || k == "dpad_up") return GamepadButton::DPadUp;
    if (k == "dpaddown" || k == "dpad_down") return GamepadButton::DPadDown;
    if (k == "dpadleft" || k == "dpad_left") return GamepadButton::DPadLeft;
    if (k == "dpadright" || k == "dpad_right") return GamepadButton::DPadRight;
    return fallback;
}

std::string FormatGamepadButtonName(GamepadButton btn) {
    switch (btn) {
        case GamepadButton::None: return "None";
        case GamepadButton::X: return "X";
        case GamepadButton::Y: return "Y";
        case GamepadButton::A: return "A";
        case GamepadButton::B: return "B";
        case GamepadButton::LB: return "LB";
        case GamepadButton::RB: return "RB";
        case GamepadButton::LT: return "LT";
        case GamepadButton::RT: return "RT";
        case GamepadButton::L3: return "L3";
        case GamepadButton::R3: return "R3";
        case GamepadButton::Back: return "Back";
        case GamepadButton::Start: return "Start";
        case GamepadButton::DPadUp: return "DPadUp";
        case GamepadButton::DPadDown: return "DPadDown";
        case GamepadButton::DPadLeft: return "DPadLeft";
        case GamepadButton::DPadRight: return "DPadRight";
        default: return "X";
    }
}

bool WriteDefaultConfigIfMissing(const std::wstring& path) {
    if (path.empty()) {
        return false;
    }
    const std::filesystem::path fs_path(path);
    if (std::filesystem::exists(fs_path)) {
        return true;
    }
    std::ofstream out(fs_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << kDefaultIniContent;
    return out.good();
}

bool LoadConfigFromFile(const std::wstring& path, SprintConfig& out_config) {
    SprintConfig cfg{};
    std::ifstream in{std::filesystem::path(path)};
    if (!in.is_open()) {
        out_config = cfg;
        return false;
    }

    std::string line;
    while (std::getline(in, line)) {
        const std::size_t comment_hash = line.find('#');
        const std::size_t comment_semi = line.find(';');
        const std::size_t comment_pos = std::min(comment_hash, comment_semi);
        if (comment_pos != std::string::npos) {
            line.resize(comment_pos);
        }

        line = Trim(line);
        if (line.empty() || (line.front() == '[' && line.back() == ']')) {
            continue;
        }

        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }

        const std::string key = ToLowerAscii(Trim(line.substr(0, eq)));
        const std::string val = Trim(line.substr(eq + 1));

        if (key == "enabled") {
            cfg.enabled = ParseBool(val, cfg.enabled);
        } else if (key == "sprint_key") {
            cfg.sprint_vk = ParseVirtualKeyName(val, cfg.sprint_vk);
        } else if (key == "gamepad_sprint_enabled") {
            cfg.gamepad_sprint_enabled = ParseBool(val, cfg.gamepad_sprint_enabled);
        } else if (key == "gamepad_sprint_button") {
            cfg.gamepad_sprint_button = ParseGamepadButtonName(val, cfg.gamepad_sprint_button);
        } else if (key == "roll_then_sprint") {
            cfg.roll_then_sprint = ParseBool(val, cfg.roll_then_sprint);
        } else if (key == "sprint_mode") {
            const std::string mode = ToLowerAscii(val);
            if (mode == "toggle") {
                cfg.toggle_mode = true;
            } else if (mode == "hold") {
                cfg.toggle_mode = false;
            }
        } else if (key == "speed_multiplier") {
            cfg.speed_multiplier = ParseFloat(val, cfg.speed_multiplier, 0.50f, 5.00f);
        } else if (key == "fov_enabled") {
            cfg.fov_enabled = ParseBool(val, cfg.fov_enabled);
        } else if (key == "disable_fov_in_prerendered") {
            cfg.disable_fov_in_prerendered = ParseBool(val, cfg.disable_fov_in_prerendered);
        } else if (key == "fov_boost") {
            cfg.fov_boost = ParseFloat(val, cfg.fov_boost, -30.0f, 60.0f);
        } else if (key == "fov_max") {
            cfg.fov_max = ParseFloat(val, cfg.fov_max, 60.0f, 150.0f);
        } else if (key == "fov_enter_speed") {
            cfg.fov_enter_speed = ParseFloat(val, cfg.fov_enter_speed, 0.5f, 60.0f);
        } else if (key == "fov_exit_speed") {
            cfg.fov_exit_speed = ParseFloat(val, cfg.fov_exit_speed, 0.5f, 60.0f);
        } else if (key == "min_move_speed") {
            cfg.min_move_speed = ParseFloat(val, cfg.min_move_speed, 0.0f, 10.0f);
        } else if (key == "epona_fov_enabled") {
            cfg.epona_fov_enabled = ParseBool(val, cfg.epona_fov_enabled);
        } else if (key == "epona_fov_boost") {
            cfg.epona_fov_boost = ParseFloat(val, cfg.epona_fov_boost, -30.0f, 60.0f);
        } else if (key == "hot_reload") {
            cfg.hot_reload = ParseBool(val, cfg.hot_reload);
        } else if (key == "log_to_file") {
            cfg.log_to_file = ParseBool(val, cfg.log_to_file);
        }
    }

    ClampConfig(cfg);
    out_config = cfg;
    return true;
}

bool SaveConfigToFile(const std::wstring& path, const SprintConfig& config) {
    if (path.empty()) {
        return false;
    }
    SprintConfig clamped = config;
    ClampConfig(clamped);

    std::ofstream out(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    auto b = [](bool v) { return v ? "true" : "false"; };
    out << "# LinkSprint - Configuracao do Mod de Corrida para Ship of Harkinian\n"
        << "# Edite no menu Esc > Settings > General ou neste arquivo (hot_reload = true).\n\n"
        << "[LinkSprint]\n"
        << "# Ativa ou desativa o mod (true / false)\n"
        << "enabled = " << b(clamped.enabled) << "\n\n"
        << "# Tecla para correr (padrao: Shift).\n"
        << "# Opcoes: Shift, LShift, RShift, Ctrl, LCtrl, RCtrl, Alt, LAlt, RAlt,\n"
        << "#         Space, Tab, CapsLock, Mouse4, Mouse5, A-Z, 0-9, F1-F12 ou codigo hex (ex: 0x10)\n"
        << "sprint_key = " << FormatVirtualKeyName(clamped.sprint_vk) << "\n\n"
        << "# Ativar corrida no controle (true / false)\n"
        << "gamepad_sprint_enabled = " << b(clamped.gamepad_sprint_enabled) << "\n\n"
        << "# Botao do controle para correr (padrao: X).\n"
        << "# Opcoes: None, X, Y, A, B, LB, RB, LT, RT, L3, R3, Back, Start, DPadUp, DPadDown, DPadLeft, DPadRight\n"
        << "gamepad_sprint_button = " << FormatGamepadButtonName(clamped.gamepad_sprint_button) << "\n\n"
        << "# Rolar entao correr: apos rolar, o Link continua correndo enquanto voce se mover (true / false)\n"
        << "roll_then_sprint = " << b(clamped.roll_then_sprint) << "\n\n"
        << "# Modo da tecla: hold (segurar para correr) ou toggle (apertar para ligar/desligar)\n"
        << "sprint_mode = " << (clamped.toggle_mode ? "toggle" : "hold") << "\n\n"
        << "# Multiplicador de velocidade ao correr (1.0 = normal, 1.2 = +20%, 2.0 = dobro; faixa 0.5..5.0)\n"
        << "speed_multiplier = " << std::fixed << std::setprecision(2) << clamped.speed_multiplier << "\n\n"
        << "# Aumentar o campo de visao (FOV) enquanto corre (true / false)\n"
        << "fov_enabled = " << b(clamped.fov_enabled) << "\n\n"
        << "# Desativar aumento de FOV em cenas pre-renderizadas (lojas, casas, etc.) para nao distorcer o 3D\n"
        << "disable_fov_in_prerendered = " << b(clamped.disable_fov_in_prerendered) << "\n\n"
        << "# Quantos graus somar ao FOV base durante a corrida (faixa -30..60)\n"
        << "fov_boost = " << std::setprecision(1) << clamped.fov_boost << "\n\n"
        << "# Limite maximo de FOV total em graus (faixa 60..150)\n"
        << "fov_max = " << std::setprecision(1) << clamped.fov_max << "\n\n"
        << "# Suavizacao da transicao de FOV ao comecar (enter) e parar (exit) de correr (faixa 0.5..60.0)\n"
        << "fov_enter_speed = " << std::setprecision(1) << clamped.fov_enter_speed << "\n"
        << "fov_exit_speed = " << std::setprecision(1) << clamped.fov_exit_speed << "\n\n"
        << "# Velocidade minima do Link para ativar corrida e FOV (evita efeito parado)\n"
        << "min_move_speed = " << std::setprecision(2) << clamped.min_move_speed << "\n\n"
        << "# Aumentar o campo de visao (FOV) ao usar o dash/cenourinhas da Epona (true / false)\n"
        << "epona_fov_enabled = " << b(clamped.epona_fov_enabled) << "\n\n"
        << "# Quantos graus somar ao FOV base durante o dash/cenourinhas da Epona (faixa -30..60)\n"
        << "epona_fov_boost = " << std::setprecision(1) << clamped.epona_fov_boost << "\n\n"
        << "# Recarregar este arquivo automaticamente durante o jogo (true / false)\n"
        << "hot_reload = " << b(clamped.hot_reload) << "\n\n"
        << "# Gravar log de diagnostico em LinkSprint.log na pasta do jogo (true / false)\n"
        << "log_to_file = " << b(clamped.log_to_file) << "\n";

    return out.good();
}

bool MaybeHotReloadConfig(ConfigHotReloadState& state, SprintConfig& config, std::uint64_t qpc_freq) {
    if (!config.hot_reload || state.path.empty() || qpc_freq == 0) {
        return false;
    }

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    const std::uint64_t now_qpc = static_cast<std::uint64_t>(now.QuadPart);
    if (state.last_check_qpc != 0 && (now_qpc - state.last_check_qpc) < (qpc_freq / 2)) {
        return false;
    }
    state.last_check_qpc = now_qpc;

    WIN32_FILE_ATTRIBUTE_DATA attrs{};
    if (!GetFileAttributesExW(state.path.c_str(), GetFileExInfoStandard, &attrs)) {
        return false;
    }

    if (state.has_timestamp &&
        attrs.ftLastWriteTime.dwLowDateTime == state.last_write_time.dwLowDateTime &&
        attrs.ftLastWriteTime.dwHighDateTime == state.last_write_time.dwHighDateTime) {
        return false;
    }

    state.last_write_time = attrs.ftLastWriteTime;
    state.has_timestamp = true;

    SprintConfig reloaded{};
    if (!LoadConfigFromFile(state.path, reloaded)) {
        return false;
    }
    config = reloaded;
    return true;
}

} // namespace link_sprint
