#pragma once

#include <memory>

#include "BatcClient.h"
#include "ImgWindow.h"
#include <XPLMDataAccess.h>

class BatcWindow final : public ImgWindow {
public:
    explicit BatcWindow(BatcClient& client);
    ~BatcWindow() override;

protected:
    void buildInterface() override;

private:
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
