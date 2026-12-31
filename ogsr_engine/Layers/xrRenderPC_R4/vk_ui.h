// Native Vulkan loading UI services.
#pragma once

class IUIRender;
class IUIShader;
class IFontRender;

// Singleton UI renderer owned by the loading module; never destroyed.
IUIRender* VkUiRender();
// Creates a UI shader; destroy with VkDestroyShader.
IUIShader* VkCreateShader();
// Texture name bound to a VkCreateShader shader; valid until the shader dies.
const char* VkShaderTexture(const IUIShader* shader); // shader from VkCreateShader
// Creates a font renderer; destroy with VkDestroyFont.
IFontRender* VkCreateFont();
void VkDestroyShader(IUIShader* shader);
void VkDestroyFont(IFontRender* font);
// Retires one level cycle: drops UI geometry, the flat cache and texture handles.
void VkRetireUiCache();
// Full teardown of UI state and texture handles; call on renderer unload.
void VkReleaseUi();
// Drops the flat collector cache only; texture handles survive.
void VkClearFlatUiCache();
