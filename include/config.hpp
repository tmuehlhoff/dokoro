#ifndef DOKORO_CONFIG_HPP
#define DOKORO_CONFIG_HPP

#include <cstdint>
#include <string>
#include <vector>

#include "card.hpp"

namespace doko {

//------------------------------------------------------------------------------
// Operating modes switchable in the Web UI.
//------------------------------------------------------------------------------
enum class OpMode : uint8_t {
    LOCAL_TABLE_HOST = 0,
    REMOTE_P4_CLIENT,
    REFEREE_MODE,
    AI_BOT_MODE,
};

inline constexpr char const *OP_MODE_NAMES[4] = {
    "LOCAL_TABLE_HOST", "REMOTE_P4_CLIENT", "REFEREE_MODE", "AI_BOT_MODE"};

//------------------------------------------------------------------------------
// Camera configurations.
//------------------------------------------------------------------------------
enum class CamMode : uint8_t {
    SINGLE = 0,
    DUAL = 1,
};

inline constexpr char const *CAM_MODE_NAMES[2] = {"SINGLE", "DUAL"};

//------------------------------------------------------------------------------
// Static default calibration parameters.
//------------------------------------------------------------------------------
struct ConfigDefaults {
    static constexpr int MOTOR_HAT_I2C_BUS = 1;
    static constexpr int MOTOR_HAT_I2C_ADDR = 0x60;
    static constexpr int MOTOR_CHANNEL = 3;
    static constexpr int MOTOR_SPEED_PWM = 180;

    static constexpr int SERVO_GPIO_PIN = 18;
    static constexpr int SERVO_IDLE_DEG = 0;
    static constexpr int SERVO_EJECT_DEG = 20;
    static constexpr int SERVO_MIN_PULSE_US = 500;
    static constexpr int SERVO_MAX_PULSE_US = 2500;
    static constexpr int SERVO_FREQ_HZ = 50;

    static constexpr int T_FEED_MS = 450;
    static constexpr int T_RETURN_MS = 500;
    static constexpr int T_EJECT_MS = 800;
    static constexpr int VISION_SETTLE_MS = 150;

    static constexpr int CAM_ID_FEEDER = 0;
    static constexpr int CAM_ID_TABLE = 1;
    static constexpr int CAM_WIDTH = 640;
    static constexpr int CAM_HEIGHT = 480;
    static constexpr int CAM_FPS = 15;

    static constexpr int ROI_FEEDER_X = 240;
    static constexpr int ROI_FEEDER_Y = 180;
    static constexpr int ROI_FEEDER_W = 200;
    static constexpr int ROI_FEEDER_H = 180;
    static constexpr int ROI_TABLE_X = 240;
    static constexpr int ROI_TABLE_Y = 180;
    static constexpr int ROI_TABLE_W = 200;
    static constexpr int ROI_TABLE_H = 180;

    static constexpr int HTTP_PORT = 8080;
    static constexpr char const *DECK_ID = "dokoro_local";
    static constexpr char const *REMOTE_P4_HOST = "127.0.0.1";
    static constexpr int REMOTE_P4_PORT = 8080;

    static constexpr char const *SETTINGS_PATH = "settings.json";
    static constexpr char const *CONFIG_PATH = "config.json";

    static constexpr bool ARRUT_ENABLED = false;
    static constexpr bool SCHMEISSEREI_ENABLED = false;
    static constexpr bool ZWEITE_DULLE_STICHT = false;
    static constexpr bool KARLCHEN_FANGEN = false;
};


//------------------------------------------------------------------------------
// Runtime configuration (mutable, persisted to settings.json / config.json).
//------------------------------------------------------------------------------
struct RectI {
    int x = 0, y = 0, w = 0, h = 0;
    [[nodiscard]] bool valid() const { return w > 0 && h > 0; }
};

struct Config {
    // I2C Motor HAT
    int motor_hat_i2c_bus = ConfigDefaults::MOTOR_HAT_I2C_BUS;
    int motor_hat_i2c_addr = ConfigDefaults::MOTOR_HAT_I2C_ADDR;
    int motor_channel = ConfigDefaults::MOTOR_CHANNEL;
    int motor_speed_pwm = ConfigDefaults::MOTOR_SPEED_PWM;

    // Servo
    int servo_gpio_pin = ConfigDefaults::SERVO_GPIO_PIN;
    int servo_idle_deg = ConfigDefaults::SERVO_IDLE_DEG;
    int servo_eject_deg = ConfigDefaults::SERVO_EJECT_DEG;
    int servo_min_pulse_us = ConfigDefaults::SERVO_MIN_PULSE_US;
    int servo_max_pulse_us = ConfigDefaults::SERVO_MAX_PULSE_US;
    int servo_freq_hz = ConfigDefaults::SERVO_FREQ_HZ;

    // Timings (ms)
    int t_feed_ms = ConfigDefaults::T_FEED_MS;
    int t_return_ms = ConfigDefaults::T_RETURN_MS;
    int t_eject_ms = ConfigDefaults::T_EJECT_MS;
    int vision_settle_ms = ConfigDefaults::VISION_SETTLE_MS;

    // Camera
    CamMode cam_mode = CamMode::SINGLE;
    int cam_id_feeder = ConfigDefaults::CAM_ID_FEEDER;
    int cam_id_table = ConfigDefaults::CAM_ID_TABLE;
    int cam_width = ConfigDefaults::CAM_WIDTH;
    int cam_height = ConfigDefaults::CAM_HEIGHT;
    int cam_fps = ConfigDefaults::CAM_FPS;
    RectI roi_feeder{ConfigDefaults::ROI_FEEDER_X, ConfigDefaults::ROI_FEEDER_Y,
                     ConfigDefaults::ROI_FEEDER_W, ConfigDefaults::ROI_FEEDER_H};
    RectI roi_table{ConfigDefaults::ROI_TABLE_X, ConfigDefaults::ROI_TABLE_Y,
                    ConfigDefaults::ROI_TABLE_W, ConfigDefaults::ROI_TABLE_H};

    // Network
    int http_port = static_cast<int>(ConfigDefaults::HTTP_PORT);
    std::string deck_id = ConfigDefaults::DECK_ID;
    std::string remote_p4_host = ConfigDefaults::REMOTE_P4_HOST;
    int remote_p4_port = ConfigDefaults::REMOTE_P4_PORT;

    // Paths
    std::string settings_path = ConfigDefaults::SETTINGS_PATH;
    std::string config_path = ConfigDefaults::CONFIG_PATH;
    std::string onnx_model_path = "model.onnx";

    // Amateur rule toggles
    bool arrut_enabled = ConfigDefaults::ARRUT_ENABLED;
    bool schmeisserei_enabled = ConfigDefaults::SCHMEISSEREI_ENABLED;
    bool zweite_dulle_sticht = ConfigDefaults::ZWEITE_DULLE_STICHT;
    bool karlchen_fangen = ConfigDefaults::KARLCHEN_FANGEN;

    // Operating mode
    OpMode mode = OpMode::LOCAL_TABLE_HOST;

    // Persistence
    bool load(const std::string &path);
    bool save(const std::string &path) const;
    bool load_or_default(const std::string &path);
};

} // namespace doko

#endif // DOKORO_CONFIG_HPP
