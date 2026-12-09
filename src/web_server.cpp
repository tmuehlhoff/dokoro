#include "web_server.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>

namespace doko {
using namespace httplib;

namespace {
// Serve the embedded SPA. index.html is injected at build time as a string.
constexpr char kIndexPlaceholder[] = "__DOKORO_INDEX_HTML__";
} // namespace

WebServer::WebServer(DokoroHardwareController &hw, CardDetector &vision,
                     DoppelkopfEngine &rules, Config &cfg, AppState &app)
    : hw_(hw), vision_(vision), rules_(rules), cfg_(cfg), app_(app) {}

WebServer::~WebServer() { stop(); }

void WebServer::stop() {
    running_ = false;
    svr_.stop();
    if (broadcaster_.joinable()) broadcaster_.join();
    std::lock_guard<std::mutex> lk(ws_mtx_);
    for (auto &c : ws_clients_) {
        try { c->close(); } catch (...) {}
    }
    ws_clients_.clear();
}

void WebServer::join() { /* broadcaster joined in stop() */ }

nlohmann::json WebServer::card_json(const Card &c) const {
    return {{"code", c.code()},
            {"rank", RANK_NAMES[static_cast<std::size_t>(c.rank)]},
            {"suit", SUIT_NAMES[static_cast<std::size_t>(c.suit)]},
            {"points", card_points(c)}};
}

nlohmann::json WebServer::hand_json(const std::vector<Card> &hand) const {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto &c : hand) arr.push_back(card_json(c));
    return arr;
}

nlohmann::json WebServer::status_json() const {
    nlohmann::json j;
    j["success"] = true;
    j["deck_id"] = cfg_.deck_id;
    j["mode"] = OP_MODE_NAMES[static_cast<std::size_t>(app_.mode)];
    j["hw_state"] = HW_STATE_NAMES[static_cast<std::size_t>(hw_.state())];
    j["busy"] = app_.busy.load();
    j["active_operation"] = app_.active_operation;
    j["remaining"] = app_.remaining_cards;
    j["simulate_hw"] = app_.simulate_hw;
    j["simulate_vision"] = app_.simulate_vision;
    j["cam_mode"] = CAM_MODE_NAMES[static_cast<std::size_t>(cfg_.cam_mode)];
    j["hand"] = hand_json(app_.p4_hand);
    j["table"] = hand_json(app_.table_trick);
    j["last_detected"] = app_.last_detected.code();
    j["last_confidence"] = app_.last_confidence;
    j["last_message"] = app_.last_message;
    j["t_feed_ms"] = cfg_.t_feed_ms;
    j["t_return_ms"] = cfg_.t_return_ms;
    j["t_eject_ms"] = cfg_.t_eject_ms;
    j["vision_settle_ms"] = cfg_.vision_settle_ms;
    return j;
}

void WebServer::setup_routes() {
    using namespace httplib;

    svr_.Get("/api/v1/status", [this](const Request &req, Response &res) {
        handle_status(req, res);
    });

    svr_.Get("/api/v1/settings", [this](const Request &req, Response &res) {
        handle_settings_get(req, res);
    });

    svr_.Post("/api/v1/settings", [this](const Request &req, Response &res) {
        handle_settings_post(req, res);
    });

    svr_.Post("/api/v1/command/scan-hand",
              [this](const Request &req, Response &res) {
                  handle_scan_hand(req, res);
              });

    svr_.Post("/api/v1/remote/play-card",
              [this](const Request &req, Response &res) {
                  handle_play_card(req, res);
              });

    svr_.Post("/api/v1/remote/scan-frame",
              [this](const Request &req, Response &res) {
                  handle_scan_frame(req, res);
              });

    svr_.Get("/api/v1/cards", [this](const Request &req, Response &res) {
        nlohmann::json j;
        j["success"] = true;
        j["cards"] = hand_json(full_deck());
        j["remaining"] = 48;
        res.set_content(j.dump(), "application/json");
    });

    svr_.Get("/stream/feeder",
             [this](const Request &req, Response &res) {
                 handle_stream(req, res, true);
             });

    svr_.Get("/stream/table",
             [this](const Request &req, Response &res) {
                 handle_stream(req, res, false);
             });

    svr_.WebSocket("/ws", [this](const Request &req, httplib::ws::WebSocket &ws) {
        handle_ws(req, ws);
    });
}

