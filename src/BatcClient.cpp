#include "BatcClient.h"

#include <algorithm>
#include <utility>

#include <IXWebSocket.h>
#include <nlohmann/json.hpp>

namespace {
using json = nlohmann::json;
using Clock = std::chrono::steady_clock;

constexpr auto kReconnectDelay = std::chrono::seconds(2);
constexpr auto kConnectTimeout = std::chrono::seconds(8);
constexpr auto kPingInterval = std::chrono::seconds(20);
constexpr auto kDeadPeerTimeout = std::chrono::seconds(60);
constexpr auto kSettingsRequestInterval = std::chrono::seconds(3);
constexpr auto kFrequenciesRequestInterval = std::chrono::seconds(3);
constexpr auto kPeriodicFrequencyRefreshInterval = std::chrono::seconds(10);
constexpr std::size_t kMaxLogMessages = 500;

bool startsWith(const std::string& text, const char* prefix)
{
    return text.compare(0, std::char_traits<char>::length(prefix), prefix) == 0;
}

bool jsonTruthy(const json& value)
{
    if (value.is_null())
        return false;
    if (value.is_boolean())
        return value.get<bool>();
    if (value.is_number())
        return value.get<double>() != 0.0;
    if (value.is_string())
        return !value.get<std::string>().empty();
    return true;
}

bool jsonBool(const json& object, const char* key, bool defaultValue = false)
{
    const auto it = object.find(key);
    return it == object.end() ? defaultValue : jsonTruthy(*it);
}

std::string payloadAfter(const std::string& frame, const char* prefix,
                         bool trimLeadingSpace = true)
{
    std::string payload = frame.substr(std::char_traits<char>::length(prefix));
    if (trimLeadingSpace && !payload.empty() && payload.front() == ' ')
        payload.erase(payload.begin());
    return payload;
}

std::string stringValue(const json& object, const char* key)
{
    const auto it = object.find(key);
    if (it == object.end() || it->is_null())
        return {};
    if (it->is_string())
        return it->get<std::string>();
    return it->dump();
}

int integerValue(const json& object, const char* key, int defaultValue)
{
    const auto it = object.find(key);
    if (it == object.end() || it->is_null())
        return defaultValue;
    if (it->is_number_integer())
        return it->get<int>();
    if (it->is_number_unsigned())
        return it->get<int>();
    if (it->is_number_float())
        return static_cast<int>(it->get<double>());
    if (it->is_string()) {
        try {
            return std::stoi(it->get<std::string>());
        } catch (...) {
            return defaultValue;
        }
    }
    return defaultValue;
}

std::vector<std::string> splitActions(std::string payload)
{
    if (payload.size() >= 2)
        payload = payload.substr(1, payload.size() - 2);
    else
        payload.clear();

    const std::string separator = payload.find("\xC2\xAC") != std::string::npos
                                      ? "\xC2\xAC"
                                      : ",";
    std::vector<std::string> actions;
    std::size_t start = 0;
    while (start <= payload.size()) {
        const auto end = payload.find(separator, start);
        std::string item = payload.substr(
            start, end == std::string::npos ? std::string::npos : end - start);
        const auto first = item.find_first_not_of(" \t\r\n");
        if (first != std::string::npos) {
            const auto last = item.find_last_not_of(" \t\r\n");
            actions.push_back(item.substr(first, last - first + 1));
        }
        if (end == std::string::npos)
            break;
        start = end + separator.size();
    }
    return actions;
}
} // namespace

BatcClient::~BatcClient()
{
    stop();
    join();
}

void BatcClient::start()
{
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true))
        return;
    if (worker_.joinable())
        worker_.join();

    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.connected = false;
        state_.pongReceived = false;
        settingsReceived_ = false;
        incomingFrames_.clear();
        outgoingCommands_.clear();
        pendingDatis_.clear();
    }
    worker_ = std::thread(&BatcClient::run, this);
}

void BatcClient::stop()
{
    running_.store(false);
    condition_.notify_all();
}

void BatcClient::join()
{
    if (worker_.joinable())
        worker_.join();
}

BatcClient::State BatcClient::snapshot() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void BatcClient::requestAtcLog()
{
    enqueueCommand("atc_log");
}

void BatcClient::requestFrequencies()
{
    enqueueCommand("frequencies");
}

void BatcClient::requestDatis()
{
    enqueueCommand("datis");
}

