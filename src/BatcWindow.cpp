#include "BatcWindow.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#include <imgui.h>
#include <nlohmann/json.hpp>
#include <XPLMDisplay.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>

namespace {
constexpr float versionFontSize = 14.0f;
constexpr float buttonExtraVerticalSpace = 4.0f;
constexpr float buttonTextVerticalAlignment = 0.30f;

bool containsCaseInsensitive(const std::string& text, const char* value)
{
    const std::string needle(value);
    return std::search(
               text.begin(), text.end(), needle.begin(), needle.end(),
               [](unsigned char left, unsigned char right) {
                   return std::tolower(left) == std::tolower(right);
               }) != text.end();
}

bool isAtisStation(const std::string& station)
{
    return containsCaseInsensitive(station, "ATIS") ||
           containsCaseInsensitive(station, "AWOS") ||
           containsCaseInsensitive(station, "AUTOMATED TERMINAL INFORMATION SERVICE");
}

std::string com1StatusText(const BatcClient::State& state)
{
    return (state.com1Facility.empty() ? "--" : state.com1Facility) +
           (state.com1Frequency.empty() ? "" : " " + state.com1Frequency);
}

std::string com2StatusText(const BatcClient::State& state)
{
    if (state.com2Frequency.empty() && state.com2Label.empty())
        return "Radio Off";
    return (state.com2Label.empty() ? "--" : state.com2Label) +
           (state.com2Frequency.empty() ? "" : " " + state.com2Frequency);
}

bool commsBusy(const BatcClient::State& state)
{
    return state.commsMode != "ready" && state.commsMode != "traffic";
}

std::string commsStatusText(const BatcClient::State& state)
{
    if (!state.commsText.empty())
        return state.commsText;
    if (state.commsMode == "speaking")
        return "Speaking...";
    if (state.commsMode == "awaiting")
        return "Awaiting response...";
    if (state.commsMode == "processing")
        return "Processing...";
    if (state.commsMode == "queued")
        return "Queued...";
    return state.commsMode.empty() ? "Processing..." : state.commsMode;
}

float versionFooterReservation()
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float versionScale = versionFontSize / ImGui::GetFontSize();
    const float versionHeight = ImGui::GetTextLineHeight() * versionScale;
    return versionHeight + style.FramePadding.y + style.ItemSpacing.y;
}

float radioStatusHeight(const BatcClient::State& state, float availableWidth)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float contentWidth =
        std::max(1.0f, availableWidth - style.WindowPadding.x * 2.0f - 2.0f);
    const float com1Width = contentWidth * 0.52f;
    const float com2Width = contentWidth * 0.46f;
    const float valueHeight = std::max(
        ImGui::CalcTextSize(com1StatusText(state).c_str(), nullptr, false, com1Width).y,
        ImGui::CalcTextSize(com2StatusText(state).c_str(), nullptr, false, com2Width).y);
    const float dynamicHeight =
        style.WindowPadding.y * 2.0f + 2.0f +
        ImGui::GetTextLineHeightWithSpacing() + valueHeight +
        style.ItemSpacing.y + 2.0f;
    return std::ceil(dynamicHeight);
}

float getButtonWidth(const std::string& label)
{
    const ImVec2 textSize = ImGui::CalcTextSize(label.c_str(), nullptr, true);
    return textSize.x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

float actionNumberBadgeWidth()
{
    const ImGuiStyle& style = ImGui::GetStyle();
    return std::max(ImGui::GetTextLineHeight(),
                    ImGui::CalcTextSize("10").x +
                        style.FramePadding.x * 2.0f);
}

float getActionButtonWidth(const std::string& label, bool numbered)
{
    const float width = getButtonWidth(label);
    if (!numbered)
        return width;
    return width + actionNumberBadgeWidth() +
           ImGui::GetStyle().ItemInnerSpacing.x;
}

float paddedButtonHeight()
{
    return ImGui::GetFrameHeight() + buttonExtraVerticalSpace;
}

std::filesystem::path actionNumberPreferencePath()
{
    char systemPath[512] = {};
    XPLMGetSystemPath(systemPath);
    if (systemPath[0] == '\0') {
        XPLMDebugString(
            "BeyondATC Toolbar: unable to get X-Plane system path for preferences\n");
        return {};
    }
    return std::filesystem::path(systemPath) / "Output" / "preferences" /
           "batc_ui.json";
}

void loadActionNumberPreference(bool& showActionNumbers)
{
    const std::filesystem::path path = actionNumberPreferencePath();
    if (path.empty())
        return;

    std::error_code filesystemError;
    const bool exists = std::filesystem::exists(path, filesystemError);
    if (filesystemError) {
        XPLMDebugString(
            ("BeyondATC Toolbar: unable to check preferences file: " +
             filesystemError.message() + "\n").c_str());
        return;
    }
    if (!exists)
        return;

    std::ifstream input(path);
    if (!input) {
        XPLMDebugString(
            ("BeyondATC Toolbar: unable to open preferences file " +
             path.string() + "\n").c_str());
        return;
    }

    try {
        const nlohmann::json preferences = nlohmann::json::parse(input);
        if (!preferences.is_object()) {
            XPLMDebugString(
                "BeyondATC Toolbar: preferences JSON must be an object\n");
            return;
        }
        const auto setting = preferences.find("showActionNumbers");
        if (setting != preferences.end() && setting->is_boolean())
            showActionNumbers = setting->get<bool>();
        else if (setting != preferences.end())
            XPLMDebugString(
                "BeyondATC Toolbar: invalid showActionNumbers preference type\n");
    } catch (const nlohmann::json::exception& error) {
        XPLMDebugString(
            ("BeyondATC Toolbar: unable to parse preferences: " +
             std::string(error.what()) + "\n").c_str());
    }
}

void saveActionNumberPreference(bool showActionNumbers)
{
    const std::filesystem::path path = actionNumberPreferencePath();
    if (path.empty())
        return;

    std::error_code filesystemError;
    std::filesystem::create_directories(path.parent_path(), filesystemError);
    if (filesystemError) {
        XPLMDebugString(
            ("BeyondATC Toolbar: unable to create preferences directory: " +
             filesystemError.message() + "\n").c_str());
        return;
    }

    std::ofstream output(path, std::ios::out | std::ios::trunc);
    if (!output) {
        XPLMDebugString(
            ("BeyondATC Toolbar: unable to write preferences file " +
             path.string() + "\n").c_str());
        return;
    }

    output << nlohmann::json{{"showActionNumbers", showActionNumbers}}.dump(2)
           << '\n';
    if (!output)
        XPLMDebugString(
            "BeyondATC Toolbar: failed writing action-number preference\n");
}

float promptBoxHeight(const BatcClient::State& state, float availableWidth)
{
    if (state.promptId.empty())
        return 0.0f;

    const ImGuiStyle& style = ImGui::GetStyle();
    const float textWidth =
        std::max(1.0f, availableWidth - style.WindowPadding.x * 2.0f);
    float height = style.WindowPadding.y * 2.0f;
    if (!state.promptTitle.empty())
        height += ImGui::GetTextLineHeightWithSpacing();
    height += std::max(
        ImGui::GetTextLineHeight(),
        ImGui::CalcTextSize(state.promptText.c_str(), nullptr, false, textWidth).y);
    height += style.ItemSpacing.y + paddedButtonHeight();
    return std::ceil(height);
}

bool paddedButton(const char* label, float width = 0.0f)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGui::PushStyleVar(
        ImGuiStyleVar_ButtonTextAlign,
        ImVec2(style.ButtonTextAlign.x, buttonTextVerticalAlignment));
    const bool clicked =
        ImGui::Button(label, ImVec2(width, paddedButtonHeight()));
    ImGui::PopStyleVar();
    return clicked;
}