bool WebServer::start(int port) {
    setup_routes();
    std::string index_html;
    // Try to load an external web/index.html; fall back to embedded minimal UI.
    std::ifstream ifs("web/index.html");
    if (ifs.is_open()) {
        std::stringstream buf;
        buf << ifs.rdbuf();
        index_html = buf.str();
    } else {
        index_html = R"__(<html><body><h1>Dokoro</h1><p>web/index.html not found.</p></body></html>)__";
    }
    svr_.set_mount_point("/", "./web"); // serve static assets if present

    // Intercept GET / to serve the SPA.
    svr_.Get("/", [this, &index_html](const Request &req, Response &res) {
        res.set_content(index_html, "text/html");
    });

    running_ = true;
    broadcaster_ = std::thread([this]() {
        while (running_) {
            broadcast_status();
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    });

    std::cout << "[web] listening on port " << port << "\n";
    return svr_.listen("0.0.0.0", port);
}
void WebServer::handle_status(const Request &req, Response &res) {
    (void)req;
    // Refresh live hardware/vision readings before replying.
    app_.hw_state = hw_.state();
    res.set_content(status_json().dump(), "application/json");
}

void WebServer::handle_settings_get(const Request &req, Response &res) {
    (void)req;
    nlohmann::json j;
    j["success"] = true;
    j["motor_hat_i2c_bus"] = cfg_.motor_hat_i2c_bus;
    j["motor_hat_i2c_addr"] = cfg_.motor_hat_i2c_addr;
    j["motor_channel"] = cfg_.motor_channel;
    j["motor_speed_pwm"] = cfg_.motor_speed_pwm;
    j["servo_gpio_pin"] = cfg_.servo_gpio_pin;
    j["servo_idle_deg"] = cfg_.servo_idle_deg;
    j["servo_eject_deg"] = cfg_.servo_eject_deg;
    j["servo_min_pulse_us"] = cfg_.servo_min_pulse_us;
    j["servo_max_pulse_us"] = cfg_.servo_max_pulse_us;
    j["servo_freq_hz"] = cfg_.servo_freq_hz;
    j["t_feed_ms"] = cfg_.t_feed_ms;
    j["t_return_ms"] = cfg_.t_return_ms;
    j["t_eject_ms"] = cfg_.t_eject_ms;
    j["vision_settle_ms"] = cfg_.vision_settle_ms;
    j["cam_mode"] = CAM_MODE_NAMES[static_cast<std::size_t>(cfg_.cam_mode)];
    j["cam_id_feeder"] = cfg_.cam_id_feeder;
    j["cam_id_table"] = cfg_.cam_id_table;
    j["cam_width"] = cfg_.cam_width;
    j["cam_height"] = cfg_.cam_height;
    j["cam_fps"] = cfg_.cam_fps;
    j["roi_feeder"] = {{"x", cfg_.roi_feeder.x}, {"y", cfg_.roi_feeder.y},
                       {"w", cfg_.roi_feeder.w}, {"h", cfg_.roi_feeder.h}};
    j["roi_table"] = {{"x", cfg_.roi_table.x}, {"y", cfg_.roi_table.y},
                      {"w", cfg_.roi_table.w}, {"h", cfg_.roi_table.h}};
    j["http_port"] = cfg_.http_port;
    j["deck_id"] = cfg_.deck_id;
    j["remote_p4_host"] = cfg_.remote_p4_host;
    j["remote_p4_port"] = cfg_.remote_p4_port;
    j["onnx_model_path"] = cfg_.onnx_model_path;
    j["arrut_enabled"] = cfg_.arrut_enabled;
    j["schmeisserei_enabled"] = cfg_.schmeisserei_enabled;
    j["zweite_dulle_sticht"] = cfg_.zweite_dulle_sticht;
    j["karlchen_fangen"] = cfg_.karlchen_fangen;
    j["mode"] = OP_MODE_NAMES[static_cast<std::size_t>(cfg_.mode)];
    res.set_content(j.dump(), "application/json");
}

void WebServer::handle_settings_post(const Request &req, Response &res) {
    nlohmann::json j;
    bool ok = false;
    try {
        j = nlohmann::json::parse(req.body);
        ok = true;
    } catch (...) {
        res.set_content(R"({"success":false,"error":"invalid json"})",
                        "application/json");
        return;
    }
    if (j.contains("motor_speed_pwm")) cfg_.motor_speed_pwm = j["motor_speed_pwm"];
    if (j.contains("t_feed_ms")) cfg_.t_feed_ms = j["t_feed_ms"];
    if (j.contains("t_return_ms")) cfg_.t_return_ms = j["t_return_ms"];
    if (j.contains("t_eject_ms")) cfg_.t_eject_ms = j["t_eject_ms"];
    if (j.contains("vision_settle_ms")) cfg_.vision_settle_ms = j["vision_settle_ms"];
    if (j.contains("servo_idle_deg")) cfg_.servo_idle_deg = j["servo_idle_deg"];
    if (j.contains("servo_eject_deg")) cfg_.servo_eject_deg = j["servo_eject_deg"];
    if (j.contains("motor_channel")) cfg_.motor_channel = j["motor_channel"];
    if (j.contains("servo_gpio_pin")) cfg_.servo_gpio_pin = j["servo_gpio_pin"];
    if (j.contains("cam_mode")) {
        std::string m = j["cam_mode"];
        cfg_.cam_mode = (m == "DUAL") ? CamMode::DUAL : CamMode::SINGLE;
    }
    if (j.contains("cam_id_feeder")) cfg_.cam_id_feeder = j["cam_id_feeder"];
    if (j.contains("cam_id_table")) cfg_.cam_id_table = j["cam_id_table"];
    if (j.contains("roi_feeder")) {
        auto &r = j["roi_feeder"];
        cfg_.roi_feeder.x = r.value("x", cfg_.roi_feeder.x);
        cfg_.roi_feeder.y = r.value("y", cfg_.roi_feeder.y);
        cfg_.roi_feeder.w = r.value("w", cfg_.roi_feeder.w);
        cfg_.roi_feeder.h = r.value("h", cfg_.roi_feeder.h);
    }
    if (j.contains("roi_table")) {
        auto &r = j["roi_table"];
        cfg_.roi_table.x = r.value("x", cfg_.roi_table.x);
        cfg_.roi_table.y = r.value("y", cfg_.roi_table.y);
        cfg_.roi_table.w = r.value("w", cfg_.roi_table.w);
        cfg_.roi_table.h = r.value("h", cfg_.roi_table.h);
    }
    if (j.contains("mode")) {
        std::string m = j["mode"];
        if (m == "REMOTE_P4_CLIENT") cfg_.mode = OpMode::REMOTE_P4_CLIENT;
        else if (m == "REFEREE_MODE") cfg_.mode = OpMode::REFEREE_MODE;
        else if (m == "AI_BOT_MODE") cfg_.mode = OpMode::AI_BOT_MODE;
        else cfg_.mode = OpMode::LOCAL_TABLE_HOST;
    }
    if (j.contains("zweite_dulle_sticht")) cfg_.zweite_dulle_sticht = j["zweite_dulle_sticht"];
    if (j.contains("karlchen_fangen")) cfg_.karlchen_fangen = j["karlchen_fangen"];
    if (j.contains("arrut_enabled")) cfg_.arrut_enabled = j["arrut_enabled"];
    if (j.contains("schmeisserei_enabled")) cfg_.schmeisserei_enabled = j["schmeisserei_enabled"];

    // Apply live tuning to hardware/engine.
    hw_.set_timings(cfg_.t_feed_ms, cfg_.t_return_ms, cfg_.t_eject_ms,
                    cfg_.vision_settle_ms);
    hw_.set_servo_angles(cfg_.servo_idle_deg, cfg_.servo_eject_deg);
    hw_.set_motor_speed(cfg_.motor_speed_pwm);
    rules_.set_zweite_dulle_sticht(cfg_.zweite_dulle_sticht);
    rules_.set_karlchen_fangen(cfg_.karlchen_fangen);

    cfg_.save(cfg_.settings_path);

    nlohmann::json out;
    out["success"] = true;
    out["message"] = "settings updated";
    res.set_content(out.dump(), "application/json");
}

void WebServer::handle_scan_hand(const Request &req, Response &res) {
    (void)req;
    if (app_.busy.exchange(true)) {
        res.set_content(R"({"success":false,"error":"busy"})",
                        "application/json");
        return;
    }
    app_.active_operation = "scan-hand";
    app_.p4_hand.clear();
    app_.remaining_cards = 12;

    // Run Sequence A in a background thread so the HTTP response returns
    // immediately; the Web UI polls /api/v1/status for progress.
    std::thread([this]() {
        bool simulate = app_.simulate_vision;
        auto detect = [&]() -> ScanResult {
            if (simulate) {
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(cfg_.vision_settle_ms));
                ScanResult r;
                if (!app_.p4_hand.empty() &&
                    app_.p4_hand.size() < unique_deck().size()) {
                    // Simulate walking through unseen cards.
                    const auto &ud = unique_deck();
                    bool found = false;
                    for (const auto &c : ud) {
                        bool have = false;
                        for (const auto &h : app_.p4_hand)
                            if (h == c) { have = true; break; }
                        if (!have) { r.card = c; found = true; break; }
                    }
                    if (!found) r.card = ud[0];
                } else {
                    r.card = unique_deck()[0];
                }
                r.success = true;
                r.confidence = 0.95f;
                r.message = "simulate";
                return r;
            }
            {
                auto det = vision_.detect_feeder();
                ScanResult r;
                r.success = det.success;
                r.card = det.card;
                r.confidence = det.confidence;
                r.message = det.message;
                r.timestamp = std::chrono::steady_clock::now();
                return r;
            }
        };

        for (int i = 0; i < 12; ++i) {
            if (!hw_.init(app_.simulate_hw)) break;
            ScanResult r = hw_.scan_one_card(detect);
            std::lock_guard<std::mutex> lk(app_mtx_);
            if (r.success) {
                app_.p4_hand.push_back(r.card);
                app_.last_detected = r.card;
                app_.last_confidence = r.confidence;
                app_.last_message = r.message;
            }
            app_.remaining_cards = 12 - (int)app_.p4_hand.size();
            ws_send_all(status_json().dump());
            if (!r.success) break;
            if (i < 11) hw_.return_to_top();
        }
        hw_.shutdown();
        {
            std::lock_guard<std::mutex> lk(app_mtx_);
            app_.busy = false;
            app_.active_operation.clear();
        }
        ws_send_all(status_json().dump());
        std::cout << "[web] scan-hand complete: "
                  << app_.p4_hand.size() << " cards\n";
    }).detach();

    nlohmann::json out;
    out["success"] = true;
    out["message"] = "scan-hand started";
    res.set_content(out.dump(), "application/json");
}

