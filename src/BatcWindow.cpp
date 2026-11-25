#include "BatcWindow.h"

#include <algorithm>
#include <cmath>
#include <string>

#include <imgui.h>
#include <XPLMDisplay.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>

namespace {
float getButtonWidth(const std::string& label)
{
    const ImVec2 textSize = ImGui::CalcTextSize(label.c_str(), nullptr, true);
    return textSize.x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

void showButtonTooltipIfTruncated(const std::string& label,
                                 float desiredWidth, float buttonWidth)
{
    if (desiredWidth <= buttonWidth || !ImGui::IsItemHovered())
        return;

    const auto hiddenSuffix = label.find("##");
    const char* labelEnd = label.c_str() +
                           (hiddenSuffix == std::string::npos ? label.size() : hiddenSuffix);
    ImGui::BeginTooltip();
    ImGui::TextUnformatted(label.c_str(), labelEnd);
    ImGui::EndTooltip();
}

float positionWrappedButton(float& rowWidth, float availableWidth, float desiredWidth)
{
    availableWidth = std::max(1.0f, availableWidth);
    const float buttonWidth = std::min(desiredWidth, availableWidth);
    if (rowWidth > 0.0f) {
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        if (rowWidth + spacing + buttonWidth <= availableWidth) {
            ImGui::SameLine();
            rowWidth += spacing;
        } else {
            rowWidth = 0.0f;
        }
    }
    return buttonWidth;
}

float wrappedTextHeight(const std::string& text, float availableWidth)
{
    if (text.empty())
        return 0.0f;
    return ImGui::CalcTextSize(text.c_str(), nullptr, false, availableWidth).y +
           ImGui::GetStyle().ItemSpacing.y;
}

bool drawToggleSwitch(const char* id, const char* label, bool enabled,
                      float& rowWidth, float availableWidth)
{
    constexpr float trackWidth = 40.0f;
    constexpr float trackHeight = 20.0f;
    constexpr float labelSpacing = 8.0f;
    const ImVec2 labelSize = ImGui::CalcTextSize(label);
    const float desiredWidth = labelSize.x + labelSpacing + trackWidth;
    const float itemWidth =
        positionWrappedButton(rowWidth, availableWidth, desiredWidth);
    const float itemHeight = std::max(labelSize.y, trackHeight);

    ImGui::PushID(id);
    const bool clicked = ImGui::InvisibleButton("##switch", ImVec2(itemWidth, itemHeight));
    const ImVec2 itemMin = ImGui::GetItemRectMin();
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const ImVec2 trackMin(itemMin.x + itemWidth - trackWidth,
                          itemMin.y + (itemHeight - trackHeight) * 0.5f);
    const ImVec2 trackMax(trackMin.x + trackWidth, trackMin.y + trackHeight);
    const ImVec4 trackColor = enabled
                                  ? (hovered ? ImVec4(0.20f, 0.72f, 0.92f, 1.0f)
                                             : ImVec4(0.12f, 0.56f, 0.78f, 1.0f))
                                  : (hovered ? ImVec4(0.46f, 0.49f, 0.54f, 1.0f)
                                             : ImVec4(0.32f, 0.35f, 0.40f, 1.0f));
    drawList->AddText(ImVec2(itemMin.x, itemMin.y + (itemHeight - labelSize.y) * 0.5f),
                      ImGui::GetColorU32(ImGuiCol_Text), label);
    drawList->AddRectFilled(trackMin, trackMax, ImGui::GetColorU32(trackColor),
                            trackHeight * 0.5f);

    const float knobRadius = trackHeight * 0.5f - 2.0f;
    const float knobX = enabled ? trackMax.x - trackHeight * 0.5f
                                : trackMin.x + trackHeight * 0.5f;
    drawList->AddCircleFilled(ImVec2(knobX, trackMin.y + trackHeight * 0.5f),
                              knobRadius, ImGui::GetColorU32(ImVec4(0.96f, 0.97f, 0.99f, 1.0f)));

    rowWidth += itemWidth;
    ImGui::PopID();
    return clicked;
}
} // namespace

BatcWindow::BatcWindow(BatcClient& client)
    : ImgWindow(80, 760, 760, 80, xplm_WindowDecorationRoundRectangle),
      client_(client)
{
    SetWindowTitle("BeyondATC Toolbar");
    SetWindowResizingLimits(420, 420, 1400, 1200);

    vrEnabledDataRef_ = XPLMFindDataRef("sim/graphics/VR/enabled");
    if (!vrEnabledDataRef_) {
        XPLMDebugString("BeyondATC Toolbar: unable to find sim/graphics/VR/enabled\n");
        return;
    }

    vrEnabled_ = XPLMGetDatai(vrEnabledDataRef_) != 0;
    SetWindowPositioningMode(vrEnabled_ ? xplm_WindowVR : xplm_WindowPositionFree);
    if (!vrEnabled_)
        ensureOnScreen2D();

    XPLMRegisterFlightLoopCallback(vrModeFlightLoop, 1.0f, this);
    flightLoopRegistered_ = true;
}

BatcWindow::~BatcWindow()
{
    if (flightLoopRegistered_)
        XPLMUnregisterFlightLoopCallback(vrModeFlightLoop, this);
}

void BatcWindow::ensureOnScreen2D()
{
    if (vrEnabled_)
        return;

    int screenLeft = 0, screenTop = 0, screenRight = 0, screenBottom = 0;
    XPLMGetScreenBoundsGlobal(&screenLeft, &screenTop, &screenRight, &screenBottom);

    int winLeft = 0, winTop = 0, winRight = 0, winBottom = 0;
    GetWindowGeometry(winLeft, winTop, winRight, winBottom);

    const int width = std::max(400, winRight - winLeft);
    const int height = std::max(350, winTop - winBottom);

    const bool outOfBounds =
        winRight <= screenLeft + 50 ||
        winLeft >= screenRight - 50 ||
        winTop <= screenBottom + 50 ||
        winBottom >= screenTop - 50;

    if (outOfBounds) {
        const int newLeft = screenLeft + 80;
        const int newTop = screenTop - 80;
        SetWindowGeometry(newLeft, newTop, newLeft + width, newTop - height);
    }
}

void BatcWindow::toggle()
{
    const bool willShow = !GetVisible();
    SetVisible(willShow);
    if (willShow) {
        updateVrMode();
        ensureOnScreen2D();
    }
}

float BatcWindow::vrModeFlightLoop(float, float, int, void* refcon)
{
    auto* window = static_cast<BatcWindow*>(refcon);
    window->updateVrMode();
    return 1.0f;
}

void BatcWindow::updateVrMode()
{
    if (!vrEnabledDataRef_)
        return;

    const bool vrEnabled = XPLMGetDatai(vrEnabledDataRef_) != 0;
    if (vrEnabled == vrEnabled_)
        return;

    vrEnabled_ = vrEnabled;
    if (vrEnabled_) {
        SetWindowPositioningMode(xplm_WindowVR);
    } else {
        SetWindowPositioningMode(xplm_WindowPositionFree);
        ensureOnScreen2D();
    }
}

void BatcWindow::buildInterface()
{
    const auto state = client_.snapshot();

    drawTabs();

    if (!state.connected) {
        activeTab_ = Tab::Home;
        drawHome(state);
    } else if (state.loadStage != "ready") {
        activeTab_ = Tab::Home;
        drawHome(state);
    } else {
        switch (activeTab_) {
        case Tab::Home: drawHome(state); break;
        case Tab::AtcLog: drawAtcLog(state); break;
        case Tab::Frequencies: drawFrequencies(state); break;
        case Tab::Settings: drawSettings(state); break;
        }
    }
}

void BatcWindow::drawTabs()
{
    const float availableWidth = ImGui::GetContentRegionAvail().x;
    const float tabWidth = std::max(80.0f, availableWidth / 4.0f);

    auto tabButton = [&](const char* id, const char* label, Tab tab,
                         bool drawIcon, bool gear) {
        ImGui::PushID(id);
        const bool selected = activeTab_ == tab;
        if (selected)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.46f, 0.70f, 1.0f));

