#include "card.hpp"
#include "config.hpp"
#include "doko_rules.hpp"
#include "hw_controller.hpp"
#include "vision.hpp"
#include "web_server.hpp"

#include <csignal>
#include <iostream>
#include <string>
#include <thread>

namespace doko {
static std::atomic<bool> g_running{true};

static void handle_signal(int) {
    g_running = false;
}

static VisionCfg build_vision_cfg(const Config &cfg, bool simulate_vision) {
    VisionCfg vc;
    vc.simulate = simulate_vision;
    vc.onnx_model_path = cfg.onnx_model_path;
    vc.labels_path = "labels.txt";
    vc.cam_mode = cfg.cam_mode;
    vc.cam_id_feeder = cfg.cam_id_feeder;
    vc.cam_id_table = cfg.cam_id_table;
    vc.width = cfg.cam_width;
    vc.height = cfg.cam_height;
    vc.fps = cfg.cam_fps;
    vc.roi_feeder = cfg.roi_feeder;
    vc.roi_table = cfg.roi_table;
    vc.settle_ms = cfg.vision_settle_ms;
    vc.input_width = 224;
    vc.input_height = 224;
    vc.conf_threshold = 0.5f;
    return vc;
}

static OpMode parse_mode(const std::string &s) {
    if (s == "host") return OpMode::LOCAL_TABLE_HOST;
    if (s == "remote") return OpMode::REMOTE_P4_CLIENT;
    if (s == "referee") return OpMode::REFEREE_MODE;
    if (s == "bot") return OpMode::AI_BOT_MODE;
    return OpMode::LOCAL_TABLE_HOST;
}
} // namespace doko

int main(int argc, char *argv[]) {
    using namespace doko;

    std::string mode = "host";
    int port = (int)ConfigDefaults::HTTP_PORT;
    std::string settings_path = ConfigDefaults::SETTINGS_PATH;
    std::string onnx_path;
    bool simulate_hw = false;
    bool simulate_vision = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--mode" && i + 1 < argc) mode = argv[++i];
        else if (a == "--port" && i + 1 < argc) port = std::stoi(argv[++i]);
        else if (a == "--config" && i + 1 < argc) settings_path = argv[++i];
        else if (a == "--onnx" && i + 1 < argc) onnx_path = argv[++i];
        else if (a == "--simulate-hw") simulate_hw = true;
        else if (a == "--simulate-vision") simulate_vision = true;
        else if (a == "--help" || a == "-h") {
            std::cout << "Dokoro - Doppelkopf robot table interface\n"
                      << "Usage: dokoro [--mode host|remote|referee|bot]\n"
                      << "                [--port 8080] [--config settings.json]\n"
                      << "                [--onnx model.onnx] [--simulate-hw] [--simulate-vision]\n";
            return 0;
        }
    }

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    Config cfg;
    cfg.load_or_default(settings_path);
    if (!onnx_path.empty()) cfg.onnx_model_path = onnx_path;
    cfg.mode = parse_mode(mode);

    AppState app;
    app.mode = cfg.mode;
    app.simulate_hw = simulate_hw;
    app.simulate_vision = simulate_vision;

    DokoroHardwareController hw(cfg);
    if (!hw.init(simulate_hw)) {
        std::cerr << "[main] hardware init failed\n";
        return 1;
    }

    DoppelkopfEngine rules(cfg);
    rules.set_game_type(GameType::NORMAL);

    CardDetector vision(build_vision_cfg(cfg, simulate_vision));
    if (!vision.open()) {
        std::cerr << "[main] vision open failed\n";
    }
    hw.set_detect_fn([&vision]() -> ScanResult {
        auto det = vision.detect_feeder();
        ScanResult r;
        r.success = det.success;
        r.card = det.card;
        r.confidence = det.confidence;
        r.message = det.message;
        r.timestamp = std::chrono::steady_clock::now();
        return r;
    });

    WebServer server(hw, vision, rules, cfg, app);

    std::cout << "[main] Dokoro running (mode=" << mode
              << ", port=" << port << ")\n";
    std::cout << "[main] Web UI: http://localhost:" << port << "\n";

    if (!server.start(port)) {
        std::cerr << "[main] web server failed to start\n";
        hw.shutdown();
        vision.close();
        return 1;
    }

    server.stop();
    hw.shutdown();
    vision.close();
    std::cout << "[main] shutdown complete\n";
    return 0;
}
