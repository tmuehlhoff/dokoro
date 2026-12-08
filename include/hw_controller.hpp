#ifndef DOKORO_HW_CONTROLLER_HPP
#define DOKORO_HW_CONTROLLER_HPP

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "card.hpp"
#include "config.hpp"

namespace doko {

struct Pca9685Reg {
    static constexpr uint8_t MODE1 = 0x00;
    static constexpr uint8_t MODE2 = 0x01;
    static constexpr uint8_t SUBADR1 = 0x02;
    static constexpr uint8_t SUBADR2 = 0x03;
    static constexpr uint8_t SUBADR3 = 0x04;
    static constexpr uint8_t PRESCALE = 0xFE;
    static constexpr uint8_t LED0_ON_L = 0x06;
    static constexpr uint8_t LED_ON_L(uint8_t ch) {
        return LED0_ON_L + 4 * ch;
    }
};

struct MotorPins {
    int pwm;
    int in1;
    int in2;
};

inline constexpr MotorPins MOTOR_PIN_MAP[4] = {
    {8, 9, 10},   // M1
    {13, 12, 11}, // M2
    {2, 3, 4},    // M3  <- default terminal
    {5, 6, 7},    // M4
};

enum class MotorDir : uint8_t { RELEASE = 0, FORWARD = 1, BACKWARD = 2, BRAKE = 3 };

class Pca9685 {
  public:
    Pca9685(int bus = 1, int addr = 0x60);
    ~Pca9685();
    Pca9685(const Pca9685 &) = delete;
    Pca9685 &operator=(const Pca9685 &) = delete;
    bool open();
    void close();
    [[nodiscard]] bool is_open() const { return fd_ >= 0; }
    bool set_freq(double freq_hz);
    bool set_pwm(uint8_t channel, uint16_t on, uint16_t off);
    bool set_duty(uint8_t channel, double duty);
    bool set_on(uint8_t channel);
    bool set_off(uint8_t channel);
    [[nodiscard]] int addr() const { return addr_; }
    [[nodiscard]] int bus() const { return bus_; }

  private:
    int fd_ = -1;
    int bus_ = 1;
    int addr_ = 0x60;
    bool write8(uint8_t reg, uint8_t val);
    bool read8(uint8_t reg, uint8_t &val);
    void msleep(int ms);
//------------------------------------------------------------------------------
// SG90 servo driver via liblgpio (BCM GPIO numbering). External 5V regulator.
//------------------------------------------------------------------------------
class ServoLgpio {
  public:
    ServoLgpio(int gpio_pin = 18,
               int min_pulse_us = 500,
               int max_pulse_us = 2500,
               int freq_hz = 50);
    ~ServoLgpio();
    ServoLgpio(const ServoLgpio &) = delete;
    ServoLgpio &operator=(const ServoLgpio &) = delete;
    bool open();
    void close();
    [[nodiscard]] bool is_open() const { return handle_ >= 0; }
    bool set_angle(double deg);
    bool set_pulse_us(int us);

  private:
    int handle_ = -1;
    int gpio_pin_ = 18;
    int min_pulse_us_ = 500;
    int max_pulse_us_ = 2500;
    int freq_hz_ = 50;
    double pulse_us_to_duty(int us) const;
};

//------------------------------------------------------------------------------
// Hardware state machine states.
//------------------------------------------------------------------------------
enum class HwState : uint8_t {
    IDLE,
    FEEDING,
    SCANNING,
    RETURNING,
    EJECTING,
    ERROR,
};

static constexpr char const *HW_STATE_NAMES[7] = {
    "IDLE", "FEEDING", "SCANNING", "RETURNING", "EJECTING", "ERROR"};

//------------------------------------------------------------------------------
struct ScanResult {
    bool success = false;
    Card card;
    std::string message;
    double confidence = 0.0;
    std::chrono::steady_clock::time_point timestamp;
};

//------------------------------------------------------------------------------
class DokoroHardwareController {
  public:
    using DetectFn = std::function<ScanResult()>;

    DokoroHardwareController(const Config &cfg);
    ~DokoroHardwareController();
    DokoroHardwareController(const DokoroHardwareController &) = delete;
    DokoroHardwareController &operator=(const DokoroHardwareController &) = delete;

    bool init(bool simulate_hw);
    void shutdown();
    [[nodiscard]] HwState state() const;
    [[nodiscard]] bool simulate_hw() const { return simulate_hw_; }
    [[nodiscard]] bool is_busy() const;

    bool feed_to_scan();
    bool return_to_top();
    bool eject_card();

    ScanResult scan_one_card(DetectFn detect);
    bool find_and_eject(const Card &target, int max_attempts,
                        DetectFn detect);

    void set_detect_fn(DetectFn fn) { detect_fn_ = std::move(fn); }

    void set_timings(int t_feed_ms, int t_return_ms, int t_eject_ms,
                     int vision_settle_ms);
    void set_servo_angles(int idle_deg, int eject_deg);
    void set_motor_speed(int pwm);

  private:
    const Config &cfg_;
    bool simulate_hw_ = false;
    mutable std::mutex mtx_;
    HwState state_ = HwState::IDLE;
    std::atomic<bool> stop_requested_{false};

    std::unique_ptr<Pca9685> pca_;
    std::unique_ptr<ServoLgpio> servo_;

    DetectFn detect_fn_;

    bool motor_dir_locked(MotorDir dir, int speed_pwm);
    bool motor_stop_locked();
    bool servo_angle_locked(int deg);

    bool sleep_ms_interruptible(int ms);
    void set_state_locked(HwState s);
};

} // namespace doko

#endif // DOKORO_HW_CONTROLLER_HPP