void WebServer::handle_play_card(const Request &req, Response &res) {
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(req.body);
    } catch (...) {
        res.set_content(R"({"success":false,"error":"invalid json"})",
                        "application/json");
        return;
    }
    if (!j.contains("code")) {
        res.set_content(R"({"success":false,"error":"missing code"})",
                        "application/json");
        return;
    }
    auto parsed = parse_card(j["code"].get<std::string>());
    if (!parsed) {
        res.set_content(R"({"success":false,"error":"bad card code"})",
                        "application/json");
        return;
    }
    Card target = *parsed;
    if (app_.busy.exchange(true)) {
        res.set_content(R"({"success":false,"error":"busy"})",
                        "application/json");
        return;
    }
    app_.active_operation = "play-card " + target.code();
    app_.remote_target = target;

    std::thread([this, target]() {
        auto detect = [&]() -> ScanResult {
            if (app_.simulate_vision) {
                ScanResult r;
                r.card = target; // simulate: always match on first try
                r.success = true;
                r.confidence = 0.98f;
                r.message = "simulate";
                return r;
            }
            {
                auto det = vision_.detect_feeder();
                ScanResult r;
                r.success = det.success;
                r.card = det.card;
                r.confidence = det.confidence;
                r.message = det.message;
                r.timestamp = std::chrono::steady_clock::now();
                return r;
            }
        };
        if (!hw_.init(app_.simulate_hw)) {
            std::lock_guard<std::mutex> lk(app_mtx_);
            app_.busy = false;
            app_.active_operation.clear();
            return;
        }
        bool ok = hw_.find_and_eject(target, app_.remaining_cards, detect);
        hw_.shutdown();
        {
            std::lock_guard<std::mutex> lk(app_mtx_);
            app_.busy = false;
            app_.active_operation.clear();
            if (ok) {
                // Remove target from virtual hand.
                auto &h = app_.p4_hand;
                h.erase(std::remove(h.begin(), h.end(), target), h.end());
                app_.remaining_cards = (int)h.size();
            }
        }
        ws_send_all(status_json().dump());
        std::cout << "[web] play-card " << target.code()
                  << " ejected=" << ok << "\n";
    }).detach();

    nlohmann::json out;
    out["success"] = true;
    out["message"] = "play-card started";
    out["code"] = target.code();
    res.set_content(out.dump(), "application/json");
}

