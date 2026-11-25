#pragma once

#include <memory>

#include "BatcClient.h"
#include "ImgWindow.h"
#include <XPLMDataAccess.h>

class BatcWindow final : public ImgWindow {
public:
    explicit BatcWindow(BatcClient& client);
    ~BatcWindow() override;

    void toggle();

protected:
    void buildInterface() override;

private:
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
};