        ImGui::Button("##tab", ImVec2(tabWidth - 4.0f, 34.0f));
        const bool clicked = ImGui::IsItemClicked();
        const ImVec2 rectMin = ImGui::GetItemRectMin();
        const ImVec2 rectMax = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 center(rectMin.x + (rectMax.x - rectMin.x) * 0.5f,
                            rectMin.y + (rectMax.y - rectMin.y) * 0.5f);
        if (drawIcon) {
            if (gear) {
                dl->AddCircleFilled(center, 7.0f,
                                    ImGui::GetColorU32(ImGuiCol_Text));
                dl->AddCircleFilled(center, 3.0f,
                                    ImGui::GetColorU32(ImGuiCol_Button));
                for (int i = 0; i < 8; ++i) {
                    const float angle = i * 3.14159265f / 4.0f;
                    dl->AddRectFilled(
                        ImVec2(center.x + std::cos(angle) * 7.0f - 2.0f,
                               center.y + std::sin(angle) * 7.0f - 2.0f),
                        ImVec2(center.x + std::cos(angle) * 10.0f + 2.0f,
                               center.y + std::sin(angle) * 10.0f + 2.0f),
                        ImGui::GetColorU32(ImGuiCol_Text));
                }
                const ImVec2 textPos(center.x - 34.0f,
                                     center.y - ImGui::GetTextLineHeight() * 0.5f);
                dl->AddText(textPos, ImGui::GetColorU32(ImGuiCol_Text), "Settings");
            } else {
                dl->AddTriangleFilled(ImVec2(center.x - 11.0f, center.y - 2.0f),
                                      ImVec2(center.x, center.y - 10.0f),
                                      ImVec2(center.x + 11.0f, center.y - 2.0f),
                                      ImGui::GetColorU32(ImGuiCol_Text));
                dl->AddRectFilled(ImVec2(center.x - 8.0f, center.y - 2.0f),
                                  ImVec2(center.x + 8.0f, center.y + 9.0f),
                                  ImGui::GetColorU32(ImGuiCol_Text));
            }
        } else {
            const ImVec2 textSize = ImGui::CalcTextSize(label);
            dl->AddText(ImVec2(center.x - textSize.x * 0.5f,
                               center.y - textSize.y * 0.5f),
                        ImGui::GetColorU32(ImGuiCol_Text), label);
        }

