<p align="center">
  <img src="docs/images/icon.png" width="128" alt="Ícone do LinkSprint">
</p>

<h1 align="center">LinkSprint</h1>

<p align="center">Mod de corrida (<b>Shift</b> por padrão) com aumento de velocidade e FOV dinâmico para o Ship of Harkinian no Windows x64.</p>

## Dependência

Este mod **precisa do [SoH Mod Loader](https://github.com/Buloque/soh-mod-loader)** (`version.dll` na pasta do `soh.exe`) para ser carregado. Sem ele, o jogo não carrega a DLL.

## Versões suportadas

Uma única DLL (`50_LinkSprint.dll`) detecta automaticamente a versão do executável:
- **SoH-Dewey-Charlie-Win64**
- **OcarinaStoryCoop-v1.0.5-windows**

## Recursos

- **Corrida no teclado e no controle** (padrão: **Shift** no teclado e **X** no controle; suporta modo `hold` ou `toggle` e botão customizável).
- **Rolar então correr** (`roll_then_sprint = true` por padrão): ao pressionar o botão de rolar, assim que a rolagem termina o Link começa a correr automaticamente enquanto você continuar se movendo.
- **Integrado em `Controls > Buttons` e `Settings > General`**: configure o botão do controle direto em **Controls > Buttons > LinkSprint (Corrida)** e todas as opções em **Esc > Settings > General > LinkSprint** (salvas automaticamente no `LinkSprint.ini`).
- **Aumento de velocidade** configurável (`speed_multiplier = 1.2` por padrão).
- **FOV dinâmico** ao correr a pé ou ao usar o **dash/cenourinhas da Epona**, com transição suave de entrada/saída (`fov_boost`, `epona_fov_boost`, `fov_max`, `fov_enter_speed`, `fov_exit_speed`).
- **Proteção para cenas pré-renderizadas** (`disable_fov_in_prerendered = true`): desativa o aumento de FOV automaticamente em lojas, casas e fundos 2D para não distorcer o 3D, mantendo a corrida ativa.
- **Menu Esc integrado**: todas as opções ficam disponíveis diretamente em **Esc > Settings > General > LinkSprint** e são salvas automaticamente no `LinkSprint.ini`.
- **Hot-reload**: edite `LinkSprint.ini` com o jogo aberto e as mudanças aplicam em ~0,5s.

## Instalar

1. Instale primeiro o **[SoH Mod Loader](https://github.com/Buloque/soh-mod-loader/releases/latest)** (`version.dll` ao lado do `soh.exe`).
2. Baixe o `LinkSprint-vX.Y.Z-win64.zip` mais recente na página de [Releases](https://github.com/Buloque/soh-link-sprint/releases/latest).
3. O zip contém as pastas `plugins/` e `mods/`:

```text
LinkSprint-vX.Y.Z-win64.zip
├── plugins/
│   └── 50_LinkSprint.dll
├── mods/
│   └── 50_LinkSprint.zip
├── LinkSprint.ini
└── README.md
```

4. Escolha **uma** das formas abaixo (não coloque nas duas ao mesmo tempo):
   - **Recomendado (`plugins/`):** copie `plugins\50_LinkSprint.dll` para a pasta `plugins\` do jogo.
   - **Alternativa (`mods/`):** copie `mods\50_LinkSprint.zip` para a pasta `mods\` do jogo.
5. *(Opcional)* Copie `LinkSprint.ini` para a pasta onde fica o `soh.exe`. Se não copiar, o mod cria o `LinkSprint.ini` padrão automaticamente na primeira execução.
6. Abra o `soh.exe` normalmente. No menu do jogo (`Esc`), `Settings > General > About` exibe `LinkSprint` na lista de mods carregados. Quem desenha a lista é o SoH Mod Loader 1.1.0 ou mais recente.

## Customização (Menu Esc ou `LinkSprint.ini`)

Você pode ajustar todas as opções diretamente dentro do jogo em **Esc > Settings > General > LinkSprint** (as alterações são salvas automaticamente no `LinkSprint.ini`), ou editar o `LinkSprint.ini` na pasta do `soh.exe` com o jogo aberto (`hot_reload = true`).

| Opção | Padrão | Descrição |
| --- | --- | --- |
| `enabled` | `true` | Ativa ou desativa o mod. |
| `sprint_key` | `Shift` | Tecla para correr no teclado (`Shift`, `LShift`, `RShift`, `Ctrl`, `Alt`, `Space`, `Tab`, `CapsLock`, `Mouse4`, `Mouse5`, `A`-`Z`, `0`-`9`, `F1`-`F12`, ou código hex `0x10`). |
| `gamepad_sprint_enabled` | `true` | Ativa ou desativa a corrida pelo controle. |
| `gamepad_sprint_button` | `X` | Botão do controle para correr (`None`, `X`, `Y`, `A`, `B`, `LB`, `RB`, `LT`, `RT`, `L3`, `R3`, `Back`, `Start`, `DPadUp`, `DPadDown`, `DPadLeft`, `DPadRight`). |
| `roll_then_sprint` | `true` | **Rolar então correr**: após terminar de rolar, o Link continua correndo enquanto você se mover. |
| `sprint_mode` | `hold` | `hold` (segurar para correr) ou `toggle` (apertar para ligar/desligar). |
| `speed_multiplier` | `1.2` | Multiplicador de velocidade ao correr (`0.50` a `5.00`). |
| `fov_enabled` | `true` | Ativa ou desativa o aumento de FOV ao correr. |
| `disable_fov_in_prerendered` | `true` | Desativa o aumento de FOV em cenas pré-renderizadas (lojas, casas, etc.) para não distorcer o 3D. |
| `fov_boost` | `15.0` | Quantos graus somar ao FOV base durante a corrida (`-30.0` a `60.0`). |
| `fov_max` | `120.0` | Limite máximo de FOV total em graus (`60.0` a `150.0`). |
| `fov_enter_speed` | `10.0` | Velocidade da transição do FOV ao começar a correr. |
| `fov_exit_speed` | `8.0` | Velocidade da transição do FOV ao parar de correr. |
| `min_move_speed` | `0.5` | Velocidade mínima do Link para ativar corrida e FOV. |
| `epona_fov_enabled` | `true` | Ativa ou desativa o aumento de FOV ao usar o dash/cenourinhas da Epona. |
| `epona_fov_boost` | `15.0` | Quantos graus somar ao FOV base durante o dash/cenourinhas da Epona (`-30.0` a `60.0`). |
| `hot_reload` | `true` | Recarrega o `LinkSprint.ini` automaticamente sem reiniciar o jogo. |
| `log_to_file` | `false` | Grava diagnósticos em `LinkSprint.log` na pasta do jogo. |

## Compilar do zero

Com Visual Studio 2022 (carga **Desenvolvimento para desktop com C++**) e CMake 3.21 ou mais recente:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\test_link_sprint.exe
```
