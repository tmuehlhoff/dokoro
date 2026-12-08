#include "config.hpp"

#include <fstream>
#include <iostream>

#include <nlohmann/json.hpp>

namespace doko {

namespace {

template <typename T>
T get_opt(nlohmann::json const &j, std::string const &key, T const &def) {
    if (j.contains(key) && !j[key].is_null()) return j[key].get<T>();
    return def;
}

} // namespace

bool Config::load(const std::string &path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        std::cerr << "[config] could not open " << path
                  << "; using defaults\n";
        return false;
    }
    nlohmann::json j;
    try {
        ifs >> j;
    } catch (std::exception const &e) {
        std::cerr << "[config] failed to parse " << path << ": " << e.what()
                  << "; using defaults\n";
        return false;
    }

    motor_hat_i2c_bus = get_opt(j, "motor_hat_i2c_bus", motor_hat_i2c_bus);
    motor_hat_i2c_addr = get_opt(j, "motor_hat_i2c_addr", motor_hat_i2c_addr);
    motor_channel = get_opt(j, "motor_channel", motor_channel);
    motor_speed_pwm = get_opt(j, "motor_speed_pwm", motor_speed_pwm);

    servo_gpio_pin = get_opt(j, "servo_gpio_pin", servo_gpio_pin);
    servo_idle_deg = get_opt(j, "servo_idle_deg", servo_idle_deg);
    servo_eject_deg = get_opt(j, "servo_eject_deg", servo_eject_deg);
    servo_min_pulse_us = get_opt(j, "servo_min_pulse_us", servo_min_pulse_us);
    servo_max_pulse_us = get_opt(j, "servo_max_pulse_us", servo_max_pulse_us);
    servo_freq_hz = get_opt(j, "servo_freq_hz", servo_freq_hz);

    t_feed_ms = get_opt(j, "t_feed_ms", t_feed_ms);
    t_return_ms = get_opt(j, "t_return_ms", t_return_ms);
    t_eject_ms = get_opt(j, "t_eject_ms", t_eject_ms);
    vision_settle_ms = get_opt(j, "vision_settle_ms", vision_settle_ms);

    if (j.contains("cam_mode")) {
        auto s = j["cam_mode"].get<std::string>();
        cam_mode = (s == "DUAL") ? CamMode::DUAL : CamMode::SINGLE;
    }
    cam_id_feeder = get_opt(j, "cam_id_feeder", cam_id_feeder);
    cam_id_table = get_opt(j, "cam_id_table", cam_id_table);
    cam_width = get_opt(j, "cam_width", cam_width);
    cam_height = get_opt(j, "cam_height", cam_height);
    cam_fps = get_opt(j, "cam_fps", cam_fps);

    if (j.contains("roi_feeder")) {
        auto &r = j["roi_feeder"];
        roi_feeder.x = r.value("x", roi_feeder.x);
        roi_feeder.y = r.value("y", roi_feeder.y);
        roi_feeder.w = r.value("w", roi_feeder.w);
        roi_feeder.h = r.value("h", roi_feeder.h);
    }
    if (j.contains("roi_table")) {
        auto &r = j["roi_table"];
        roi_table.x = r.value("x", roi_table.x);
        roi_table.y = r.value("y", roi_table.y);
        roi_table.w = r.value("w", roi_table.w);
        roi_table.h = r.value("h", roi_table.h);
    }

    http_port = get_opt(j, "http_port", http_port);
    deck_id = get_opt(j, "deck_id", deck_id);
    remote_p4_host = get_opt(j, "remote_p4_host", remote_p4_host);
    remote_p4_port = get_opt(j, "remote_p4_port", remote_p4_port);

    settings_path = get_opt(j, "settings_path", settings_path);
    config_path = get_opt(j, "config_path", config_path);
    onnx_model_path = get_opt(j, "onnx_model_path", onnx_model_path);

    arrut_enabled = get_opt(j, "arrut_enabled", arrut_enabled);
    schmeisserei_enabled = get_opt(j, "schmeisserei_enabled", schmeisserei_enabled);
    zweite_dulle_sticht = get_opt(j, "zweite_dulle_sticht", zweite_dulle_sticht);
    karlchen_fangen = get_opt(j, "karlchen_fangen", karlchen_fangen);

    if (j.contains("mode")) {
        auto s = j["mode"].get<std::string>();
        if (s == "REMOTE_P4_CLIENT") mode = OpMode::REMOTE_P4_CLIENT;
        else if (s == "REFEREE_MODE") mode = OpMode::REFEREE_MODE;
        else if (s == "AI_BOT_MODE") mode = OpMode::AI_BOT_MODE;
        else mode = OpMode::LOCAL_TABLE_HOST;
    }

    return true;
}

bool Config::save(const std::string &path) const {
    nlohmann::json j;
    j["motor_hat_i2c_bus"] = motor_hat_i2c_bus;
    j["motor_hat_i2c_addr"] = motor_hat_i2c_addr;
    j["motor_channel"] = motor_channel;
    j["motor_speed_pwm"] = motor_speed_pwm;

    j["servo_gpio_pin"] = servo_gpio_pin;
    j["servo_idle_deg"] = servo_idle_deg;
    j["servo_eject_deg"] = servo_eject_deg;
    j["servo_min_pulse_us"] = servo_min_pulse_us;
    j["servo_max_pulse_us"] = servo_max_pulse_us;
    j["servo_freq_hz"] = servo_freq_hz;

    j["t_feed_ms"] = t_feed_ms;
    j["t_return_ms"] = t_return_ms;
    j["t_eject_ms"] = t_eject_ms;
    j["vision_settle_ms"] = vision_settle_ms;

    j["cam_mode"] = CAM_MODE_NAMES[static_cast<std::size_t>(cam_mode)];
    j["cam_id_feeder"] = cam_id_feeder;
    j["cam_id_table"] = cam_id_table;
    j["cam_width"] = cam_width;
    j["cam_height"] = cam_height;
    j["cam_fps"] = cam_fps;
    j["roi_feeder"] = {{"x", roi_feeder.x}, {"y", roi_feeder.y},
                       {"w", roi_feeder.w}, {"h", roi_feeder.h}};
    j["roi_table"] = {{"x", roi_table.x}, {"y", roi_table.y},
                      {"w", roi_table.w}, {"h", roi_table.h}};

    j["http_port"] = http_port;
    j["deck_id"] = deck_id;
    j["remote_p4_host"] = remote_p4_host;
    j["remote_p4_port"] = remote_p4_port;

    j["settings_path"] = settings_path;
    j["config_path"] = config_path;
    j["onnx_model_path"] = onnx_model_path;

    j["arrut_enabled"] = arrut_enabled;
    j["schmeisserei_enabled"] = schmeisserei_enabled;
    j["zweite_dulle_sticht"] = zweite_dulle_sticht;
    j["karlchen_fangen"] = karlchen_fangen;

    j["mode"] = OP_MODE_NAMES[static_cast<std::size_t>(mode)];

    std::ofstream ofs(path);
    if (!ofs.is_open()) {
        std::cerr << "[config] could not write " << path << "\n";
        return false;
    }
    ofs << std::setw(4) << j << std::endl;
    return true;
}

bool Config::load_or_default(const std::string &path) {
    bool ok = load(path);
    // Always persist defaults so a settings.json exists for the user to edit.
    if (!ok) save(path);
    return ok;
}

} // namespace doko