void WebServer::handle_scan_frame(const Request &req, Response &res) {
    // Accepts a raw JPEG (image/jpeg) or multipart/form-data upload from an
    // ESP32-CAM (or any remote client), runs ONNX detection, and - if the
    // detected card matches a card in P4's hand - ejects it.
    if (!vision_.is_open() && !app_.simulate_vision) {
        res.set_content(R"({"success":false,"error":"vision not open"})",
                        "application/json");
        return;
    }
    const std::string &content_type = req.get_header_value("Content-Type");
    std::vector<uint8_t> jpeg;
    bool got = false;

    if (content_type.find("multipart/form-data") != std::string::npos) {
        // httplib parses multipart into req.form.
        if (req.form.has_file("image")) {
            const auto file = req.form.get_file("image");
            jpeg.assign(file.content.begin(), file.content.end());
            got = true;
        }
    } else if (content_type.find("image/jpeg") != std::string::npos ||
               content_type.find("image/jpg") != std::string::npos ||
               content_type.find("application/octet-stream") != std::string::npos) {
        jpeg.assign(req.body.begin(), req.body.end());
        got = !jpeg.empty();
    }

    if (!got) {
        res.set_content(R"({"success":false,"error":"no image received"})",
                        "application/json");
        return;
    }

    cv::Mat frame = cv::imdecode(jpeg, cv::IMREAD_COLOR);
    if (frame.empty()) {
        res.set_content(R"({"success":false,"error":"jpeg decode failed"})",
                        "application/json");
        return;
    }

    Detection det;
    if (app_.simulate_vision) {
        det.card = app_.remote_target.value_or(unique_deck()[0]);
        det.confidence = 0.98f;
        det.success = true;
        det.message = "simulate";
    } else {
        // Use the feeder ROI on the single provided frame.
        cv::Rect roi = vision_.to_px(cfg_.roi_feeder, frame.cols, frame.rows);
        det = vision_.detect_frame(frame, roi);
    }

    app_.last_detected = det.card;
    app_.last_confidence = det.confidence;
    app_.last_message = det.message;

    nlohmann::json out;
    out["success"] = det.success;
    out["message"] = det.message;
    if (det.success) {
        out["card"] = card_json(det.card);
        out["confidence"] = det.confidence;
    }
    res.set_content(out.dump(), "application/json");

    // If in remote-client mode and the detected card matches a card in P4's
    // hand, post back to the table host to trigger ejection.
    if (det.success && app_.mode == OpMode::REMOTE_P4_CLIENT &&
        cfg_.remote_p4_port > 0) {
        auto &h = app_.p4_hand;
        bool have = false;
        for (const auto &c : h)
            if (c == det.card) { have = true; break; }
        if (have) {
            nlohmann::json body;
            body["code"] = det.card.code();
            httplib::Client cli(cfg_.remote_p4_host.c_str(),
                                cfg_.remote_p4_port);
            auto r = cli.Post("/api/v1/remote/play-card", body.dump(),
                              "application/json");
            if (r && r->status == 200) {
                std::lock_guard<std::mutex> lk(app_mtx_);
                h.erase(std::remove(h.begin(), h.end(), det.card), h.end());
                app_.remaining_cards = (int)h.size();
            }
        }
    }
}