        if (selected)
            ImGui::PopStyleColor();
        ImGui::PopID();
        if (clicked)
            activeTab_ = tab;
    };

    tabButton("tab-home", "HOME", Tab::Home, true, false);
    ImGui::SameLine();
    tabButton("tab-atc", "ATC LOG", Tab::AtcLog, false, false);
    ImGui::SameLine();
    tabButton("tab-freq", "FREQUENCIES", Tab::Frequencies, false, false);
    ImGui::SameLine();
    tabButton("tab-settings", "Settings", Tab::Settings, true, true);
    ImGui::Separator();
}

void BatcWindow::drawHome(const BatcClient::State& state)
{
    const ImVec2 available = ImGui::GetContentRegionAvail();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         std::max(20.0f, (available.y - 170.0f) * 0.5f));

    if (!state.connected) {
        const char* message =
            "BeyondATC Not Connected - Open BeyondATC to use the toolbar";
        ImVec2 textSize = ImGui::CalcTextSize(message, nullptr, false, available.x);
        ImGui::SetCursorPosX(std::max(8.0f,
                                      (available.x - textSize.x) * 0.5f));
        ImGui::TextWrapped("%s", message);
        return;
    }

    const char* title = "Start a flight";
    ImVec2 titleSize = ImGui::CalcTextSize(title);
    ImGui::SetCursorPosX(std::max(8.0f, (available.x - titleSize.x) * 0.5f));
    ImGui::TextDisabled("%s", title);
    ImGui::Dummy(ImVec2(0.0f, 10.0f));

    const float buttonWidth = std::min(360.0f, available.x - 40.0f);
    ImGui::SetCursorPosX(std::max(20.0f, (available.x - buttonWidth) * 0.5f));
    if (ImGui::Button("Start a flight / Simbrief",
                      ImVec2(buttonWidth, 64.0f))) {
        client_.startFlight(state.vfrAvailable ? "VFR_SIMBRIEF" : "IFR");
    }

    if (state.vfrAvailable) {
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::SetCursorPosX(std::max(20.0f, (available.x - buttonWidth) * 0.5f));
        if (ImGui::Button("Start VFR / MSFS",
                          ImVec2(buttonWidth, 44.0f)))
            client_.startFlight("VFR_MSFS");
    }
    if (!state.loadText.empty()) {
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::SetCursorPosX(std::max(8.0f, (available.x - 280.0f) * 0.5f));
        ImGui::TextWrapped("%s", state.loadText.c_str());
    }
}