bool numberedActionButton(const char* label, std::size_t index, float width)
{
    ImGui::PushID(static_cast<int>(index));
    const bool clicked = ImGui::Button("##action", ImVec2(width, paddedButtonHeight()));
    const ImVec2 rectMin = ImGui::GetItemRectMin();
    const ImVec2 rectMax = ImGui::GetItemRectMax();
    const ImGuiStyle& style = ImGui::GetStyle();
    const float badgeWidth = actionNumberBadgeWidth();
    const float badgeHeight = ImGui::GetTextLineHeight() + 2.0f;
    const float gap = style.ItemInnerSpacing.x;
    const std::string number = std::to_string(index + 1);
    const ImVec2 numberSize = ImGui::CalcTextSize(number.c_str());
    const ImVec2 labelSize = ImGui::CalcTextSize(label, nullptr, true);
    const float groupWidth = badgeWidth + gap + labelSize.x;
    const float groupX = rectMin.x + (width - groupWidth) * 0.5f;
    const float centerY = (rectMin.y + rectMax.y) * 0.5f;
    const ImVec2 badgeMin(groupX, centerY - badgeHeight * 0.5f);
    const ImVec2 badgeMax(groupX + badgeWidth, centerY + badgeHeight * 0.5f);
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->PushClipRect(
        ImVec2(rectMin.x + style.FramePadding.x, rectMin.y),
        ImVec2(rectMax.x - style.FramePadding.x, rectMax.y), true);
    drawList->AddRectFilled(badgeMin, badgeMax,
                            ImGui::GetColorU32(ImGuiCol_FrameBg),
                            style.FrameRounding);
    drawList->AddRect(badgeMin, badgeMax,
                      ImGui::GetColorU32(ImGuiCol_Border),
                      style.FrameRounding);
    drawList->AddText(
        ImVec2(groupX + (badgeWidth - numberSize.x) * 0.5f,
               centerY - numberSize.y * 0.5f),
        ImGui::GetColorU32(ImGuiCol_Text), number.c_str());
    drawList->AddText(
        ImVec2(groupX + badgeWidth + gap,
               centerY - labelSize.y * 0.5f),
        ImGui::GetColorU32(ImGuiCol_Text), label);
    drawList->PopClipRect();
    ImGui::PopID();
    return clicked;
}

bool drawFlightStartButton(const char* label, const ImVec2& size, bool disabled)
{
    if (!disabled)
        return ImGui::Button(label, size);

    const ImVec2 min = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    const ImVec2 max(min.x + size.x, min.y + size.y);
    const ImGuiStyle& style = ImGui::GetStyle();
    ImVec4 disabledColor = style.Colors[ImGuiCol_Button];
    disabledColor.x *= 0.55f;
    disabledColor.y *= 0.55f;
    disabledColor.z *= 0.55f;
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(min, max, ImGui::GetColorU32(disabledColor),
                            style.FrameRounding);

    const ImVec2 textSize = ImGui::CalcTextSize(label);
    drawList->AddText(
        ImVec2(min.x + (size.x - textSize.x) * 0.5f,
               min.y + (size.y - textSize.y) * 0.5f),
        ImGui::GetColorU32(ImGuiCol_TextDisabled), label);
    return false;
}

float actionVerticalGap()
{
    return ImGui::GetTextLineHeight() * 0.25f;
}

float switchTrackHeight()
{
    return std::max(ImGui::GetTextLineHeight(),
                    ImGui::GetFrameHeight() * 0.72f);
}

float toggleSwitchItemHeight(const char* label, float availableWidth)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float trackHeight = switchTrackHeight();
    const float trackWidth = trackHeight * 2.0f;
    const float labelSpacing = style.ItemInnerSpacing.x;
    const float width = std::min(
        ImGui::CalcTextSize(label).x + labelSpacing + trackWidth,
        std::max(1.0f, availableWidth));
    const float labelWidth = std::max(1.0f, width - labelSpacing - trackWidth);
    const float labelHeight =
        ImGui::CalcTextSize(label, nullptr, false, labelWidth).y;
    return std::max(labelHeight, trackHeight);
}

float actionsPanelHeight(const BatcClient::State& state, float availableWidth,
                         bool showActionNumbers)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float width = std::max(
        1.0f, availableWidth - style.WindowPadding.x * 2.0f - 2.0f);
    const float extraVerticalSpacing =
        actionVerticalGap() + style.ItemSpacing.y;
    std::size_t rows = 1;
    float rowWidth = 0.0f;
    for (std::size_t i = 0; i < state.actions.size(); ++i) {
        const auto& action = state.actions[i];
        const float buttonWidth = std::min(
            getActionButtonWidth(action, showActionNumbers && i < 10), width);
        if (rowWidth > 0.0f) {
            if (rowWidth + style.ItemSpacing.x + buttonWidth <= width)
                rowWidth += style.ItemSpacing.x;
            else {
                ++rows;
                rowWidth = 0.0f;
            }
        }
        rowWidth += buttonWidth;
    }

    return style.WindowPadding.y * 2.0f + 2.0f +
           static_cast<float>(rows) * paddedButtonHeight() +
           static_cast<float>(rows - 1) * style.ItemSpacing.y +
           style.ItemSpacing.y +
           (state.actions.empty() ? 0.0f : extraVerticalSpacing) +
           static_cast<float>(rows - 1) * extraVerticalSpacing;
}

