#ifndef DOKORO_WEB_SERVER_HPP
#define DOKORO_WEB_SERVER_HPP

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "card.hpp"
#include "config.hpp"
#include "doko_rules.hpp"
#include "hw_controller.hpp"
#include "vision.hpp"

namespace doko {

//------------------------------------------------------------------------------
// Shared application state exposed to the Web UI / REST API.
//------------------------------------------------------------------------------
struct AppState {
    OpMode mode = OpMode::LOCAL_TABLE_HOST;
    HwState hw_state = HwState::IDLE;
    bool simulate_hw = false;
    bool simulate_vision = false;
    std::vector<Card> p4_hand;          // P4's 12 scanned cards
    std::vector<Card> table_trick;      // cards currently on the table
    Card last_detected;                 // last vision detection
    double last_confidence = 0.0;
    std::string last_message;
    std::atomic<bool> busy{false};      // a mechanical operation is running
    std::string active_operation;       // human-readable op name
    int remaining_cards = 12;

    // Remote P4 client target: when in REMOTE_P4_CLIENT mode, the card the
    // remote user wants to play (set via Web UI / API).
    std::optional<Card> remote_target;
};

//------------------------------------------------------------------------------
// WebServer
//
// cpp-httplib based HTTP + JSON API with embedded SPA, MJPEG streams and a
// WebSocket for real-time status pushes.
//------------------------------------------------------------------------------
class WebServer {
  public:
    WebServer(DokoroHardwareController &hw, CardDetector &vision,
              DoppelkopfEngine &rules, Config &cfg, AppState &app);
    ~WebServer();

    WebServer(const WebServer &) = delete;
    WebServer &operator=(const WebServer &) = delete;

    bool start(int port);
    void stop();
    void join();

  private:
    DokoroHardwareController &hw_;
    CardDetector &vision_;
    DoppelkopfEngine &rules_;
    Config &cfg_;
    AppState &app_;

    httplib::Server svr_;
    mutable std::mutex app_mtx_;   // guards app_ reads/writes across threads
    std::mutex ws_mtx_;
    std::vector<std::shared_ptr<httplib::WebSocketConnection>> ws_clients_;
    std::thread broadcaster_;
    std::atomic<bool> running_{false};

    // --- JSON helpers ---
    nlohmann::json card_json(const Card &c) const;
    nlohmann::json hand_json(const std::vector<Card> &hand) const;
    nlohmann::json status_json() const;

    // --- Endpoint handlers ---
    void setup_routes();
    void handle_status(const httplib::Request &, httplib::Response &);
    void handle_settings_get(const httplib::Request &, httplib::Response &);
    void handle_settings_post(const httplib::Request &, httplib::Response &);
    void handle_scan_hand(const httplib::Request &, httplib::Response &);
    void handle_play_card(const httplib::Request &, httplib::Response &);
    void handle_scan_frame(const httplib::Request &, httplib::Response &);
    void handle_stream(const httplib::Request &, httplib::Response &, bool feeder);
    void handle_ws(const httplib::Request &, httplib::WebSocketConnection &ws);

    // --- Operations ---
    void run_scan_hand_sequence();          // Sequence A
    void run_play_card_sequence(const Card &target); // Sequence B
    void broadcast_status();

    void ws_send_all(const std::string &msg);
};

} // namespace doko

#endif // DOKORO_WEB_SERVER_HPP
