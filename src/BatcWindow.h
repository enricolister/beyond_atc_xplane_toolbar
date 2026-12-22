#pragma once

#include <memory>
#include <string>

#include "BatcClient.h"
#include "ImgWindow.h"
#include <XPLMDataAccess.h>

extern const char gBatcVersion[];

class BatcWindow final : public ImgWindow {
public:
    explicit BatcWindow(BatcClient& client);
    ~BatcWindow() override;

    void toggle();

protected:
    void buildInterface() override;

private:
    enum class Tab {
        Home,
        AtcLog,
        Frequencies,
        Settings
    };

    void drawTabs();
    void drawHome(const BatcClient::State& state);
    void drawPromptBox(const BatcClient::State& state);
    void drawAppErrorPopup(const BatcClient::State& state);
    void drawAtcLog(const BatcClient::State& state);
    void drawFrequencies(const BatcClient::State& state);
    void drawSettings(const BatcClient::State& state);
    void drawRadioStatus(const BatcClient::State& state);
    void drawFooterOptions(const BatcClient::State& state);
    void drawHeaderToggles(const BatcClient::State& state);
    void updateFrequencyAirportSelection(const BatcClient::State& state);
    void ensureOnScreen2D();
    static float vrModeFlightLoop(float elapsedSinceLastCall,
                                  float elapsedSinceLastFlightLoop,
                                  int counter, void* refcon);
    void updateVrMode();
    void drawFrequencyButtons(const BatcClient::State& state, bool com2);

    BatcClient& client_;
    XPLMDataRef vrEnabledDataRef_ = nullptr;
    std::size_t lastLogSize_ = 0;
    bool scrollLogToBottom_ = false;
    bool vrEnabled_ = false;
    bool flightLoopRegistered_ = false;
    bool flightStartPending_ = false;
    Tab activeTab_ = Tab::AtcLog;
    std::string lastObservedLoadStage_;
    std::string flightStartStage_;
    std::string selectedFrequencyAirport_;
    std::string observedProgressFrom_;
    std::string observedProgressTo_;
    double previousProgressPercent_ = -1.0;
    bool progressThresholdHandled_ = false;
    bool showActionNumbers_ = false;
    int voiceVolumeDraft_ = 100;
    bool voiceVolumeInitialized_ = false;
};