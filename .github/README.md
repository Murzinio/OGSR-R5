# OGSR R5

Written by gpt-6.2-sol.

R5 is an unofficial OGSR Engine fork for S.T.A.L.K.E.R.: Shadow of Chernobyl. It adds native Direct3D 12 and Vulkan renderers. OGSR’s Direct3D 11 renderer, R4, is the default and the reference for comparisons.

[Progress and playable builds](https://murzinio.github.io/OGSR-R5/)

| Branch | What it contains |
| --- | --- |
| [dx12-n7-interactive](https://github.com/Murzinio/OGSR-R5/tree/dx12-n7-interactive) | R5 DX12 |
| [vulkan-native](https://github.com/Murzinio/OGSR-R5/tree/vulkan-native) | R5 Vulkan |
| [r5-strip](https://github.com/Murzinio/OGSR-R5/tree/r5-strip) | Cleaned OGSR base shared by the renderer branches |
| [main](https://github.com/Murzinio/OGSR-R5/tree/main) | Project landing branch with R4 and links to both renderers |

## Select a renderer

- **R4 (Direct3D 11).** Start without the R5 switches. The Vulkan kit includes `Start-R4.cmd`.
- **R5 DX12.** Use `Start-OGSR-PiP.cmd` from the DX12 release. It selects `-r5_native_only -r5_native` with the [native play options](https://github.com/Murzinio/OGSR-R5/blob/a91eec107ab42059fe6d53d2e6174f0c42716cbf/docs/renderer/N8_M4.md#final-build).
- **R5 Vulkan.** Use `Start-Vulkan.cmd` from the Vulkan release. It selects `-renderer_r5_vk -vk_live -vk_world -vk_collect` and starts a level. Both R5 launchers supply `-n7_interactive` and the required level options.

Only Cordon is tested. Both renderers are slower than R4 and neither draws OGSR’s own 3D scopes natively.
DX12 is SDR with no vendor upscaling or frame generation. Vulkan’s dry preview also lacks rain, F12 screenshots and save thumbnails.

## Build from source

Follow the OGSR build instructions below. On `vulkan-native`, also install Python 3.10 or newer, CMake and the Vulkan SDK 1.4.363.0, and set `VULKAN_SDK` to its install directory. Build the matching module beside the x64 Release engine:

```powershell
cmake -S tools/renderer_research -B build-vk -A x64 -DRESEARCH_VULKAN=ON
cmake --build build-vk --config Release --target renderer_r5_vk
Copy-Item build-vk/nativevk/yard/Release/renderer_r5_vk.dll bin_x64
```

The [old progress page](https://maartenvaanthomm.github.io/OGSR-Engine-Dlssg-Pip-scopes/) and the [DX12 build](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/releases/tag/n8-vanilla-20261230) and [Vulkan build](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/releases/tag/vulkan-n7-vanilla-20261231) remain in the previous project. Report issues that reproduce in OGSR without R5 to [upstream OGSR](https://github.com/OGSR/OGSR-Engine/issues).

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