void BatcWindow::drawRadioStatus(const BatcClient::State& state)
{
    ImGui::BeginChild("##radio-status", ImVec2(0.0f, 62.0f), true);
    const float width = ImGui::GetContentRegionAvail().x;
    const float column = width / 3.0f;

    ImGui::BeginGroup();
    ImGui::TextDisabled("COM1");
    ImGui::TextWrapped("%s%s%s",
                       state.com1Facility.empty() ? "--" : state.com1Facility.c_str(),
                       state.com1Frequency.empty() ? "" : " ",
                       state.com1Frequency.c_str());
    ImGui::EndGroup();
    ImGui::SameLine(column);
    ImGui::BeginGroup();
    ImGui::TextDisabled("COM2");
    if (state.com2Frequency.empty() && state.com2Label.empty())
        ImGui::Text("Radio Off");
    else
        ImGui::TextWrapped("%s%s%s",
                           state.com2Label.empty() ? "--" : state.com2Label.c_str(),
                           state.com2Frequency.empty() ? "" : " ",
                           state.com2Frequency.c_str());
    ImGui::EndGroup();
    ImGui::SameLine(column * 2.0f);
    ImGui::BeginGroup();
    ImGui::TextDisabled("Callsign");
    ImGui::Text("%s",
                state.callsign.empty()
                    ? (state.shortCallsign.empty() ? "--" : state.shortCallsign.c_str())
                    : state.callsign.c_str());
    ImGui::EndGroup();
    ImGui::EndChild();
}

void BatcWindow::drawFooterOptions(const BatcClient::State& state)
{
    ImGui::Separator();
    ImGui::TextDisabled("OPTIONS");
    const float availableWidth = ImGui::GetContentRegionAvail().x;
    float rowWidth = 0.0f;

    if (drawToggleSwitch("auto-respond", "AUTO RESPOND", state.autoRespond,
                         rowWidth, availableWidth * 0.5f))
        client_.setAutoRespond(!state.autoRespond);

    rowWidth = 0.0f;
    ImGui::SameLine();
    if (drawToggleSwitch("auto-tune", "AUTO TUNE RADIO", state.autoTune,
                         rowWidth, availableWidth * 0.5f))
        client_.setAutoTune(!state.autoTune);

    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    rowWidth = 0.0f;
    if (drawToggleSwitch("show-traffic", "SHOW TRAFFIC", state.showTraffic,
                         rowWidth, availableWidth * 0.5f))
        client_.setShowTraffic(!state.showTraffic);

    rowWidth = 0.0f;
    ImGui::SameLine();
    if (drawToggleSwitch("show-cpdlc", "SHOW CPDLC MESSAGES", state.showCpdlc,
                         rowWidth, availableWidth * 0.5f))
        client_.setShowCpdlc(!state.showCpdlc);
}