void BatcClient::setAutoTune(bool enabled)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.autoTune = enabled;
        outgoingCommands_.push_back(std::string("set_autotune: ") +
                                    (enabled ? "true" : "false"));
    }
    condition_.notify_one();
}

void BatcClient::setAutoRespond(bool enabled)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.autoRespond = enabled;
        outgoingCommands_.push_back(std::string("set_autorespond: ") +
                                    (enabled ? "true" : "false"));
    }
    condition_.notify_one();
}

void BatcClient::setShowTraffic(bool enabled)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_.showTraffic == enabled)
            return;
        state_.showTraffic = enabled;
        state_.log.clear();
        outgoingCommands_.push_back("atc_log");
    }
    condition_.notify_one();
}

void BatcClient::setShowCpdlc(bool enabled)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_.showCpdlc == enabled)
            return;
        state_.showCpdlc = enabled;
        state_.log.clear();
        outgoingCommands_.push_back("atc_log");
    }
    condition_.notify_one();
}

void BatcClient::setVoiceVolume(int volume)
{
    volume = std::max(0, std::min(100, volume));
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.voiceVolume = volume;
        const std::string payload =
            json{{"key", "voiceVolume"}, {"value", volume}}.dump();
        outgoingCommands_.push_back("set_setting: " + payload);
    }
    condition_.notify_one();
}

void BatcClient::startFlight(const std::string& mode)
{
    enqueueCommand("start_flight: " + mode);
}

void BatcClient::acknowledgeError()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.appErrorActive = false;
        state_.errorText.clear();
        state_.fatalError = false;
        if (state_.connected)
            outgoingCommands_.push_back("ack_error");
    }
    condition_.notify_one();
}

void BatcClient::startTurnaround()
{
    enqueueCommand("turnaround");
}

void BatcClient::quitToMenu()
{
    enqueueCommand("quit_to_menu");
}

void BatcClient::sendResponse(const std::string& response)
{
    sendAction(response);
}

bool BatcClient::sendResponseByIndex(std::size_t index)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const bool actionsBusy =
            state_.commsMode != "ready" && state_.commsMode != "traffic";
        if (!state_.connected || index >= state_.actions.size() || actionsBusy)
            return false;

        outgoingCommands_.push_back("set_action: " + state_.actions[index]);
    }
    condition_.notify_one();
    return true;
}

void BatcClient::sendPromptReply(const std::string& promptId, bool accepted)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        outgoingCommands_.push_back(
            "prompt_reply:" + promptId + (accepted ? ":yes" : ":no"));
        clearPromptState();
    }
    condition_.notify_one();
}

void BatcClient::setCom1Frequency(const std::string& frequency)
{
    enqueueCommand("set_frequency: " + frequency);
}

void BatcClient::setCom2Frequency(const std::string& frequency)
{
    enqueueCommand("set_frequency_com2: " + frequency);
}

void BatcClient::sendAction(const std::string& action)
{
    enqueueCommand("set_action: " + action);
}

void BatcClient::enqueueCommand(std::string command)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        outgoingCommands_.push_back(std::move(command));
    }
    condition_.notify_one();
}

void BatcClient::setConnected(bool connected)
{
    std::lock_guard<std::mutex> lock(mutex_);
    state_.connected = connected;
    if (!connected) {
        frequenciesReceived_ = false;
        loadReadySynchronized_ = false;
        clearPromptState();
        if (state_.appErrorActive && !state_.fatalError) {
            state_.appErrorActive = false;
            state_.errorText.clear();
        }
    }
}

void BatcClient::clearPromptState()
{
    state_.promptId.clear();
    state_.promptTitle.clear();
    state_.promptText.clear();
    state_.promptYesLabel.clear();
    state_.promptNoLabel.clear();
}

void BatcClient::queueFrequencyRefresh(bool includeDatis)
{
    outgoingCommands_.push_back("frequencies");
    if (includeDatis)
        outgoingCommands_.push_back("datis");
    lastFrequenciesRequest_ = Clock::now();
    lastPeriodicFrequencyRefresh_ = lastFrequenciesRequest_;
}