float footerOptionsHeight(float availableWidth)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float columnWidth = std::max(1.0f, availableWidth * 0.5f);
    const float firstRow = std::max(
        toggleSwitchItemHeight("AUTO RESPOND", columnWidth),
        toggleSwitchItemHeight("AUTO TUNE RADIO", columnWidth));
    const float secondRow = std::max(
        toggleSwitchItemHeight("SHOW TRAFFIC", columnWidth),
        toggleSwitchItemHeight("SHOW CPDLC MESSAGES", columnWidth));
    const float rowGap = ImGui::GetTextLineHeight() * 0.25f;

    return 1.0f + style.ItemSpacing.y +
           ImGui::GetTextLineHeight() + style.ItemSpacing.y +
           firstRow + style.ItemSpacing.y +
           rowGap + style.ItemSpacing.y + secondRow +
           style.ItemSpacing.y;
}

float atisBannerHeight()
{
    const ImGuiStyle& style = ImGui::GetStyle();
    return std::max(ImGui::GetFrameHeight(),
                    ImGui::GetTextLineHeightWithSpacing() +
                        style.WindowPadding.y * 2.0f + 2.0f);
}

float homePrimaryButtonHeight()
{
    return ImGui::GetFrameHeight() * 2.2f;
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
    const ImGuiStyle& style = ImGui::GetStyle();
    const float trackHeight = switchTrackHeight();
    const float trackWidth = trackHeight * 2.0f;
    const float labelSpacing = style.ItemInnerSpacing.x;
    const bool hasLabel = label && label[0] != '\0';
    const float desiredWidth = (hasLabel
                                    ? ImGui::CalcTextSize(label).x + labelSpacing
                                    : 0.0f) +
                               trackWidth;
    const float itemWidth =
        positionWrappedButton(rowWidth, availableWidth, desiredWidth);
    const float labelWidth = hasLabel
                                 ? std::max(1.0f, itemWidth - labelSpacing -
                                                     trackWidth)
                                 : 0.0f;
    const float labelHeight = hasLabel
                                  ? ImGui::CalcTextSize(
                                        label, nullptr, false, labelWidth).y
                                  : 0.0f;
    const float itemHeight = std::max(labelHeight, trackHeight);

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
    if (hasLabel) {
        drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                          ImVec2(itemMin.x,
                                 itemMin.y + (itemHeight - labelHeight) * 0.5f),
                          ImGui::GetColorU32(ImGuiCol_Text), label, nullptr,
                          labelWidth);
    }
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
    SetWindowResizingLimits(500, 500, 1400, 1200);
    loadActionNumberPreference(showActionNumbers_);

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
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    const auto state = client_.snapshot();
    updateFrequencyAirportSelection(state);
    if (!state.connected) {
        flightStartPending_ = false;
        flightStartStage_.clear();
    } else if (state.appErrorActive) {
        flightStartPending_ = false;
        flightStartStage_.clear();
    } else if (flightStartPending_ &&
               state.loadStage != flightStartStage_) {
        flightStartStage_ = state.loadStage;
        if (state.loadStage == "menu" || state.loadStage == "ready") {
            flightStartPending_ = false;
            flightStartStage_.clear();
        }
    }

    drawTabs();

    if (!state.connected) {
        activeTab_ = Tab::Home;
        lastObservedLoadStage_.clear();
        drawHome(state);
    } else if (state.loadStage != "ready") {
        activeTab_ = Tab::Home;
        lastObservedLoadStage_ = state.loadStage;
        drawHome(state);
    } else {
        if (lastObservedLoadStage_ != "ready") {
            activeTab_ = Tab::AtcLog;
        }
        lastObservedLoadStage_ = "ready";
        switch (activeTab_) {
        case Tab::Home: drawHome(state); break;
        case Tab::AtcLog: drawAtcLog(state); break;
        case Tab::Frequencies: drawFrequencies(state); break;
        case Tab::Settings: drawSettings(state); break;
        }
    }

    drawAppErrorPopup(state);

    const ImFont* versionFont = ImGui::GetFont();
    const float versionScale = versionFontSize / ImGui::GetFontSize();
    ImVec2 textSize = ImGui::CalcTextSize(gBatcVersion);
    textSize.x *= versionScale;
    textSize.y *= versionScale;
    const ImVec2 windowPos = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    const ImVec2 padding = ImGui::GetStyle().WindowPadding;
    ImGui::GetWindowDrawList()->AddText(
        versionFont, versionFontSize,
        ImVec2(windowPos.x + windowSize.x - padding.x - textSize.x -
                   ImGui::GetStyle().FramePadding.x,
               windowPos.y + windowSize.y - padding.y - textSize.y -
                   ImGui::GetStyle().FramePadding.y),
        ImGui::GetColorU32(ImGuiCol_TextDisabled), gBatcVersion);
    ImGui::PopStyleVar();
}

void BatcWindow::updateFrequencyAirportSelection(
    const BatcClient::State& state)
{
    if (state.progressFrom.empty() || state.progressTo.empty() ||
        state.progressFrom == state.progressTo) {
        observedProgressFrom_.clear();
        observedProgressTo_.clear();
        selectedFrequencyAirport_.clear();
        previousProgressPercent_ = -1.0;
        progressThresholdHandled_ = false;
        return;
    }

    if (state.progressFrom != observedProgressFrom_ ||
        state.progressTo != observedProgressTo_) {
        observedProgressFrom_ = state.progressFrom;
        observedProgressTo_ = state.progressTo;
        selectedFrequencyAirport_ =
            state.progressPercent >= 50.0 ? state.progressTo : state.progressFrom;
        previousProgressPercent_ = state.progressPercent;
        progressThresholdHandled_ = state.progressPercent >= 50.0;
        return;
    }

    if (!progressThresholdHandled_ && previousProgressPercent_ < 50.0 &&
        state.progressPercent >= 50.0) {
        if (selectedFrequencyAirport_ == state.progressFrom)
            selectedFrequencyAirport_ = state.progressTo;
        progressThresholdHandled_ = true;
    }
    if (state.progressPercent >= 0.0)
        previousProgressPercent_ = state.progressPercent;
}

