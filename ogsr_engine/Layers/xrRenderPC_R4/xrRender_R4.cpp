// xrRender_R2.cpp : Defines the entry point for the DLL application.
//
#include "stdafx.h"
#include "../xrRender/dxRenderFactory.h"
#include "../xrRender/dxUIRender.h"
#include "../xrRender/dxDebugRender.h"
#include "vk_loading_renderer.h"

// Publishes the R4 interfaces without registering console commands, so Vulkan startup can reuse the engine services.
void AttachRenderInterfaces()
{
    ::Render = &RImplementation;
    ::RenderFactory = &RenderFactoryImpl;
    ::DU = &DUImpl;
    UIRender = &UIRenderImpl;
    DRender = &DebugRenderImpl;
}

// Attaches the R4 interfaces and registers their console commands for ordinary R4 startup.
void AttachRender()
{
    AttachRenderInterfaces();
    xrRender_initconsole();
}

