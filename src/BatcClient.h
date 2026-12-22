#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json_fwd.hpp>

class BatcClient {
public:
    struct LogMessage {
        std::string type;
        std::string text;
    };

    struct Frequency {
        std::string type;
        std::string airport;
        std::string airportName;
        std::string frequency;
        std::string cpdlcLogonCode;
        std::string runways;
        std::string stationType;
        std::string approachDepartureLabel;
        std::string name;
    };

    struct InfoBox {
        std::string title;
        std::string info;
    };

    struct State {
        bool connected = false;
        bool pongReceived = false;
        std::chrono::steady_clock::time_point lastPongAt{};
        bool autoTune = false;
        bool autoRespond = false;
        bool showTraffic = true;
        bool showCpdlc = true;
        int voiceVolume = 100;
        int premiumCharactersRemaining = 0;
        int premiumCharactersMax = 0;
        std::string com1Facility;
        std::string com1Frequency;
        std::string com2Label;
        std::string com2Frequency;
        bool com2Monitor = false;
        bool com1Muted = false;
        bool com2Muted = false;
        std::string callsign;
        std::string shortCallsign;
        std::string loadStage = "ready";
        std::string loadText;
        double loadProgress = -1.0;
        bool vfrAvailable = false;
        bool loggedIn = true;
        bool appErrorActive = false;
        std::string errorText;
        bool fatalError = false;
        std::string promptId;
        std::string promptTitle;
        std::string promptText;
        std::string promptYesLabel;
        std::string promptNoLabel;
        std::string commsMode = "ready";
        std::string commsText;
        std::string progressFrom;
        std::string progressTo;
        double progressPercent = -1.0;
        std::string lastProtocolError;
        std::vector<LogMessage> log;
        std::vector<Frequency> frequencies;
        std::vector<std::string> actions;
        std::vector<InfoBox> infoBoxes;
        std::map<std::string, std::string> datis;
    };

    BatcClient() = default;
    ~BatcClient();

    BatcClient(const BatcClient&) = delete;
    BatcClient& operator=(const BatcClient&) = delete;

    void start();
    void stop();
    void join();

    State snapshot() const;

    void requestAtcLog();
    void requestFrequencies();
    void requestDatis();
    void setAutoTune(bool enabled);
    void setAutoRespond(bool enabled);
    void setShowTraffic(bool enabled);
    void setShowCpdlc(bool enabled);
    void setVoiceVolume(int volume);
    void startFlight(const std::string& mode);
    void acknowledgeError();
    void startTurnaround();
    void quitToMenu();
    void sendResponse(const std::string& response);
    bool sendResponseByIndex(std::size_t index);
    void sendPromptReply(const std::string& promptId, bool accepted);
    void setCom1Frequency(const std::string& frequency);
    void setCom2Frequency(const std::string& frequency);
    void sendAction(const std::string& action);

private:
    void run();
    void enqueueCommand(std::string command);
    void processIncoming(const std::string& frame);
    void setConnected(bool connected);
    void clearPromptState();
    void queueFrequencyRefresh(bool includeDatis);

    mutable std::mutex mutex_;
    std::condition_variable condition_;
    State state_;
    std::deque<std::string> incomingFrames_;
    std::deque<std::string> outgoingCommands_;
    std::vector<std::pair<std::string, std::string>> pendingDatis_;
    std::thread worker_;
    std::atomic<bool> running_{false};
    bool settingsReceived_ = false;
    bool frequenciesReceived_ = false;
    bool loadReadySynchronized_ = false;
    std::chrono::steady_clock::time_point lastInbound_{};
    std::chrono::steady_clock::time_point lastSettingsRequest_{};
    std::chrono::steady_clock::time_point lastFrequenciesRequest_{};
    std::chrono::steady_clock::time_point lastPeriodicFrequencyRefresh_{};
};