void BatcWindow::drawTabs()
{
    const float availableWidth = ImGui::GetContentRegionAvail().x;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float unitWidth = std::max(1.0f, (availableWidth - spacing * 3.0f) / 4.0f);
    const float tabHeight =
        ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.y * 2.0f;

    auto tabButton = [&](const char* id, const char* label, Tab tab,
                         bool drawIcon, bool gear, float width) {
        ImGui::PushID(id);
        const bool selected = activeTab_ == tab;
        if (selected)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.46f, 0.70f, 1.0f));

        ImGui::Button("##tab", ImVec2(std::max(1.0f, width), tabHeight));
        const bool clicked = ImGui::IsItemClicked();
        const ImVec2 rectMin = ImGui::GetItemRectMin();
        const ImVec2 rectMax = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 center(rectMin.x + (rectMax.x - rectMin.x) * 0.5f,
                            rectMin.y + (rectMax.y - rectMin.y) * 0.5f);
        if (drawIcon) {
            if (gear) {
                constexpr float pi = 3.14159265f;
                constexpr float ringRadius = 5.6f;     // Raggio medio dell'anello
                constexpr float ringThickness = 3.2f;  // Spessore dell'anello (foro interno ~4.0f)
                constexpr float toothInner = 6.8f;     // Attacco del dente sull'anello
                constexpr float toothOuter = 9.8f;     // Punta esterna del dente
                constexpr float halfWidthInner = 1.65f;
                constexpr float halfWidthOuter = 1.35f; // Dente leggermente rastremato
                const ImU32 iconColor = ImGui::GetColorU32(ImGuiCol_Text);

                // 1. Anello centrale solido con foro trasparente al centro
                dl->AddCircle(center, ringRadius, iconColor, 32, ringThickness);

                // 2. 8 denti solidi ben proporzionati
                for (int tooth = 0; tooth < 8; ++tooth) {
                    const float angle = static_cast<float>(tooth) * (pi / 4.0f);
                    const float cosA = std::cos(angle);
                    const float sinA = std::sin(angle);
                    const float perpX = -sinA;
                    const float perpY = cosA;

                    const ImVec2 p1(center.x + cosA * toothInner - perpX * halfWidthInner,
                                    center.y + sinA * toothInner - perpY * halfWidthInner);
                    const ImVec2 p2(center.x + cosA * toothInner + perpX * halfWidthInner,
                                    center.y + sinA * toothInner + perpY * halfWidthInner);
                    const ImVec2 p3(center.x + cosA * toothOuter + perpX * halfWidthOuter,
                                    center.y + sinA * toothOuter + perpY * halfWidthOuter);
                    const ImVec2 p4(center.x + cosA * toothOuter - perpX * halfWidthOuter,
                                    center.y + sinA * toothOuter - perpY * halfWidthOuter);

                    dl->AddQuadFilled(p1, p2, p3, p4, iconColor);
                }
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

    tabButton("tab-home", "HOME", Tab::Home, true, false, unitWidth * 0.5f);
    ImGui::SameLine();
    tabButton("tab-atc", "ATC LOG", Tab::AtcLog, false, false, unitWidth * 1.5f);
    ImGui::SameLine();
    tabButton("tab-freq", "FREQUENCIES", Tab::Frequencies, false, false,
              unitWidth * 1.5f);
    ImGui::SameLine();
    tabButton("tab-settings", "Settings", Tab::Settings, true, true,
              unitWidth * 0.5f);
    ImGui::Separator();
}

void BatcWindow::drawHome(const BatcClient::State& state)
{
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const ImGuiStyle& style = ImGui::GetStyle();
    const float spacing = style.ItemSpacing.y;
    const float loadStatusGap = ImGui::GetTextLineHeight() * 0.75f;
    const float primaryButtonHeight = homePrimaryButtonHeight();
    const char* disconnectedMessage =
        "BeyondATC Not Connected - Open BeyondATC to use the toolbar";
    float blockHeight = 0.0f;
    if (!state.connected) {
        blockHeight = ImGui::CalcTextSize(
                          disconnectedMessage, nullptr, false,
                          std::max(1.0f, available.x - style.WindowPadding.x * 2.0f)).y;
    } else {
        blockHeight = ImGui::GetTextLineHeightWithSpacing() +
                      spacing + primaryButtonHeight;
        if (state.loadStage != "ready" && state.vfrAvailable) {
            blockHeight += spacing + primaryButtonHeight;
            blockHeight += spacing + primaryButtonHeight;
        }
        if (state.loadStage != "ready" && !state.loadText.empty()) {
            const float maxTextWidth =
                std::max(1.0f, available.x - style.WindowPadding.x * 2.0f);
            blockHeight += loadStatusGap +
                           ImGui::CalcTextSize(
                               state.loadText.c_str(), nullptr, false,
                               maxTextWidth).y;
        }
        if (!state.promptId.empty())
            blockHeight += spacing + promptBoxHeight(state, available.x);
    }
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         std::max(0.0f, (available.y - blockHeight) * 0.5f));

    if (!state.connected) {
        ImVec2 textSize =
            ImGui::CalcTextSize(disconnectedMessage, nullptr, false,
                                std::max(1.0f, available.x -
                                                   style.WindowPadding.x * 2.0f));
        ImGui::SetCursorPosX(std::max(style.WindowPadding.x,
                                      (available.x - textSize.x) * 0.5f));
        ImGui::TextWrapped("%s", disconnectedMessage);
        return;
    }

    if (state.loadStage == "ready") {
        const char* title = "Flight active";
        ImVec2 titleSize = ImGui::CalcTextSize(title);
        ImGui::SetCursorPosX(std::max(style.WindowPadding.x,
                                      (available.x - titleSize.x) * 0.5f));
        ImGui::TextDisabled("%s", title);
        ImGui::Dummy(ImVec2(0.0f, spacing));

        const float buttonWidth =
            std::max(1.0f, std::min(360.0f,
                                    available.x - style.WindowPadding.x * 2.0f));
        ImGui::SetCursorPosX(std::max(style.WindowPadding.x,
                                      (available.x - buttonWidth) * 0.5f));
        if (ImGui::Button("End Flight",
                          ImVec2(buttonWidth, primaryButtonHeight)))
            client_.quitToMenu();
        if (!state.promptId.empty()) {
            ImGui::Dummy(ImVec2(0.0f, spacing));
            drawPromptBox(state);
        }
        return;
    }

    const char* title = "Start a flight";
    ImVec2 titleSize = ImGui::CalcTextSize(title);
    ImGui::SetCursorPosX(std::max(style.WindowPadding.x,
                                  (available.x - titleSize.x) * 0.5f));
    ImGui::TextDisabled("%s", title);
    ImGui::Dummy(ImVec2(0.0f, spacing));

    const float buttonWidth =
        std::max(1.0f, std::min(360.0f,
                                available.x - style.WindowPadding.x * 2.0f));
    const bool flightButtonsDisabled =
        flightStartPending_ || state.loadStage != "menu";
    ImGui::SetCursorPosX(std::max(style.WindowPadding.x,
                                  (available.x - buttonWidth) * 0.5f));
    if (drawFlightStartButton("IFR / Simbrief",
                              ImVec2(buttonWidth, primaryButtonHeight),
                              flightButtonsDisabled)) {
        flightStartPending_ = true;
        flightStartStage_ = state.loadStage;
        client_.startFlight("IFR");
    }

    if (state.vfrAvailable) {
        ImGui::Dummy(ImVec2(0.0f, spacing));
        ImGui::SetCursorPosX(std::max(style.WindowPadding.x,
                                      (available.x - buttonWidth) * 0.5f));
        if (drawFlightStartButton("VFR / Simbrief",
                                  ImVec2(buttonWidth, primaryButtonHeight),
                                  flightButtonsDisabled)) {
            flightStartPending_ = true;
            flightStartStage_ = state.loadStage;
            client_.startFlight("VFR_SIMBRIEF");
        }

        ImGui::Dummy(ImVec2(0.0f, spacing));
        ImGui::SetCursorPosX(std::max(style.WindowPadding.x,
                                      (available.x - buttonWidth) * 0.5f));
        if (drawFlightStartButton("VFR / SIM",
                                  ImVec2(buttonWidth, primaryButtonHeight),
                                  flightButtonsDisabled)) {
            flightStartPending_ = true;
            flightStartStage_ = state.loadStage;
            client_.startFlight("VFR_MSFS");
        }
    }
    if (!state.promptId.empty()) {
        ImGui::Dummy(ImVec2(0.0f, spacing));
        drawPromptBox(state);
    }
    if (!state.loadText.empty()) {
        ImGui::Dummy(ImVec2(0.0f, loadStatusGap));
        const float maxTextWidth =
            std::max(1.0f, available.x - style.WindowPadding.x * 2.0f);
        const ImVec2 textSize = ImGui::CalcTextSize(
            state.loadText.c_str(), nullptr, false, maxTextWidth);
        const float textX = std::max(
            style.WindowPadding.x, (available.x - textSize.x) * 0.5f);
        ImGui::SetCursorPosX(textX);
        ImGui::PushTextWrapPos(textX + textSize.x);
        ImGui::TextWrapped("%s", state.loadText.c_str());
        ImGui::PopTextWrapPos();
    }
}

