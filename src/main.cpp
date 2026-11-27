#include "BatcClient.h"
#include "BatcWindow.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>

#include <XPLMPlugin.h>
#include <XPLMUtilities.h>
#include <XPLMMenus.h>

const char gBatcVersion[] = "V.0.9.5";

PLUGIN_API void XPluginDisable(void);

namespace {
std::unique_ptr<BatcClient> gClient;
std::unique_ptr<BatcWindow> gWindow;
XPLMMenuID gPluginMenu = nullptr;
XPLMCommandRef gToggleCommand = nullptr;
XPLMCommandRef gRegisteredToggleCommand = nullptr;
bool gEnabled = false;
char gMenuItemRef = 0;

void initializeFontAtlas()
{
    if (ImgWindow::sFontAtlas)
        return;

    auto atlas = std::make_shared<ImgFontAtlas>();
    auto loadFont = [&atlas](const std::string& path) {
        std::ifstream fontFile(path.c_str(), std::ios::binary);
        if (!fontFile)
            return false;
        return atlas->AddFontFromFileTTF(path.c_str(), 16.5f) != nullptr;
    };

    char systemPath[512] = {};
    XPLMGetSystemPath(systemPath);
    std::string xplaneFontPath(systemPath);
    if (!xplaneFontPath.empty()) {
        const char last = xplaneFontPath[xplaneFontPath.size() - 1];
        if (last != '\\' && last != '/')
            xplaneFontPath += '\\';
        xplaneFontPath += "Resources\\fonts\\Roboto-Regular.ttf";
    }

    bool loaded = !xplaneFontPath.empty() && loadFont(xplaneFontPath);
    if (!loaded)
        loaded = loadFont("C:\\Windows\\Fonts\\segoeui.ttf");

    if (!loaded) {
        ImFontConfig config;
        config.SizePixels = 16.5f;
        loaded = atlas->AddFontDefault(&config) != nullptr;
    }

    if (loaded && atlas->getAtlas()->Fonts.Size > 0) {
        ImgWindow::sFontAtlas = std::move(atlas);
    } else {
        XPLMDebugString("BeyondATC Toolbar: unable to load an ImGui font\n");
    }
}

void toggleWindow()
{
    if (!gEnabled || !gClient)
        return;
    if (!gWindow)
        gWindow = std::make_unique<BatcWindow>(*gClient);
    gWindow->toggle();
}

void menuHandler(void*, void* itemRef)
{
    if (itemRef == &gMenuItemRef)
        toggleWindow();
}

int commandHandler(XPLMCommandRef, XPLMCommandPhase phase, void*)
{
    if (phase == xplm_CommandBegin)
        toggleWindow();
    return 0;
}

void destroyWindowAndClient()
{
    if (gClient) {
        gClient->stop();
        gClient->join();
    }
    gWindow.reset();
    gClient.reset();
}
} // namespace

PLUGIN_API int XPluginStart(char* outName, char* outSig, char* outDesc)
{
    const std::string name = "BeyondATC Toolbar";
    const std::string signature = "beyondatc.toolbar.xplane";
    const std::string description = "BeyondATC in-simulator toolbar for X-Plane 12";
    std::copy(name.begin(), name.end(), outName);
    outName[name.size()] = '\0';
    std::copy(signature.begin(), signature.end(), outSig);
    outSig[signature.size()] = '\0';
    std::copy(description.begin(), description.end(), outDesc);
    outDesc[description.size()] = '\0';

    const XPLMMenuID pluginsMenu = XPLMFindPluginsMenu();
    const int menuItem = XPLMAppendMenuItem(
        pluginsMenu, "BeyondATC Toolbar", &gMenuItemRef, 1);
    gPluginMenu = XPLMCreateMenu("BeyondATC Toolbar", pluginsMenu, menuItem, menuHandler, nullptr);
    if (gPluginMenu)
        XPLMAppendMenuItem(gPluginMenu, "Toggle Window", &gMenuItemRef, 1);

    gToggleCommand = XPLMCreateCommand("batc_ui/toggle_window", "Toggle BeyondATC toolbar window");
    if (gToggleCommand) {
        XPLMRegisterCommandHandler(gToggleCommand, commandHandler, 1, nullptr);
        gRegisteredToggleCommand = gToggleCommand;
    }
    return 1;
}

PLUGIN_API void XPluginStop(void)
{
    if (gEnabled)
        XPluginDisable();
    else
        destroyWindowAndClient();

    if (gRegisteredToggleCommand) {
        XPLMUnregisterCommandHandler(gRegisteredToggleCommand, commandHandler, 1, nullptr);
        gRegisteredToggleCommand = nullptr;
    }
    if (gPluginMenu) {
        XPLMDestroyMenu(gPluginMenu);
        gPluginMenu = nullptr;
    }
}

PLUGIN_API int XPluginEnable(void)
{
    if (gEnabled)
        return 1;
    initializeFontAtlas();
    gClient = std::make_unique<BatcClient>();
    gWindow = std::make_unique<BatcWindow>(*gClient);
    gWindow->SetVisible(false);
    gClient->start();
    gEnabled = true;
    return 1;
}

PLUGIN_API void XPluginDisable(void)
{
    if (!gEnabled)
        return;
    destroyWindowAndClient();
    gEnabled = false;
}

PLUGIN_API void XPluginReceiveMessage(XPLMPluginID, int, void*)
{
}