void BatcClient::run()
{
    std::size_t hostIndex = 0;
    while (running_.load()) {
        const std::string host = hostIndex == 0 ? "127.0.0.1" : "localhost";
        hostIndex = 1 - hostIndex;

        ix::WebSocket socket;
        socket.setUrl("ws://" + host + ":41716");
        socket.setPingInterval(0);
        socket.setOnMessageCallback([this](const ix::WebSocketMessagePtr& message) {
            if (message->type == ix::WebSocketMessageType::Open) {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    state_.connected = true;
                    state_.pongReceived = false;
                    state_.lastPongAt = {};
                    state_.com1Facility = "No Station Tuned";
                    state_.com1Frequency.clear();
                    settingsReceived_ = false;
                    frequenciesReceived_ = false;
                    loadReadySynchronized_ = false;
                    lastInbound_ = Clock::now();
                    lastSettingsRequest_ = lastInbound_;
                    lastFrequenciesRequest_ = lastInbound_;
                    lastPeriodicFrequencyRefresh_ = lastInbound_;
                    outgoingCommands_.push_back("atc_log");
                    outgoingCommands_.push_back("datis");
                    outgoingCommands_.push_back("frequencies");
                    outgoingCommands_.push_back("settings");
                }
                condition_.notify_one();
            } else if (message->type == ix::WebSocketMessageType::Message) {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    incomingFrames_.push_back(message->str);
                    lastInbound_ = Clock::now();
                    if (startsWith(message->str, "Pong:")) {
                        state_.pongReceived = true;
                        state_.lastPongAt = lastInbound_;
                    }
                }
                condition_.notify_one();
            } else if (message->type == ix::WebSocketMessageType::Close) {
                setConnected(false);
                condition_.notify_one();
            }
        });

        socket.start();
        const auto connectStarted = Clock::now();
        auto nextPing = connectStarted + kPingInterval;
        bool wasConnected = false;
        while (running_.load()) {
            std::deque<std::string> commands;
            std::deque<std::string> frames;
            const auto now = Clock::now();
            bool connected = false;
            bool shouldPing = false;
            bool shouldReconnect = false;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                condition_.wait_for(lock, std::chrono::milliseconds(50), [this] {
                    return !running_.load() || !incomingFrames_.empty() ||
                           (state_.connected && !outgoingCommands_.empty());
                });
                if (!running_.load())
                    break;
                if (state_.connected)
                    commands.swap(outgoingCommands_);
                frames.swap(incomingFrames_);
                connected = state_.connected;
                if (connected && !wasConnected) {
                    wasConnected = true;
                    nextPing = Clock::now() + kPingInterval;
                }
                if (!connected && !wasConnected &&
                    Clock::now() - connectStarted >= kConnectTimeout)
                    shouldReconnect = true;
                if (connected && Clock::now() >= nextPing) {
                    shouldPing = true;
                    nextPing = Clock::now() + kPingInterval;
                }
                if (connected && state_.pongReceived &&
                    Clock::now() - lastInbound_ >= kDeadPeerTimeout)
                    shouldReconnect = true;
                const auto requestTime = Clock::now();
                if (connected && !settingsReceived_ &&
                    requestTime - lastSettingsRequest_ >= kSettingsRequestInterval) {
                    commands.push_back("settings");
                    lastSettingsRequest_ = requestTime;
                }
                if (connected && !frequenciesReceived_ &&
                    requestTime - lastFrequenciesRequest_ >= kFrequenciesRequestInterval) {
                    commands.push_back("frequencies");
                    commands.push_back("datis");
                    lastFrequenciesRequest_ = requestTime;
                } else if (connected && state_.loadStage == "ready" &&
                           requestTime - lastPeriodicFrequencyRefresh_ >=
                               kPeriodicFrequencyRefreshInterval) {
                    commands.push_back("frequencies");
                    commands.push_back("datis");
                    lastFrequenciesRequest_ = requestTime;
                    lastPeriodicFrequencyRefresh_ = requestTime;
                }
            }

            for (const auto& frame : frames)
                processIncoming(frame);

            if (connected) {
                for (const auto& command : commands)
                    socket.sendText(command);
                if (shouldPing)
                    socket.sendText("ping");
            }

            if (shouldReconnect || socket.getReadyState() == ix::ReadyState::Closed)
                break;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            state_.connected = false;
            frequenciesReceived_ = false;
            loadReadySynchronized_ = false;
            clearPromptState();
        }
        socket.stop();
        if (running_.load()) {
            std::unique_lock<std::mutex> lock(mutex_);
            condition_.wait_for(lock, kReconnectDelay, [this] {
                return !running_.load();
            });
        }
    }
}