void BatcWindow::drawPromptBox(const BatcClient::State& state)
{
    if (state.promptId.empty())
        return;

    const std::string yesLabel =
        state.promptYesLabel.empty() ? "Yes" : state.promptYesLabel;
    const std::string noLabel =
        state.promptNoLabel.empty() ? "No" : state.promptNoLabel;
    const float boxHeight =
        promptBoxHeight(state, ImGui::GetContentRegionAvail().x);
    if (ImGui::BeginChild("##flight-prompt", ImVec2(0.0f, boxHeight), true)) {
        if (!state.promptTitle.empty())
            ImGui::TextDisabled("%s", state.promptTitle.c_str());
        ImGui::TextWrapped("%s", state.promptText.c_str());

        const ImGuiStyle& style = ImGui::GetStyle();
        const float buttonWidth = std::max(
            1.0f, (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x) * 0.5f);
        if (paddedButton(yesLabel.c_str(), buttonWidth)) {
            client_.sendPromptReply(state.promptId, true);
            flightStartPending_ = false;
            flightStartStage_.clear();
        }
        ImGui::SameLine();
        if (paddedButton(noLabel.c_str(), buttonWidth)) {
            client_.sendPromptReply(state.promptId, false);
            flightStartPending_ = false;
            flightStartStage_.clear();
        }
    }

    ImGui::EndChild();
}

