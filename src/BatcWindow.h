#pragma once

#include <memory>

#include "BatcClient.h"
#include "ImgWindow.h"

class BatcWindow final : public ImgWindow {
public:
    explicit BatcWindow(BatcClient& client);

protected:
    void buildInterface() override;

private:
    void drawFrequencyButtons(const BatcClient::State& state, bool com2);

    BatcClient& client_;
    std::size_t lastLogSize_ = 0;
    bool scrollLogToBottom_ = false;
    bool vrPositioning_ = false;
};
