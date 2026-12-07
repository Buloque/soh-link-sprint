#include "sprint_config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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
}

const char* kDefaultIniContent =
R"(# LinkSprint - Configuracao do Mod de Corrida para Ship of Harkinian
# Edite os valores abaixo; com hot_reload = true, as mudancas aplicam em ~0.5s sem reiniciar o jogo.

[LinkSprint]
# Ativa ou desativa o mod (true / false)
enabled = true

# Tecla para correr (padrao: Shift).
# Opcoes: Shift, LShift, RShift, Ctrl, LCtrl, RCtrl, Alt, LAlt, RAlt,
#         Space, Tab, CapsLock, Mouse4, Mouse5, A-Z, 0-9, F1-F12 ou codigo hex (ex: 0x10)
sprint_key = Shift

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