void BatcWindow::drawAppErrorPopup(const BatcClient::State& state)
{
    std::string title = state.fatalError ? "Error" : "Warning";
    title += "###BeyondATCAppError";
    if (state.appErrorActive) {
        ImGui::SetNextWindowSize(ImVec2(380.0f, 0.0f), ImGuiCond_Appearing);
        ImGui::OpenPopup(title.c_str());
    }

    if (!ImGui::BeginPopupModal(
            title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    if (!state.appErrorActive) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    ImGui::TextWrapped("%s", state.errorText.c_str());
    ImGui::Separator();
    const float buttonWidth = 100.0f;
    ImGui::SetCursorPosX(
        std::max(ImGui::GetStyle().WindowPadding.x,
                 (ImGui::GetWindowWidth() - buttonWidth) * 0.5f));
    if (ImGui::Button("OK", ImVec2(buttonWidth, 0.0f))) {
        client_.acknowledgeError();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void BatcWindow::drawRadioStatus(const BatcClient::State& state)
{
    const float height =
        radioStatusHeight(state, ImGui::GetContentRegionAvail().x);
    ImGui::BeginChild("##radio-status", ImVec2(0.0f, height), true);
    const float width = ImGui::GetContentRegionAvail().x;
    const float left = ImGui::GetCursorPosX();
    const float right = left + width;
    const float com2ColumnWidth = width * 0.46f;
    const float com2Start = right - com2ColumnWidth;
    const std::string com1 = com1StatusText(state);
    const std::string com2 = com2StatusText(state);

    const float labelY = ImGui::GetCursorPosY();
    ImGui::TextDisabled("COM1");
    const float valueY = labelY + ImGui::GetTextLineHeightWithSpacing();
    ImGui::SetCursorPosY(labelY);
    ImGui::SetCursorPosX(std::max(com2Start, right - ImGui::CalcTextSize("COM2").x));
    ImGui::TextDisabled("COM2");

    ImGui::SetCursorPosY(valueY);
    ImGui::SetCursorPosX(left);
    ImGui::PushTextWrapPos(left + width * 0.52f);
    ImGui::TextWrapped("%s", com1.c_str());
    ImGui::PopTextWrapPos();

    const float valueWidth =
        std::min(com2ColumnWidth, ImGui::CalcTextSize(com2.c_str()).x);
    ImGui::SetCursorPosY(valueY);
    ImGui::SetCursorPosX(std::max(com2Start, right - valueWidth));
    ImGui::PushTextWrapPos(right);
    ImGui::TextWrapped("%s", com2.c_str());
    ImGui::PopTextWrapPos();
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

    ImGui::Dummy(ImVec2(0.0f, ImGui::GetTextLineHeight() * 0.25f));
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
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                         ImGui::GetStyle().ItemSpacing.y);
    ImGui::TextColored(ImVec4(0.25f, 0.85f, 0.4f, 1.0f), "Connected");
    const std::string callsign =
        "Callsign: " +
        (state.callsign.empty()
             ? (state.shortCallsign.empty() ? "--" : state.shortCallsign)
             : state.callsign) +
        (!state.shortCallsign.empty() && !state.callsign.empty()
             ? " (" + state.shortCallsign + ")"
             : "");
    const float callsignWidth = ImGui::CalcTextSize(callsign.c_str()).x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(
        ImGui::GetCursorPosX(),
        ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - callsignWidth));
    ImGui::TextUnformatted(callsign.c_str());
    ImGui::Dummy(ImVec2(0.0f, ImGui::GetStyle().ItemSpacing.y));
    ImGui::Separator();

    const float spacing = ImGui::GetStyle().ItemSpacing.y;
    if (!state.promptId.empty()) {
        drawPromptBox(state);
        ImGui::Dummy(ImVec2(0.0f, spacing));
    }

    const ImVec2 content = ImGui::GetContentRegionAvail();
    const float radioHeight =
        radioStatusHeight(state, ImGui::GetContentRegionAvail().x);
    const float actionsHeight =
        actionsPanelHeight(state, content.x, showActionNumbers_);
    const float optionsHeight = footerOptionsHeight(content.x);
    const float bannerHeight = atisBannerHeight();
    const bool atis =
        (!state.com1Frequency.empty() && isAtisStation(state.com1Facility)) ||
        (!state.com2Frequency.empty() && isAtisStation(state.com2Label));
    const float footerHeight =
        spacing + radioHeight + spacing +
        (atis ? bannerHeight + spacing : 0.0f) +
        ImGui::GetTextLineHeight() + spacing +
        actionsHeight + spacing + optionsHeight + spacing;
    const float logHeight = std::max(1.0f, content.y - footerHeight);

    if (ImGui::BeginChild("##atc-log", ImVec2(0.0f, logHeight), true)) {
        if (state.log.size() != lastLogSize_) {
            scrollLogToBottom_ = true;
            lastLogSize_ = state.log.size();
        }
        bool firstVisibleMessage = true;
        for (const auto& message : state.log) {
            if (!state.showTraffic &&
                (message.type == "ATCTraffic" || message.type == "Traffic"))
                continue;
            if (!state.showCpdlc &&
                (message.type == "CPDLC_ATC" || message.type == "CPDLC_Pilot"))
                continue;
            if (!firstVisibleMessage)
                ImGui::Dummy(ImVec2(0.0f, 5.0f));
            firstVisibleMessage = false;
            const bool playerMessage =
                message.type == "Player" || message.type == "CPDLC_Pilot";
            std::string label = message.type;
            ImVec4 color = ImGui::GetStyle().Colors[ImGuiCol_Text];
            if (message.type == "Player") {
                label = "You";
                color = ImVec4(0.0f, 162.0f / 255.0f, 232.0f / 255.0f, 1.0f);
            } else if (message.type == "ATC" || message.type == "ATCTraffic") {
                label = "Controller";
                if (message.type == "ATC")
                    color = ImVec4(34.0f / 255.0f, 177.0f / 255.0f,
                                   76.0f / 255.0f, 1.0f);
            } else if (message.type == "Traffic") {
                color = ImVec4(0.78f, 0.78f, 0.78f, 1.0f);
            } else if (message.type == "CPDLC_ATC") {
                label = "CPDLC_IN";
                color = ImVec4(1.0f, 0.62f, 0.20f, 1.0f);
            } else if (message.type == "CPDLC_Pilot") {
                label = "CPDLC_OUT";
                color = ImVec4(1.0f, 0.62f, 0.20f, 1.0f);
            }

            const std::string rendered = "[" + label + "] " + message.text;
            if (playerMessage) {
                const float right = ImGui::GetWindowContentRegionMax().x;
                const float maxWidth = std::max(
                    1.0f, right - ImGui::GetStyle().WindowPadding.x);
                const ImVec2 textSize =
                    ImGui::CalcTextSize(rendered.c_str(), nullptr, false, maxWidth);
                ImGui::SetCursorPosX(std::max(
                    ImGui::GetStyle().WindowPadding.x, right - textSize.x));
            }
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x);
            ImGui::TextWrapped("%s", rendered.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        if (scrollLogToBottom_)
            ImGui::SetScrollHereY(1.0f);
        scrollLogToBottom_ = false;
    }
    ImGui::EndChild();

    drawRadioStatus(state);

    if (atis) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.20f, 0.48f, 0.22f, 1.0f));
        ImGui::BeginChild("##atis-banner", ImVec2(0.0f, bannerHeight), true);
        const float labelWidth = ImGui::CalcTextSize("ATIS Transmitting").x;
        ImGui::SetCursorPosX(
            std::max(ImGui::GetStyle().WindowPadding.x,
                     (ImGui::GetContentRegionAvail().x - labelWidth) * 0.5f));
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "ATIS Transmitting");
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    ImGui::TextDisabled("Pilot responses / Actions");
    if (ImGui::BeginChild("##actions", ImVec2(0.0f, actionsHeight), true)) {
        if (commsBusy(state)) {
            const std::string status = commsStatusText(state);
            const ImVec2 textSize = ImGui::CalcTextSize(status.c_str());
            const ImVec2 contentSize = ImGui::GetContentRegionAvail();
            const ImGuiStyle& style = ImGui::GetStyle();
            ImGui::SetCursorPos(ImVec2(
                style.WindowPadding.x +
                    std::max(0.0f, (contentSize.x - textSize.x) * 0.5f),
                style.WindowPadding.y +
                    std::max(0.0f, (contentSize.y - textSize.y) * 0.5f)));
            ImGui::TextUnformatted(status.c_str());
        } else if (state.actions.empty()) {
            ImGui::TextDisabled("No Actions");
        } else {
            const float availableWidth = ImGui::GetContentRegionAvail().x;
            const float verticalGap = actionVerticalGap();
            ImGui::Dummy(ImVec2(0.0f, verticalGap));
            float rowWidth = 0.0f;
            for (std::size_t i = 0; i < state.actions.size(); ++i) {
                const auto& action = state.actions[i];
                const bool numbered = showActionNumbers_ && i < 10;
                const float desiredWidth =
                    getActionButtonWidth(action, numbered);
                const float buttonWidthForRow =
                    std::min(desiredWidth, availableWidth);
                const bool startsNewRow =
                    rowWidth > 0.0f &&
                    rowWidth + ImGui::GetStyle().ItemSpacing.x +
                            buttonWidthForRow >
                        availableWidth;
                if (startsNewRow)
                    ImGui::Dummy(ImVec2(0.0f, verticalGap));
                const float buttonWidth =
                    positionWrappedButton(rowWidth, availableWidth, desiredWidth);
                const bool clicked = numbered
                                         ? numberedActionButton(
                                               action.c_str(), i, buttonWidth)
                                         : paddedButton(action.c_str(), buttonWidth);
                if (clicked)
                    client_.sendResponse(action);
                rowWidth += buttonWidth;
                showButtonTooltipIfTruncated(action, desiredWidth, buttonWidth);
            }
        }
    }
    ImGui::EndChild();
    drawFooterOptions(state);
}