void BatcWindow::drawAtcLog(const BatcClient::State& state)
{
    ImGui::TextColored(ImVec4(0.25f, 0.85f, 0.4f, 1.0f), "Connected");
    ImGui::Separator();

    const ImVec2 content = ImGui::GetContentRegionAvail();
    const float bottomHeight = 62.0f + 96.0f + 80.0f;
    const float logHeight = std::max(50.0f, content.y - bottomHeight);

    if (ImGui::BeginChild("##atc-log", ImVec2(0.0f, logHeight), true)) {
        if (state.log.size() != lastLogSize_) {
            scrollLogToBottom_ = true;
            lastLogSize_ = state.log.size();
        }
        for (const auto& message : state.log) {
            if (!state.showTraffic &&
                (message.type == "ATCTraffic" || message.type == "Traffic"))
                continue;
            if (!state.showCpdlc &&
                (message.type == "CPDLC_ATC" || message.type == "CPDLC_Pilot"))
                continue;
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  message.type.find("CPDLC") != std::string::npos
                                      ? ImVec4(0.55f, 0.75f, 1.0f, 1.0f)
                                      : ImGui::GetStyle().Colors[ImGuiCol_Text]);
            ImGui::TextWrapped("[%s] %s", message.type.c_str(), message.text.c_str());
            ImGui::PopStyleColor();
        }
        if (scrollLogToBottom_)
            ImGui::SetScrollHereY(1.0f);
        scrollLogToBottom_ = false;
    }
    ImGui::EndChild();

    drawRadioStatus(state);

    const bool atis =
        (!state.com1Frequency.empty() &&
         (state.com1Facility.find("ATIS") != std::string::npos ||
          state.com1Facility.find("AWOS") != std::string::npos)) ||
        (!state.com2Frequency.empty() &&
         (state.com2Label.find("ATIS") != std::string::npos ||
          state.com2Label.find("AWOS") != std::string::npos));
    if (atis) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.20f, 0.48f, 0.22f, 1.0f));
        ImGui::BeginChild("##atis-banner", ImVec2(0.0f, 28.0f), true);
        ImGui::SetCursorPosX(ImGui::GetContentRegionAvail().x * 0.5f - 55.0f);
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "ATIS Transmitting");
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    ImGui::TextDisabled("Pilot responses / Actions");
    if (ImGui::BeginChild("##actions", ImVec2(0.0f, 96.0f), true)) {
        if (state.actions.empty()) {
            ImGui::TextDisabled("No Actions");
        } else {
            const float availableWidth = ImGui::GetContentRegionAvail().x;
            float rowWidth = 0.0f;
            for (const auto& action : state.actions) {
                const float desiredWidth = getButtonWidth(action);
                const float buttonWidth =
                    positionWrappedButton(rowWidth, availableWidth, desiredWidth);
                if (ImGui::Button(action.c_str(), ImVec2(buttonWidth, 0.0f)))
                    client_.sendResponse(action);
                rowWidth += buttonWidth;
            }
        }
    }
    ImGui::EndChild();
    drawFooterOptions(state);
}