void WebServer::handle_stream(const Request &req, Response &res, bool feeder) {
    (void)req;
    res.set_chunked_content_provider(
        "multipart/x-mixed-replace; boundary=frame",
        [this, feeder](size_t /*offset*/, httplib::DataSink &sink) {
            cv::Mat frame =
                feeder ? vision_.feeder_frame(true) : vision_.table_frame(true);
            if (frame.empty()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                return true; // keep trying
            }
            std::vector<uchar> buf;
            cv::imencode(".jpg", frame, buf,
                         std::vector<int>{cv::IMWRITE_JPEG_QUALITY, 70});
            if (buf.empty()) return true;
            std::string part;
            part += "--frame\r\nContent-Type: image/jpeg\r\n";
            part += "Content-Length: " + std::to_string(buf.size()) + "\r\n\r\n";
            if (!sink.write(part.data(), part.size())) return false;
            if (!sink.write(reinterpret_cast<const char *>(buf.data()),
                            buf.size()))
                return false;
            std::string tail = "\r\n";
            if (!sink.write(tail.data(), tail.size())) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(66)); // ~15fps
            return true; // keep streaming
        });
}

void WebServer::handle_ws(const Request &req, httplib::ws::WebSocket &ws) {
    (void)req;
    std::lock_guard<std::mutex> lk(ws_mtx_);
    auto ptr = std::shared_ptr<httplib::ws::WebSocket>(&ws, [](auto*) {});
    // Note: cpp-httplib manages the connection lifetime; we just store a
    // non-owning reference wrapper via a shared_ptr with a no-op deleter.
    ws_clients_.push_back(ptr);
    ws.send(status_json().dump());
    std::cout << "[web] ws client connected (" << ws_clients_.size() << ")\n";
    // The connection remains open until the client disconnects.
    std::string ws_msg;
    while (ws.read(ws_msg)) {
        // Echo/ignore incoming text; could accept commands here.
    }
    {
        std::lock_guard<std::mutex> lk2(ws_mtx_);
        ws_clients_.erase(
            std::remove_if(ws_clients_.begin(), ws_clients_.end(),
                           [&](const auto &c) { return c.get() == &ws; }),
            ws_clients_.end());
    }
    std::cout << "[web] ws client disconnected (" << ws_clients_.size() << ")\n";
}

void WebServer::broadcast_status() {
    std::string msg;
    {
        std::lock_guard<std::mutex> lk(app_mtx_);
        msg = status_json().dump();
    }
    ws_send_all(msg);
}

void WebServer::ws_send_all(const std::string &msg) {
    std::lock_guard<std::mutex> lk(ws_mtx_);
    ws_clients_.erase(
        std::remove_if(ws_clients_.begin(), ws_clients_.end(),
                       [&](const auto &c) {
                           bool ok = c->send(msg);
                           return !ok;
                       }),
        ws_clients_.end());
}

} // namespace doko

