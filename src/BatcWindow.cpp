#include "BatcWindow.h"

#include <algorithm>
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
    const ImVec2 contentAvailable = ImGui::GetContentRegionAvail();
    const float itemSpacingY = ImGui::GetStyle().ItemSpacing.y;
    float footerHeight = itemSpacingY + ImGui::GetTextLineHeightWithSpacing() +
                         104.0f + itemSpacingY;

    if (!state.promptId.empty()) {
        footerHeight += wrappedTextHeight(state.promptText, contentAvailable.x);
        const std::string yesLabel = state.promptYesLabel.empty() ? "Yes" : state.promptYesLabel;
        const std::string noLabel = state.promptNoLabel.empty() ? "No" : state.promptNoLabel;
        const float yesWidth = std::min(getButtonWidth(yesLabel), contentAvailable.x);
        const float noWidth = std::min(getButtonWidth(noLabel), contentAvailable.x);
        const int buttonRows =
            yesWidth + ImGui::GetStyle().ItemSpacing.x + noWidth <= contentAvailable.x ? 1 : 2;
        footerHeight += buttonRows *
                        (ImGui::GetTextLineHeight() + 12.0f + itemSpacingY);
    }
    footerHeight += wrappedTextHeight(state.errorText, contentAvailable.x);
    if (!state.loadText.empty() && state.loadStage != "ready")
        footerHeight += wrappedTextHeight(state.loadText, contentAvailable.x);

    const float logHeight = std::max(1.0f, contentAvailable.y - footerHeight);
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
    if (ImGui::BeginChild("##actions", ImVec2(0.0f, 104.0f), true)) {
        const float availableWidth = ImGui::GetContentRegionAvail().x;
        float rowWidth = 0.0f;
        ImGui::PushStyleVar(
            ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 6.0f));
        for (const auto& action : state.actions) {
            const float desiredWidth = getButtonWidth(action);
            const float buttonWidth =
                positionWrappedButton(rowWidth, availableWidth, desiredWidth);
            ImGui::PushID(action.c_str());
            if (ImGui::Button(action.c_str(), ImVec2(buttonWidth, 0.0f)))
                client_.sendResponse(action);
            rowWidth += buttonWidth;
            showButtonTooltipIfTruncated(action, desiredWidth, buttonWidth);
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();

    if (!state.promptId.empty()) {
        ImGui::TextWrapped("%s", state.promptText.c_str());
        const std::string yesLabel = state.promptYesLabel.empty() ? "Yes" : state.promptYesLabel;
        const std::string noLabel = state.promptNoLabel.empty() ? "No" : state.promptNoLabel;
        const float availableWidth = ImGui::GetContentRegionAvail().x;
        float rowWidth = 0.0f;
        ImGui::PushStyleVar(
            ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 6.0f));
        const float yesWidth = positionWrappedButton(
            rowWidth, availableWidth, getButtonWidth(yesLabel));
        if (ImGui::Button(yesLabel.c_str(), ImVec2(yesWidth, 0.0f)))
            client_.sendPromptReply(state.promptId, true);
        rowWidth += yesWidth;
        showButtonTooltipIfTruncated(yesLabel, getButtonWidth(yesLabel), yesWidth);

        const float noWidth = positionWrappedButton(
            rowWidth, availableWidth, getButtonWidth(noLabel));
        if (ImGui::Button(noLabel.c_str(), ImVec2(noWidth, 0.0f)))
            client_.sendPromptReply(state.promptId, false);
        showButtonTooltipIfTruncated(noLabel, getButtonWidth(noLabel), noWidth);
        ImGui::PopStyleVar();
    }

    if (!state.errorText.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.25f, 1.0f));
        ImGui::TextWrapped("%s", state.errorText.c_str());
        ImGui::PopStyleColor();
    }
    if (!state.loadText.empty() && state.loadStage != "ready")
        ImGui::TextWrapped("%s", state.loadText.c_str());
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