void BatcWindow::drawFrequencies(const BatcClient::State& state)
{
    if (!state.progressFrom.empty() || !state.progressTo.empty()) {
        ImGui::Text("%s  —●—  %s",
                    state.progressFrom.empty() ? "----" : state.progressFrom.c_str(),
                    state.progressTo.empty() ? "----" : state.progressTo.c_str());
    }

    std::string selectedAirport;
    std::string selectedName;
    std::vector<std::string> relevantTypes;
    for (const auto& frequency : state.frequencies) {
        if (frequency.type == "Center" || frequency.type == "VFR" ||
            frequency.type == "None")
            continue;
        if (!selectedAirport.empty() && selectedAirport != frequency.airport)
            continue;
        if (selectedAirport.empty()) {
            selectedAirport = frequency.airport;
            selectedName = frequency.airportName;
            if (!state.progressFrom.empty() &&
                frequency.airport == state.progressFrom) {
                selectedAirport = frequency.airport;
                selectedName = frequency.airportName;
                break;
            }
        }
    }
    if (selectedAirport.empty()) {
        for (const auto& frequency : state.frequencies) {
            if (frequency.type != "Center" && frequency.type != "VFR" &&
                frequency.type != "None" &&
                !frequency.airport.empty()) {
                selectedAirport = frequency.airport;
                selectedName = frequency.airportName;
                break;
            }
        }
    }

    if (!selectedAirport.empty() || !selectedName.empty()) {
        const std::string header = selectedAirport +
                                   (selectedName.empty() ? "" : " - " + selectedName);
        ImGui::TextColored(ImVec4(0.55f, 0.78f, 1.0f, 1.0f),
                           "%s", header.c_str());
    } else {
        ImGui::TextColored(ImVec4(0.55f, 0.78f, 1.0f, 1.0f),
                           "No airport facility selected");
    }
    ImGui::Separator();

    const float available = ImGui::GetContentRegionAvail().y - 72.0f;
    if (ImGui::BeginChild("##frequency-list",
                          ImVec2(0.0f, std::max(100.0f, available)), true)) {
        const char* categoryOrder[] = {
            "ATIS", "AWOS", "UNICOM", "Information", "Radio",
            "FlightService", "Clearance", "Ground", "Tower",
            "ApproachDeparture", "Approach", "Departure"
        };
        bool anyGrouped = false;
        for (const char* category : categoryOrder) {
            std::vector<const BatcClient::Frequency*> entries;
            for (const auto& frequency : state.frequencies) {
                if (frequency.frequency.empty())
                    continue;
                if (frequency.type != category)
                    continue;
                if (!selectedAirport.empty() && frequency.airport != selectedAirport)
                    continue;
                if (std::find_if(entries.begin(), entries.end(),
                                 [&frequency](const BatcClient::Frequency* candidate) {
                                     return candidate->frequency == frequency.frequency;
                                 }) != entries.end())
                    continue;
                entries.push_back(&frequency);
            }
            if (entries.empty())
                continue;
            anyGrouped = true;

            std::string title = category;
            if (title == "ApproachDeparture") title = "TRACON";
            if (title == "FlightService") title = "FSS";
            if (title == "AWOS") title = "AWOS";

            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.16f, 0.22f, 1.0f));
            if (ImGui::BeginChild(category, ImVec2(0.0f, 72.0f), true)) {
                ImGui::TextDisabled("%s", title.c_str());
                float rowWidth = 0.0f;
                const float width = ImGui::GetContentRegionAvail().x;
                for (const auto* frequency : entries) {
                    const std::string base = frequency->frequency +
                                             (!frequency->cpdlcLogonCode.empty()
                                                  ? " [" + frequency->cpdlcLogonCode + "]"
                                                  : "");
                    const float desired = getButtonWidth(base) + 38.0f;
                    const float buttonWidth = std::min(desired, width);
                    if (positionWrappedButton(rowWidth, width, desired) != buttonWidth)
                        rowWidth = 0.0f;

                    ImGui::PushID(frequency->frequency.c_str());
                    if (ImGui::Button(base.c_str(), ImVec2(buttonWidth - 34.0f, 0.0f)))
                        client_.setCom1Frequency(frequency->frequency);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("COM2"))
                        client_.setCom2Frequency(frequency->frequency);
                    rowWidth += buttonWidth;
                    ImGui::PopID();
                    if (!frequency->runways.empty())
                        ImGui::TextDisabled("Runway %s", frequency->runways.c_str());
                }

                if (title == "ATIS") {
                    auto datis = state.datis.find(selectedAirport);
                    if (datis != state.datis.end() && !datis->second.empty()) {
                        ImGui::Separator();
                        ImGui::TextWrapped("%s", datis->second.c_str());
                    }
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        std::vector<const BatcClient::Frequency*> center;
        std::vector<const BatcClient::Frequency*> vfr;
        for (const auto& frequency : state.frequencies) {
            if (frequency.type == "Center")
                center.push_back(&frequency);
            if (frequency.type == "VFR")
                vfr.push_back(&frequency);
        }
        for (const auto* frequency : vfr) {
            if (ImGui::Button((frequency->name.empty() ? "VFR Service" : frequency->name).c_str()))
                client_.setCom1Frequency(frequency->frequency);
        }
        if (!center.empty()) {
            ImGui::TextDisabled("Center");
            for (const auto* frequency : center) {
                if (ImGui::Button(frequency->frequency.c_str()))
                    client_.setCom1Frequency(frequency->frequency);
            }
        }
        if (!anyGrouped && center.empty() && vfr.empty())
            ImGui::TextDisabled("No frequencies to show");
    }
    ImGui::EndChild();

    drawRadioStatus(state);
}

