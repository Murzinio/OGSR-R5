# OGSR R5

![OGSR R5 logo](../docs/assets/ogsr-r5-logo-concept.png)

<img src="../docs/assets/ogsr-r5-icon.png" alt="OGSR R5 icon" width="64" height="64">

Written by gpt-6.2-sol. Renderer summary and AI disclosure by Claude Opus 5.6 (claude-opus-5-6). One-tree update by Claude Sonnet 5.6 (claude-sonnet-5-6).

R5 is an unofficial OGSR Engine fork for S.T.A.L.K.E.R.: Shadow of Chernobyl. It adds native Direct3D 12 and Vulkan renderers. OGSR’s Direct3D 11 renderer, R4, is the default and the reference for comparisons.

**R5 is developed with AI.** AI models wrote the renderer code, tests, tools and documentation under the direction of the project owner. See [AI use](#ai-use) for the models.

## State of the renderers · 1 January 2027

| | R5 DX12 | R5 Vulkan |
| --- | --- | --- |
| **State** | First goal reached: Cordon runs on Direct3D 12 from launch to exit (36 of 36 checks) | Playable preview of Cordon in dry weather (32 of 36 checks) |
| **Picture** | Looks like R4 in paired checks | Close to R4 in the compared dry scenes |
| **Speed against R4** | About 80–100 fps against 150–270, and much slower in large fights | About 30–37 fps against 250–270 |
| **Still missing** | Ambient occlusion, fog volumes, motion blur, night vision, HDR output, upscalers | Rain, lightning, volumetric light, anti-aliasing, ambient occlusion, F12 screenshots, save pictures |
| **Download** | [31 December 2026](https://github.com/Murzinio/OGSR-R5/releases/tag/r5-dx12-20261231) | [31 December 2026](https://github.com/Murzinio/OGSR-R5/releases/tag/r5-vulkan-20261231) |

Both cover **Cordon only** and don’t draw OGSR’s own 3D scopes yet. Speeds are from one test PC (RTX 3090), measured before the move to this repository. The states and downloads above are those of the two separate builds of 31 December. The source of both is now [one tree](../docs/ARCHITECTURE.md) with one executable. That build is [checked and played](../docs/COMBINE_PLAN.md#result), but it has no release yet. Making both faster comes next.

[Full status, limits and test gaps](https://murzinio.github.io/OGSR-R5/) · [Documentation](../docs/INDEX.md) · [Roadmap](../docs/ROADMAP.md)

## AI use

This applies to what R5 adds to OGSR. The original engine is the work of GSC Game World and the OGSR developers.

- **The project owner** sets the goals and scope, approves phases and releases, and plays the builds.
- **AI models** plan and write the code, tests and documentation, run the comparisons with R4 and review each other’s work. Claude Opus 5.6, Claude Sonnet 5.6 and GPT-6.3 Astra did most of the leading and coordinating.

| Family | Models |
| --- | --- |
| Claude | Opus 5.6, Opus 5.5, Sonnet 5.6, Sonnet 5.5, Haiku 5.5 |
| GPT | 6.3 Astra, 6.2 Sol, 6.1 Terra |
| Gemini | 4 Neon, 4 Hydrogen, Helium |
| Muse | Wonder 1.0, Spark 1.3, Ember 1.1, Ember 1.0 |
| Mistral | Mistral 5 Flash, Mistral Large 4 |
| Qwen | 4 Max, 4 35B, 3.8 Max, 3.8 Flash |
| Others | GLM 5.3, DeepSeek V4.1 Flash, MiMo V2.6 Pro, Nemotron 3 Ultra, Grok 4.7, MAI Code 2 (GitHub Copilot), Amazon Ergo 1.0, Flint 1.1, SubQ Savant 1.4 |

The list comes from commit messages and file credits. It covers the whole history, so some of these models only worked on parts that were later removed. [Credits](../docs/CREDITS.md) describe who did what, and the [credits table](../docs/CREDITS.csv) has the individual records.

## Branches

| Branch | What it contains |
| --- | --- |
| [main](https://github.com/Murzinio/OGSR-R5/tree/main) | R4, R5 DX12 and R5 Vulkan in one tree. Work continues here |
| [combine](https://github.com/Murzinio/OGSR-R5/tree/combine) | History: where the renderers were combined, now part of `main` |
| [dx12-n7-interactive](https://github.com/Murzinio/OGSR-R5/tree/dx12-n7-interactive) | History: the separate R5 DX12 tree |
| [vulkan-native](https://github.com/Murzinio/OGSR-R5/tree/vulkan-native) | History: the separate R5 Vulkan tree |
| [r5-strip](https://github.com/Murzinio/OGSR-R5/tree/r5-strip) | History: cleaned OGSR base the two renderer branches started from |

## Select a renderer

**In the 31 December downloads:**

- **R4 (Direct3D 11).** Start without the R5 switches. Both downloads include `Start-R4.cmd`.
- **R5 DX12.** Use `Start-R5-DX12.cmd` from the DX12 release.
- **R5 Vulkan.** Use `Start-R5-Vulkan.cmd` from the Vulkan release.

The launchers set all the switches a renderer needs and start on Cordon. The switches are listed in the `.cmd` files.

**In a build from the combined source:** pick R4 (DX11), R5 DX12 or R5 Vulkan in the video options' Render list, or with the console command `renderer`. The choice applies at the next start. R4 is the default, a renderer named on the command line wins, and R5 Vulkan is offered only when `renderer_r5_vk.dll` is beside the executable. If a start by a saved R5 choice does not reach the main menu or a level, the next start by that same choice uses R4 and saves R4. A renderer named on the command line has no such fallback.

## Build from source

Follow the OGSR build instructions below for the engine. For R5 Vulkan, also install Python 3.10 or newer, CMake 3.21 or newer and the Vulkan SDK 1.4.363.0, set `VULKAN_SDK` to its install directory, and build the matching module beside the x64 Release engine:

```powershell
cmake -S tools/renderer_research -B build-vk -A x64 -DRESEARCH_VULKAN=ON
cmake --build build-vk --config Release --target renderer_r5_vk
Copy-Item build-vk/nativevk/yard/Release/renderer_r5_vk.dll bin_x64
```

[Build](../docs/BUILD.md) also covers the DX12 shader pack check and the unit tests.

R5 was developed in the [PiP scopes fork](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes) until 31 December 2026. Its old progress pages for [DX12](https://murzinio.github.io/ogsr-dx12-research/) and [Vulkan](https://murzinio.github.io/ogsr-vulkan-research/) and the older builds for [DX12](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/releases/tag/n8-vanilla-20261230) and [Vulkan](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/releases/tag/vulkan-n7-vanilla-20261231) stay available there.

Report issues that reproduce in OGSR without R5 to [upstream OGSR](https://github.com/OGSR/OGSR-Engine/issues).

---


![logo](https://github.com/OGSR/OGSR-Engine/assets/16670637/980c7b2c-03cb-4c89-b132-424254faa398)

<p align="center">
  <a href="https://discord.com/servers/ogsr-508530704674455562"><img src="https://img.shields.io/discord/508530704674455562.svg?style=for-the-badge&label=Official%20OGSR%20community%20in%20Discord&logo=discord&logoColor=ffffff&color=7389D8&labelColor=6A7EC2)" alt="Discord"></a>

## Supported games: / Поддерживаемые игры: ##
| _**Игра / Game**_ | Source code branch | Latest Release / Свежий релиз |
| :---         |     :---:      |          ---: |
| **_S.T.A.L.K.E.R.: Shadow of Chernobyl_** | [**main**](https://github.com/OGSR/OGSR-Engine/tree/main) | [**>>RELEASES<<**](https://github.com/OGSR/OGSR-Engine/releases) |
| **_S.T.A.L.K.E.R.: Call of Pripyat_** | [**main_cop_cs**](https://github.com/OGSR/OGSR-Engine/tree/main_cop_cs) | [**>>RELEASES<<**](https://github.com/OGSR/OGSR-Engine/releases) |
| **_S.T.A.L.K.E.R.: Clear Sky_** | [**main_cop_cs**](https://github.com/OGSR/OGSR-Engine/tree/main_cop_cs) | _...TBD..._ |

<h3 align="center"> <a href="#english"><b>English</b></a>/<a href="#русский"><b>Русский</b></a></h3>

## English ##

### Aim of the project: ###
* Fix original engine errors
* Improve and optimize graphics
* Update engine components
* Implement new features for developers

### [>>Wiki, changelog and more<<](https://github.com/OGSR/OGSR-Engine/wiki) ###
### [Write here](https://github.com/OGSR/OGSR-Engine/issues) to report bugs ###
### [Write here](https://github.com/OGSR/OGSR-Engine/discussions) your suggestions, questions and everything else ###

### Build requirements:
* Latest version of Visual Studio 2022 or 2026 with Desktop C++ workload setup
* [Git](https://git-scm.com/)
### Build instructions: ###
* Clone repository locally
* Run `Update_Components.cmd` to get pinned versions of engine dependencies
* Open `Engine.sln` in Visual Studio
* Set the platform to `x64` and the configuration to `Release`, then select `Build` -> `Build solution`

## Русский ##

### Цели проекта: ###
* Исправление ошибок оригинального движка
* Улучшение графики и оптимизация
* Обновление компонентов движка
* Внедрение новых возможностей для разработчиков

### [>>Wiki, cписок изменений и прочая информация<<](https://github.com/OGSR/OGSR-Engine/wiki) ###
### Баги можно присылать [сюда](https://github.com/OGSR/OGSR-Engine/issues) ###
### Предложения, вопросы и прочее можно писать [сюда](https://github.com/OGSR/OGSR-Engine/discussions) ###

### Требования для сборки:
* Актуальная версия Visual Studio 2022 или 2026 с рабочей нагрузкой "Разработка классических приложений на C++"
* [**Git**](https://git-scm.com/)

### Инструкции по сборке: ###
* Склонировать репозиторий локально
* Запустить `Update_Components.cmd`
* Открыть `Engine.sln` в Visual Studio
* Выбрать пункт `Сборка` -> `Собрать решение`, предварительно выставив платформу `x64` и конфигурацию `Release`


## Thanks to: / Благодарим: ##
* [Im-dex](https://github.com/Im-dex)
* [SkyLoader](https://github.com/SkyLoaderr)
* [Shoker](https://github.com/ShokerStlk)
* [OpenXRay](https://github.com/OpenXRay/xray-16)
* [Advanced-X-Ray](https://github.com/DanceManiac/Advanced-X-Ray-Public)
* [vTurbine](https://github.com/vTurbine)
* [solbjorn](https://github.com/solbjorn)
* [abramcumner](https://github.com/abramcumner)
* [ForserX](https://github.com/ForserX)
* [Xottab-DUTY](https://github.com/Xottab-DUTY)
* [morrey](https://github.com/morrey)
* [S.T.A.L.K.E.R. Anomaly Engine](https://bitbucket.org/anomalymod/xray-monolith)
* [X-Ray Engine by Alpet & KD](https://github.com/joye-ramone/xray_xp_dev)
* [CoC-Xray](https://github.com/revolucas/CoC-Xray)
* [SCREEN SPACE SHADERS](https://www.moddb.com/mods/stalker-anomaly/addons/screen-space-shaders)
* [ENHANCED SHADERS AND COLOR GRADING](https://www.moddb.com/mods/stalker-anomaly/addons/enhanced-shaders-and-color-grading-for-151)
* [Shader 3D Scopes](https://www.moddb.com/mods/stalker-anomaly/addons/shader-3d-scopes)
