#pragma once
// The engine side of renderer_setting.h: the config file, the save folder, the log and the player.
// Included by x_ray.cpp only. Author: claude-sonnet-5-6, 1 January 2027.
#include "../Include/renderer_setting.h"
#include "../Include/window_mode.h"
#include "splash.h"
#include "XR_IOConsole.h"

#include <string_view>

// The text of the config file on disk, empty if there is none.
inline std::string savedRendererConfig()
{
    // The config file as InitConsole names it, found as execUserScript and cfg_load find it.
    string_path name;
    strcpy_s(name, fsgame::user_ltx);
    if (const std::string ltx = r5_diag_gate::value("-ltx"); !ltx.empty() && ltx.size() < sizeof(string64))
        strcpy_s(name, ltx.c_str());

    std::string config;
    if (FS.exist(fsgame::app_data_root, name))
    {
        string_path full;
        if (strext(name))
            *strext(name) = 0;
        xr_strcat(name, ".ltx");
        FS.update_path(full, fsgame::app_data_root, name);
        if (!FS.exist(full))
            xr_strcpy(full, name);
        if (IReader* file = FS.r_open(full))
        {
            config.assign(static_cast<const char*>(file->pointer()), file->length());
            FS.r_close(file);
        }
    }
    return config;
}

// Reads the saved choice and, unless the command line settles the renderer, adds its switches.
// Needs the file system, so it follows Core._initialize.
inline void chooseSavedRenderer()
{
    string_path marker;
    FS.update_path(marker, fsgame::app_data_root, "renderer_start.txt");
    const renderer_setting::Plan plan = renderer_setting::begin(
        GetCommandLineW(), savedRendererConfig(), renderer_setting::vulkanModulePresent(), marker);

    if (plan.start != renderer_setting::kR4)
    {
        r5_diag_gate::reparse(
            renderer_setting::withSwitches(GetCommandLineW(), renderer_setting::kSwitches[plan.start]).c_str());
        Msg("RENDERERSETTING start=%s by the saved setting", renderer_setting::kNames[plan.start]);
    }
    if (!plan.fallback)
        return;
    Msg("! RENDERERSETTING start=renderer_r4 saved renderer given up: %s", plan.fallback);
    if (window_mode::background())
        return;
    HideSplash(); // topmost: it would cover the message
    MessageBoxW(nullptr,
        L"The selected renderer did not start, so the game uses R4 (DX11) this time.\n\n"
        L"\u0412\u044b\u0431\u0440\u0430\u043d\u043d\u044b\u0439 \u0440\u0435\u043d\u0434\u0435\u0440 \u043d\u0435 \u0437\u0430\u043f\u0443\u0441\u0442\u0438\u043b\u0441\u044f, \u043f\u043e\u044d\u0442\u043e\u043c\u0443 \u0432 \u044d\u0442\u043e\u0442 \u0440\u0430\u0437 \u0438\u0433\u0440\u0430 \u0438\u0441\u043f\u043e\u043b\u044c\u0437\u0443\u0435\u0442 R4 (DX11).",
        L"Renderer", MB_OK | MB_ICONWARNING);
}

// After a fallback: writes R4 to the config file, once everything that cfg_save asks is running, and reads it
// back, because cfg_save reports no failure to its caller.
inline void saveRendererFallback()
{
    if (!renderer_setting::fellBack)
        return;
    renderer_setting::consoleChoice = renderer_setting::kR4;
    Console->Execute("cfg_save");
    if (!renderer_setting::fallbackSaved(savedRendererConfig()))
        Msg("! RENDERERSETTING the config file does not hold renderer_r4 after saving: the next start uses R4 again");
}