void BatcWindow::drawSettings(const BatcClient::State& state)
{
    if (!voiceVolumeInitialized_)
        voiceVolumeDraft_ = state.voiceVolume;

    ImGui::TextDisabled("Voice Volume");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 70.0f);
    if (ImGui::SliderInt("##voice-volume", &voiceVolumeDraft_, 0, 100,
                          "%d%%")) {
        voiceVolumeInitialized_ = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        client_.setVoiceVolume(voiceVolumeDraft_);
    }
    ImGui::SameLine();
    ImGui::Text("%d%%", voiceVolumeDraft_);

    ImGui::Dummy(ImVec2(0.0f, 16.0f));
    ImGui::TextDisabled("Premium Characters");
    if (state.premiumCharactersMax > 0) {
        const float fraction = std::max(0.0f,
            std::min(1.0f,
                     static_cast<float>(state.premiumCharactersRemaining) /
                         static_cast<float>(state.premiumCharactersMax)));
        ImGui::ProgressBar(fraction, ImVec2(-1.0f, 18.0f),
                           state.premiumCharactersRemaining == 0
                               ? "None"
                               : "");
        ImGui::Text("%d / %d remaining",
                    state.premiumCharactersRemaining,
                    state.premiumCharactersMax);
    } else {
        ImGui::TextDisabled("Premium character balance unavailable");
    }
}

void BatcWindow::drawHeaderToggles(const BatcClient::State& state)
{
    const float availableWidth = ImGui::GetContentRegionAvail().x;
    float rowWidth = 0.0f;
    if (drawToggleSwitch("auto-tune", "AUTO TUNE RADIO", state.autoTune,
                         rowWidth, availableWidth))
        client_.setAutoTune(!state.autoTune);
    if (drawToggleSwitch("auto-respond", "AUTO RESPOND", state.autoRespond,
                         rowWidth, availableWidth))
        client_.setAutoRespond(!state.autoRespond);
    if (drawToggleSwitch("show-traffic", "SHOW TRAFFIC", state.showTraffic,
                         rowWidth, availableWidth))
        client_.setShowTraffic(!state.showTraffic);
    if (drawToggleSwitch("show-cpdlc", "SHOW CPDLC MESSAGES", state.showCpdlc,
                         rowWidth, availableWidth))
        client_.setShowCpdlc(!state.showCpdlc);
}

void BatcWindow::drawFrequencyButtons(const BatcClient::State& state, bool com2)
{
    ImGui::TextUnformatted(com2 ? "Tune COM2:" : "Tune COM1:");
    const float availableWidth = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    float rowWidth = 0.0f;
    for (const auto& frequency : state.frequencies) {
        if (frequency.frequency.empty())
            continue;
        std::string label = frequency.frequency;
        if (!frequency.airport.empty())
            label += " (" + frequency.airport + ")";
        if (!frequency.type.empty())
            label += " " + frequency.type;
        label += com2 ? "##com2" : "##com1";
        const float desiredWidth = getButtonWidth(label);
        const float buttonWidth =
            positionWrappedButton(rowWidth, availableWidth, desiredWidth);
        ImGui::PushID(com2 ? 2 : 1);
        ImGui::PushID(frequency.airport.c_str());
        ImGui::PushID(frequency.type.c_str());
        ImGui::PushID(frequency.frequency.c_str());
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                            ImVec2(ImGui::GetStyle().FramePadding.x, 6.0f));
        if (ImGui::Button(label.c_str(), ImVec2(buttonWidth, 0.0f))) {
            if (com2)
                client_.setCom2Frequency(frequency.frequency);
            else
                client_.setCom1Frequency(frequency.frequency);
        }
        ImGui::PopStyleVar();
        rowWidth += buttonWidth;
        showButtonTooltipIfTruncated(label, desiredWidth, buttonWidth);
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
    }
}