void BatcClient::processIncoming(const std::string& frame)
{
    std::lock_guard<std::mutex> lock(mutex_);

    auto addLog = [this, &frame](const std::string& type, const std::string& prefix) {
        LogMessage message;
        message.type = type;
        message.text = payloadAfter(frame, prefix.c_str());
        state_.log.push_back(std::move(message));
        if (state_.log.size() > kMaxLogMessages)
            state_.log.erase(state_.log.begin());
    };

    if (startsWith(frame, "ATC:")) {
        addLog("ATC", "ATC:");
        queueFrequencyRefresh(true);
    } else if (startsWith(frame, "ATCTraffic:")) {
        addLog("ATCTraffic", "ATCTraffic:");
    } else if (startsWith(frame, "Player:")) {
        addLog("Player", "Player:");
    } else if (startsWith(frame, "Traffic:")) {
        addLog("Traffic", "Traffic:");
    } else if (startsWith(frame, "CPDLC_ATC:")) {
        addLog("CPDLC_ATC", "CPDLC_ATC:");
    } else if (startsWith(frame, "CPDLC_Pilot:")) {
        addLog("CPDLC_Pilot", "CPDLC_Pilot:");
    } else if (startsWith(frame, "Facility:") || startsWith(frame, "COM1:")) {
        const std::string previousFacility = state_.com1Facility;
        const auto value = startsWith(frame, "Facility:")
                               ? payloadAfter(frame, "Facility:")
                               : payloadAfter(frame, "COM1:");
        const auto separator = value.find('|');
        state_.com1Facility = value.substr(0, separator);
        state_.com1Frequency =
            separator == std::string::npos ? std::string{} : value.substr(separator + 1);
        while (!state_.com1Frequency.empty() &&
               (state_.com1Frequency.front() == ' ' ||
                state_.com1Frequency.front() == '\t' ||
                state_.com1Frequency.front() == '\r' ||
                state_.com1Frequency.front() == '\n'))
            state_.com1Frequency.erase(state_.com1Frequency.begin());
        while (!state_.com1Frequency.empty() &&
               (state_.com1Frequency.back() == ' ' ||
                state_.com1Frequency.back() == '\t' ||
                state_.com1Frequency.back() == '\r' ||
                state_.com1Frequency.back() == '\n'))
            state_.com1Frequency.pop_back();
        if (startsWith(frame, "Facility:") &&
            state_.com1Facility != previousFacility)
            queueFrequencyRefresh(true);
    } else if (startsWith(frame, "Frequencies:")) {
        std::string payload = payloadAfter(frame, "Frequencies:");
        std::size_t pos = 0;
        while ((pos = payload.find(",]", pos)) != std::string::npos)
            payload.replace(pos, 2, "]");
        try {
            const auto entries = json::parse(payload);
            if (!entries.is_array()) {
                state_.lastProtocolError = "Frequencies payload is not an array";
                return;
            }
            std::vector<Frequency> frequencies;
            for (const auto& entry : entries) {
                if (!entry.is_object())
                    continue;
                Frequency frequency;
                frequency.type = stringValue(entry, "type");
                frequency.airport = stringValue(entry, "airport");
                frequency.airportName = stringValue(entry, "airportName");
                frequency.frequency = stringValue(entry, "frequency");
                frequency.cpdlcLogonCode = stringValue(entry, "cpdlcLogonCode");
                frequency.runways = stringValue(entry, "runways");
                frequency.stationType = stringValue(entry, "stationType");
                frequency.approachDepartureLabel =
                    stringValue(entry, "approachDepartureLabel");
                frequency.name = stringValue(entry, "name");
                frequencies.push_back(std::move(frequency));
            }
            state_.frequencies = std::move(frequencies);
            frequenciesReceived_ = true;
        } catch (const json::exception& error) {
            state_.lastProtocolError = error.what();
        }
    } else if (startsWith(frame, "Actions:")) {
        state_.actions = splitActions(payloadAfter(frame, "Actions:"));
    } else if (startsWith(frame, "AutoTune:")) {
        state_.autoTune = payloadAfter(frame, "AutoTune:") == "true";
    } else if (startsWith(frame, "AutoRespond:")) {
        state_.autoRespond = payloadAfter(frame, "AutoRespond:") == "true";
    } else if (startsWith(frame, "RadioMute:")) {
        try {
            const auto value = json::parse(payloadAfter(frame, "RadioMute:"));
            state_.com1Muted = jsonBool(value, "com1");
            state_.com2Muted = jsonBool(value, "com2");
        } catch (const json::exception& error) {
            state_.lastProtocolError = error.what();
        }
    } else if (startsWith(frame, "CommsState:")) {
        try {
            const auto value = json::parse(payloadAfter(frame, "CommsState:"));
            state_.commsMode = value.value("mode", std::string("ready"));
            state_.commsText = value.value("text", std::string{});
        } catch (const json::exception& error) {
            state_.lastProtocolError = error.what();
        }
    } else if (startsWith(frame, "DATIS:")) {
        const auto value = payloadAfter(frame, "DATIS:");
        const auto first = value.find('|');
        const auto second =
            first == std::string::npos ? std::string::npos : value.find('|', first + 1);
        const std::string icao = value.substr(0, first);
        const std::string letter =
            first == std::string::npos
                ? std::string{}
                : value.substr(first + 1,
                               second == std::string::npos ? std::string::npos
                                                           : second - first - 1);
        const std::string atis =
            second == std::string::npos ? std::string{} : value.substr(second + 1);
        pendingDatis_.emplace_back(icao, letter + "\n" + atis);
    } else if (startsWith(frame, "DATIS_END:")) {
        state_.datis.clear();
        for (const auto& entry : pendingDatis_) {
            if (!entry.first.empty())
                state_.datis[entry.first] = entry.second;
        }
        pendingDatis_.clear();
    } else if (startsWith(frame, "InfoBoxes:")) {
        try {
            const auto payload = payloadAfter(frame, "InfoBoxes:");
            const auto entries =
                payload.find_first_not_of(" \t\r\n") == std::string::npos
                    ? json::array()
                    : json::parse(payload);
            if (entries.is_array()) {
                state_.infoBoxes.clear();
                for (const auto& entry : entries) {
                    if (!entry.is_object())
                        continue;
                    state_.infoBoxes.push_back(
                        {stringValue(entry, "title"), stringValue(entry, "info")});
                }
            }
        } catch (const json::exception& error) {
            state_.lastProtocolError = error.what();
        }
    } else if (startsWith(frame, "Com2:") || startsWith(frame, "COM2:")) {
        const auto prefix = startsWith(frame, "COM2:") ? "COM2:" : "Com2:";
        const auto payload = payloadAfter(frame, prefix);
        if (payload.empty()) {
            state_.com2Label.clear();
            state_.com2Frequency.clear();
            state_.com2Monitor = false;
            return;
        }
        try {
            const auto value = json::parse(payload);
            state_.com2Label = stringValue(value, "label");
            state_.com2Frequency = stringValue(value, "frequency");
            state_.com2Monitor = jsonBool(value, "monitor");
        } catch (const json::exception& error) {
            state_.lastProtocolError = error.what();
            state_.com2Label.clear();
            state_.com2Frequency.clear();
            state_.com2Monitor = false;
        }
    } else if (startsWith(frame, "Settings:")) {
        try {
            const auto value = json::parse(payloadAfter(frame, "Settings:"));
            if (value.is_object()) {
                state_.voiceVolume =
                    std::max(0, std::min(100, integerValue(value, "voiceVolume",
                                                           state_.voiceVolume)));
                state_.premiumCharactersMax =
                    std::max(0, integerValue(value, "premiumUnitsMax",
                                             state_.premiumCharactersMax));
                state_.premiumCharactersRemaining =
                    std::max(0, integerValue(value, "premiumUnits",
                                             state_.premiumCharactersRemaining));
                settingsReceived_ = true;
            }
        } catch (const json::exception& error) {
            state_.lastProtocolError = error.what();
        }
    } else if (startsWith(frame, "Wipe:")) {
        state_.log.clear();
        state_.frequencies.clear();
        state_.actions.clear();
        state_.com1Facility = "No Station Tuned";
        state_.com1Frequency.clear();
        state_.com2Label.clear();
        state_.com2Frequency.clear();
        state_.callsign.clear();
        state_.shortCallsign.clear();
        state_.commsMode = "ready";
        state_.commsText.clear();
        state_.vfrAvailable = false;
        state_.loadStage = "loading";
        loadReadySynchronized_ = false;
        state_.loadText = "Loading Flight...";
        state_.loadProgress = -1.0;
        state_.progressFrom.clear();
        state_.progressTo.clear();
        state_.progressPercent = -1.0;
        clearPromptState();
        pendingDatis_.clear();
        state_.datis.clear();
    } else if (startsWith(frame, "LoadState:") || startsWith(frame, "Loading:")) {
        try {
            const auto value = startsWith(frame, "LoadState:")
                                   ? json::parse(payloadAfter(frame, "LoadState:"))
                                   : json::parse(payloadAfter(frame, "Loading:"));
            const std::string previousStage = state_.loadStage;
            state_.loadStage = value.value("stage", std::string("ready"));
            state_.loadText = value.value("text", std::string{});
            state_.loadProgress = value.value("pct", -1.0);
            state_.vfrAvailable = jsonBool(value, "vfr");
            state_.loggedIn = jsonBool(value, "loggedIn", true);
            if (value.contains("premiumUnitsMax"))
                state_.premiumCharactersMax =
                    std::max(0, integerValue(value, "premiumUnitsMax",
                                             state_.premiumCharactersMax));
            if (value.contains("premiumUnits"))
                state_.premiumCharactersRemaining =
                    std::max(0, integerValue(value, "premiumUnits",
                                             state_.premiumCharactersRemaining));
            if (state_.loadStage == "ready") {
                if (previousStage != "ready" || !loadReadySynchronized_) {
                    queueFrequencyRefresh(true);
                    outgoingCommands_.push_back("settings");
                    lastSettingsRequest_ = Clock::now();
                }
                loadReadySynchronized_ = true;
            } else {
                loadReadySynchronized_ = false;
            }
        } catch (const json::exception& error) {
            state_.lastProtocolError = error.what();
            state_.loadStage = "ready";
            state_.loadText.clear();
            state_.loadProgress = -1.0;
        }
    } else if (startsWith(frame, "AppError:") || startsWith(frame, "Error:")) {
        const auto payload = startsWith(frame, "AppError:")
                                 ? payloadAfter(frame, "AppError:")
                                 : payloadAfter(frame, "Error:");
        if (payload.empty()) {
            state_.appErrorActive = false;
            state_.errorText.clear();
            state_.fatalError = false;
        } else {
            try {
                const auto value = json::parse(payload);
                state_.appErrorActive = true;
                state_.errorText = stringValue(value, "text");
                state_.fatalError = jsonBool(value, "fatal");
            } catch (const json::exception& error) {
                state_.lastProtocolError = error.what();
                state_.appErrorActive = false;
                state_.errorText.clear();
                state_.fatalError = false;
            }
        }
    } else if (startsWith(frame, "Callsign:")) {
        const auto payload = payloadAfter(frame, "Callsign:");
        if (payload.empty()) {
            state_.callsign.clear();
            state_.shortCallsign.clear();
        } else {
            try {
                const auto value = json::parse(payload);
                state_.callsign = stringValue(value, "full");
                state_.shortCallsign = stringValue(value, "shortForm");
            } catch (const json::exception& error) {
                state_.lastProtocolError = error.what();
                state_.callsign.clear();
                state_.shortCallsign.clear();
            }
        }
    } else if (startsWith(frame, "Prompt:")) {
        const auto payload = payloadAfter(frame, "Prompt:");
        if (payload.empty()) {
            clearPromptState();
        } else {
            try {
                const auto value = json::parse(payload);
                if (!value.is_object()) {
                    clearPromptState();
                    return;
                }
                state_.promptId = stringValue(value, "id");
                if (state_.promptId.empty()) {
                    clearPromptState();
                    return;
                }
                state_.promptTitle = value.value("title", std::string("BeyondATC"));
                state_.promptText = value.value("text", std::string{});
                state_.promptYesLabel = value.value("yesLabel", std::string("Yes"));
                state_.promptNoLabel = value.value("noLabel", std::string("No"));
            } catch (const json::exception& error) {
                state_.lastProtocolError = error.what();
                clearPromptState();
            }
        }
    } else if (startsWith(frame, "Progress:")) {
        const auto payload = payloadAfter(frame, "Progress:");
        if (payload.empty()) {
            state_.progressFrom.clear();
            state_.progressTo.clear();
            state_.progressPercent = -1.0;
        } else {
            try {
                const auto value = json::parse(payload);
                state_.progressPercent = value.value("pct", -1.0);
                state_.progressFrom = value.value("from", std::string{});
                state_.progressTo = value.value("to", std::string{});
            } catch (const json::exception& error) {
                state_.lastProtocolError = error.what();
                state_.progressPercent = -1.0;
            }
        }
    } else if (startsWith(frame, "Pong:")) {
        state_.pongReceived = true;
        state_.lastPongAt = Clock::now();
    }
    // HideActions, CPDLCCode, QueuedAction, ToolbarVersion, and Donut are
    // intentionally ignored as in the source toolbar's protocol consumer.
}
