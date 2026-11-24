#include "BatcWindow.h"

#include <algorithm>
#include <string>

#include <imgui.h>
#include <XPLMDisplay.h>

BatcWindow::BatcWindow(BatcClient& client)
    : ImgWindow(80, 760, 760, 80, xplm_WindowDecorationRoundRectangle),
      client_(client)
{
    SetWindowTitle("BeyondATC Toolbar");
    SetWindowResizingLimits(420, 420, 1400, 1200);
}

void BatcWindow::buildInterface()
{
    const auto state = client_.snapshot();

    ImGui::TextColored(state.connected ? ImVec4(0.25f, 0.85f, 0.4f, 1.0f)
                                       : ImVec4(0.9f, 0.3f, 0.3f, 1.0f),
                       "%s", state.connected ? "Connected" : "Disconnected");
    ImGui::SameLine();
    ImGui::Text("Callsign: %s", state.callsign.empty() ? "--" : state.callsign.c_str());
    if (!state.shortCallsign.empty()) {
        ImGui::SameLine();
        ImGui::Text("(%s)", state.shortCallsign.c_str());
    }
    ImGui::SameLine();
    ImGui::Text("Facility: %s", state.com1Facility.empty() ? "--" : state.com1Facility.c_str());

    if (ImGui::Button(vrPositioning_ ? "Move to 2D" : "Move to VR")) {
        vrPositioning_ = !vrPositioning_;
        SetWindowPositioningMode(vrPositioning_ ? xplm_WindowVR : xplm_WindowPositionFree);
    }

    ImGui::Separator();
    ImGui::Text("COM1: %s%s%s",
                state.com1Facility.empty() ? "--" : state.com1Facility.c_str(),
                state.com1Frequency.empty() ? "" : " - ",
                state.com1Frequency.c_str());
    drawFrequencyButtons(state, false);

    ImGui::Text("COM2: %s%s%s",
                state.com2Label.empty() ? "--" : state.com2Label.c_str(),
                state.com2Frequency.empty() ? "" : " - ",
                state.com2Frequency.c_str());
    if (state.com2Monitor)
        ImGui::SameLine(), ImGui::TextDisabled("(monitor)");
    drawFrequencyButtons(state, true);

    ImGui::Separator();
    ImGui::TextUnformatted("ATC log");
    const float footerHeight = 120.0f;
    const float logHeight = std::max(80.0f, ImGui::GetContentRegionAvail().y - footerHeight);
    if (ImGui::BeginChild("##atc-log", ImVec2(0.0f, logHeight), true)) {
        if (state.log.size() != lastLogSize_) {
            scrollLogToBottom_ = true;
            lastLogSize_ = state.log.size();
        }
        for (const auto& message : state.log) {
            ImGui::TextWrapped("[%s] %s", message.type.c_str(), message.text.c_str());
        }
        if (scrollLogToBottom_)
            ImGui::SetScrollHereY(1.0f);
        scrollLogToBottom_ = false;
    }
    ImGui::EndChild();

    ImGui::TextUnformatted("Pilot responses / actions");
    if (ImGui::BeginChild("##actions", ImVec2(0.0f, 88.0f), true)) {
        for (const auto& action : state.actions) {
            ImGui::PushID(action.c_str());
            if (ImGui::Button(action.c_str()))
                client_.sendResponse(action);
            ImGui::PopID();
            ImGui::SameLine();
        }
        ImGui::NewLine();
    }
    ImGui::EndChild();

    if (!state.promptId.empty()) {
        ImGui::TextWrapped("%s", state.promptText.c_str());
        if (ImGui::Button(state.promptYesLabel.empty() ? "Yes" : state.promptYesLabel.c_str()))
            client_.sendPromptReply(state.promptId, true);
        ImGui::SameLine();
        if (ImGui::Button(state.promptNoLabel.empty() ? "No" : state.promptNoLabel.c_str()))
            client_.sendPromptReply(state.promptId, false);
    }

    if (!state.errorText.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.25f, 1.0f), "%s", state.errorText.c_str());
    if (!state.loadText.empty() && state.loadStage != "ready")
        ImGui::TextWrapped("%s", state.loadText.c_str());

}

void BatcWindow::drawFrequencyButtons(const BatcClient::State& state, bool com2)
{
    ImGui::TextUnformatted(com2 ? "Tune COM2:" : "Tune COM1:");
    for (const auto& frequency : state.frequencies) {
        if (frequency.frequency.empty())
            continue;
        std::string label = frequency.frequency;
        if (!frequency.airport.empty())
            label += " (" + frequency.airport + ")";
        label += com2 ? "##com2" : "##com1";
        ImGui::PushID(com2 ? 2 : 1);
        ImGui::PushID(frequency.airport.c_str());
        ImGui::PushID(frequency.frequency.c_str());
        if (ImGui::SmallButton(label.c_str())) {
            if (com2)
                client_.setCom2Frequency(frequency.frequency);
            else
                client_.setCom1Frequency(frequency.frequency);
        }
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
        ImGui::SameLine();
    }
    ImGui::NewLine();
}