void BatcWindow::drawFrequencies(const BatcClient::State& state)
{
    const float spacingY = ImGui::GetStyle().ItemSpacing.y;
    const float spacingX = ImGui::GetStyle().ItemSpacing.x;
    const float topSectionStartY = ImGui::GetCursorPosY() + spacingY;
    ImGui::SetCursorPosY(topSectionStartY);

    const std::string callsign =
        "Callsign: " +
        (state.callsign.empty()
             ? (state.shortCallsign.empty() ? "--" : state.shortCallsign)
             : state.callsign) +
        (!state.shortCallsign.empty() && !state.callsign.empty()
             ? " (" + state.shortCallsign + ")"
             : "");
    ImGui::TextUnformatted(callsign.c_str());
    ImGui::Dummy(ImVec2(0.0f, spacingY));

    auto isAirportFrequency = [](const BatcClient::Frequency& frequency) {
        return frequency.type != "Center" && frequency.type != "VFR" &&
               frequency.type != "None" && !frequency.airport.empty();
    };
    auto hasAirportFrequencies = [&](const std::string& airport) {
        return std::find_if(
                   state.frequencies.begin(), state.frequencies.end(),
                   [&](const BatcClient::Frequency& frequency) {
                       return isAirportFrequency(frequency) &&
                              frequency.airport == airport;
                   }) != state.frequencies.end();
    };
    if (selectedFrequencyAirport_.empty() ||
        (!hasAirportFrequencies(selectedFrequencyAirport_) &&
         selectedFrequencyAirport_ != state.progressFrom &&
         selectedFrequencyAirport_ != state.progressTo)) {
        selectedFrequencyAirport_ =
            hasAirportFrequencies(state.progressFrom)
                ? state.progressFrom
                : (hasAirportFrequencies(state.progressTo)
                       ? state.progressTo
                       : std::string{});
        if (selectedFrequencyAirport_.empty()) {
            for (const auto& frequency : state.frequencies) {
                if (isAirportFrequency(frequency)) {
                    selectedFrequencyAirport_ = frequency.airport;
                    break;
                }
            }
        }
    }
    const std::string selectedAirport = selectedFrequencyAirport_;
    std::string selectedName;
    for (const auto& frequency : state.frequencies) {
        if (isAirportFrequency(frequency) &&
            frequency.airport == selectedAirport) {
            selectedName = frequency.airportName;
            break;
        }
    }

    const std::string header =
        (!selectedAirport.empty() || !selectedName.empty())
            ? selectedAirport + (selectedName.empty() ? "" : " - " + selectedName)
            : "No airport facility selected";

    const bool hasAirportSwitch =
        !state.progressFrom.empty() && !state.progressTo.empty() &&
        state.progressFrom != state.progressTo;

    float departureWidth = 0.0f;
    float arrivalWidth = 0.0f;
    float buttonsStart = 0.0f;
    bool buttonsOnHeaderLine = false;

    if (hasAirportSwitch) {
        departureWidth = getButtonWidth(state.progressFrom);
        arrivalWidth = getButtonWidth(state.progressTo);
        const float buttonGroupWidth = departureWidth + spacingX + arrivalWidth;
        const float contentRight = ImGui::GetWindowContentRegionMax().x;
        buttonsStart = std::max(
            ImGui::GetStyle().WindowPadding.x, contentRight - buttonGroupWidth);
        const float maxHeaderWidth = std::max(1.0f, buttonsStart - spacingX - ImGui::GetCursorPosX());
        buttonsOnHeaderLine =
            ImGui::CalcTextSize(header.c_str()).x <= maxHeaderWidth;
    }

    ImGui::TextColored(ImVec4(0.55f, 0.78f, 1.0f, 1.0f), "%s", header.c_str());
    float sectionBottomY = ImGui::GetCursorPosY();

    if (hasAirportSwitch) {
        const float btnHeight = paddedButtonHeight();
        float buttonsY = sectionBottomY;
        if (buttonsOnHeaderLine) {
            const float blockHeight = sectionBottomY - topSectionStartY - spacingY;
            buttonsY = topSectionStartY + std::max(0.0f, (blockHeight - btnHeight) * 0.5f);
        }

        ImGui::SetCursorPos(ImVec2(buttonsStart, buttonsY));

        auto airportButton = [&](const std::string& airport, float width) {
            const bool selected = selectedAirport == airport;
            const ImVec4 buttonColor =
                selected ? ImVec4(0.69f, 0.32f, 0.78f, 1.0f)
                         : ImVec4(0.52f, 0.25f, 0.63f, 1.0f);
            ImGui::PushID(airport.c_str());
            ImGui::PushStyleColor(ImGuiCol_Button, buttonColor);
            ImGui::PushStyleColor(
                ImGuiCol_ButtonHovered,
                ImVec4(std::min(1.0f, buttonColor.x + 0.10f),
                       std::min(1.0f, buttonColor.y + 0.10f),
                       std::min(1.0f, buttonColor.z + 0.10f), 1.0f));
            ImGui::PushStyleColor(
                ImGuiCol_ButtonActive,
                ImVec4(std::max(0.0f, buttonColor.x - 0.08f),
                       std::max(0.0f, buttonColor.y - 0.08f),
                       std::max(0.0f, buttonColor.z - 0.08f), 1.0f));
            const bool clicked = paddedButton(airport.c_str(), width);
            ImGui::PopStyleColor(3);
            ImGui::PopID();
            if (clicked)
                selectedFrequencyAirport_ = airport;
        };
        airportButton(state.progressFrom, departureWidth);
        ImGui::SameLine();
        airportButton(state.progressTo, arrivalWidth);

        sectionBottomY = std::max(sectionBottomY, buttonsY + btnHeight + spacingY);
    }

    ImGui::SetCursorPosY(sectionBottomY);
    ImGui::Separator();

    const ImGuiStyle& style = ImGui::GetStyle();
    const float radioFooterHeight =
        radioStatusHeight(state, ImGui::GetContentRegionAvail().x) +
        style.ItemSpacing.y * 2.0f + versionFooterReservation();
    const float available =
        ImGui::GetContentRegionAvail().y - radioFooterHeight;
    if (ImGui::BeginChild("##frequency-list",
                          ImVec2(0.0f, std::max(1.0f, available)), true)) {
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
            if (title == "ApproachDeparture") {
                title = entries.front()->approachDepartureLabel.empty()
                            ? "TRACON"
                            : entries.front()->approachDepartureLabel;
            }
            if (title == "FlightService") title = "FSS";
            if (title == "AWOS") title = "AWOS";

            std::string datisText;
            if (title == "ATIS") {
                const auto datis = state.datis.find(selectedAirport);
                if (datis != state.datis.end())
                    datisText = datis->second;
            }

            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.16f, 0.22f, 1.0f));
            const ImGuiStyle& style = ImGui::GetStyle();
            const float childWidth = ImGui::GetContentRegionAvail().x;
            const float wrappedWidth =
                std::max(1.0f, childWidth - style.WindowPadding.x * 2.0f);
            float categoryHeight =
                style.WindowPadding.y * 2.0f + 2.0f + style.ItemSpacing.y +
                ImGui::GetTextLineHeightWithSpacing() +
                static_cast<float>(entries.size()) *
                    (paddedButtonHeight() + style.ItemSpacing.y);
            if (!datisText.empty()) {
                categoryHeight += style.ItemSpacing.y * 3.0f +
                                  wrappedTextHeight(datisText, wrappedWidth);
            }
            if (ImGui::BeginChild(category, ImVec2(0.0f, categoryHeight), true)) {
                ImGui::TextDisabled("%s", title.c_str());
                for (const auto* frequency : entries) {
                    const std::string base = frequency->frequency +
                                             (!frequency->cpdlcLogonCode.empty()
                                                  ? " [" + frequency->cpdlcLogonCode + "]"
                                                  : "");
                    ImGui::PushID(frequency->frequency.c_str());
                    if (paddedButton(base.c_str()))
                        client_.setCom1Frequency(frequency->frequency);
                    ImGui::SameLine();
                    if (paddedButton("COM2"))
                        client_.setCom2Frequency(frequency->frequency);
                    if (!frequency->runways.empty()) {
                        ImGui::SameLine();
                        ImGui::TextDisabled("Runway %s",
                                            frequency->runways.c_str());
                    }
                    ImGui::PopID();
                }

                if (!datisText.empty()) {
                    ImGui::Separator();
                    ImGui::TextWrapped("%s", datisText.c_str());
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
            const std::string label =
                frequency->name.empty() ? "VFR Service" : frequency->name;
            if (paddedButton(label.c_str()))
                client_.setCom1Frequency(frequency->frequency);
        }
        if (!center.empty()) {
            ImGui::TextDisabled("Center");
            for (const auto* frequency : center) {
                if (paddedButton(frequency->frequency.c_str()))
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

    const float sectionSpacing = ImGui::GetTextLineHeightWithSpacing();
    ImGui::Dummy(ImVec2(0.0f, sectionSpacing));
    ImGui::TextDisabled("Voice Volume");
    const float percentageWidth =
        ImGui::CalcTextSize("100%").x + ImGui::GetStyle().FramePadding.x;
    const float sliderWidth =
        std::max(1.0f, ImGui::GetContentRegionAvail().x - percentageWidth -
                           ImGui::GetStyle().ItemInnerSpacing.x -
                           ImGui::GetStyle().FramePadding.x);
    ImGui::SetNextItemWidth(sliderWidth);
    if (ImGui::SliderInt("##voice-volume", &voiceVolumeDraft_, 0, 100,
                          "%d%%")) {
        voiceVolumeInitialized_ = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        client_.setVoiceVolume(voiceVolumeDraft_);
    }
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
    ImGui::Text("%d%%", voiceVolumeDraft_);

    ImGui::Dummy(ImVec2(0.0f, sectionSpacing));
    ImGui::TextDisabled("Premium Characters");
    if (state.premiumCharactersMax > 0) {
        const float fraction = std::max(0.0f,
            std::min(1.0f,
                     static_cast<float>(state.premiumCharactersRemaining) /
                         static_cast<float>(state.premiumCharactersMax)));
        ImGui::ProgressBar(fraction, ImVec2(-1.0f, ImGui::GetFrameHeight()),
                           state.premiumCharactersRemaining == 0
                               ? "None"
                               : "");
        ImGui::Text("%d / %d remaining",
                    state.premiumCharactersRemaining,
                    state.premiumCharactersMax);
    } else {
        ImGui::TextDisabled("Premium character balance unavailable");
    }

    ImGui::Dummy(ImVec2(0.0f, sectionSpacing));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    ImGui::TextDisabled("Show action hotkey numbers");
    ImGui::Dummy(ImVec2(0.0f, ImGui::GetStyle().ItemSpacing.y));
    float rowWidth = 0.0f;
    if (drawToggleSwitch("show-action-numbers",
                         "",
                         showActionNumbers_, rowWidth,
                         ImGui::GetContentRegionAvail().x)) {
        showActionNumbers_ = !showActionNumbers_;
        saveActionNumberPreference(showActionNumbers_);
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
        if (paddedButton(label.c_str(), buttonWidth)) {
            if (com2)
                client_.setCom2Frequency(frequency.frequency);
            else
                client_.setCom1Frequency(frequency.frequency);
        }
        rowWidth += buttonWidth;
        showButtonTooltipIfTruncated(label, desiredWidth, buttonWidth);
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
    }
}
