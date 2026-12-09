#include "hw_controller.hpp"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cmath>
#include <cstring>
#include <iostream>
#include <thread>

#ifdef HAVE_LGPIO
#include <lgpio.h>
#endif

namespace doko {

//==============================================================================
// Pca9685
//==============================================================================
Pca9685::Pca9685(int bus, int addr) : bus_(bus), addr_(addr) {}
Pca9685::~Pca9685() { close(); }

void Pca9685::msleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

bool Pca9685::write8(uint8_t reg, uint8_t val) {
    if (fd_ < 0) return false;
    uint8_t buf[2] = {reg, val};
    if (::write(fd_, buf, 2) != 2) {
        std::cerr << "[pca9685] write reg 0x" << std::hex << (int)reg
                  << " failed\n";
        return false;
    }
    return true;
}

bool Pca9685::read8(uint8_t reg, uint8_t &val) {
    if (fd_ < 0) return false;
    if (::write(fd_, &reg, 1) != 1) return false;
    if (::read(fd_, &val, 1) != 1) return false;
    return true;
}

bool Pca9685::open() {
    if (fd_ >= 0) return true;
    std::string dev = "/dev/i2c-" + std::to_string(bus_);
    fd_ = ::open(dev.c_str(), O_RDWR);
    if (fd_ < 0) {
        std::cerr << "[pca9685] cannot open " << dev << "\n";
        return false;
    }
    if (::ioctl(fd_, I2C_SLAVE, addr_) < 0) {
        std::cerr << "[pca9685] cannot select slave 0x" << std::hex << addr_
                  << "\n";
        ::close(fd_);
        fd_ = -1;
        return false;
    }
    write8(Pca9685Reg::MODE1, 0x00);
    msleep(1);
    return true;
}
void Pca9685::close() {
    if (fd_ >= 0) {
        for (uint8_t ch = 0; ch < 16; ++ch) set_off(ch);
        ::close(fd_);
        fd_ = -1;
    }
}

bool Pca9685::set_freq(double freq_hz) {
    if (fd_ < 0) return false;
    if (freq_hz <= 0.0) freq_hz = 1000.0;
    double prescaleval = 25000000.0 / 4096.0 / freq_hz - 1.0;
    int prescale = (int)std::floor(prescaleval + 0.5);
    if (prescale < 3) prescale = 3;
    if (prescale > 255) prescale = 255;
    uint8_t oldmode = 0;
    if (!read8(Pca9685Reg::MODE1, oldmode)) return false;
    uint8_t newmode = (oldmode & 0x7F) | 0x10; // sleep
    if (!write8(Pca9685Reg::MODE1, newmode)) return false;
    if (!write8(Pca9685Reg::PRESCALE, (uint8_t)prescale)) return false;
    if (!write8(Pca9685Reg::MODE1, oldmode)) return false;
    msleep(5);
    write8(Pca9685Reg::MODE1, oldmode | 0xA0); // restart + autoincrement
    return true;
}

bool Pca9685::set_pwm(uint8_t channel, uint16_t on, uint16_t off) {
    if (fd_ < 0 || channel > 15) return false;
    uint8_t base = Pca9685Reg::LED_ON_L(channel);
    uint8_t buf[5] = {base, (uint8_t)(on & 0xFF), (uint8_t)(on >> 8),
                      (uint8_t)(off & 0xFF), (uint8_t)(off >> 8)};
    return ::write(fd_, buf, 5) == 5;
}

bool Pca9685::set_duty(uint8_t channel, double duty) {
    if (duty < 0.0) duty = 0.0;
    if (duty > 1.0) duty = 1.0;
    uint16_t val = (uint16_t)(duty * 4095.0);
    return set_pwm(channel, 0, val);
}

bool Pca9685::set_on(uint8_t channel) {
    if (fd_ < 0 || channel > 15) return false;
    return set_pwm(channel, 4096, 0);
}

bool Pca9685::set_off(uint8_t channel) {
    if (fd_ < 0 || channel > 15) return false;
    return set_pwm(channel, 0, 0);
}

//==============================================================================
// ServoLgpio
//==============================================================================
ServoLgpio::ServoLgpio(int gpio_pin, int min_pulse_us, int max_pulse_us,
                       int freq_hz)
    : gpio_pin_(gpio_pin), min_pulse_us_(min_pulse_us),
      max_pulse_us_(max_pulse_us), freq_hz_(freq_hz) {}
ServoLgpio::~ServoLgpio() { close(); }

double ServoLgpio::pulse_us_to_duty(int us) const {
    double period_us = 1e6 / (double)freq_hz_;
    double duty = (double)us / period_us * 100.0;
    if (duty < 0.0) duty = 0.0;
    if (duty > 100.0) duty = 100.0;
    return duty;
}

bool ServoLgpio::open() {
#ifdef HAVE_LGPIO
    if (handle_ >= 0) return true;
    handle_ = lgGpioChipOpen(0);
    if (handle_ < 0) {
        std::cerr << "[servo] cannot open gpiochip0\n";
        return false;
    }
    if (lgGpioClaimOutput(handle_, 0, gpio_pin_, 0) != 0) {
        std::cerr << "[servo] cannot claim gpio " << gpio_pin_ << "\n";
        return false;
    }
    return set_angle(0.0);
#else
    (void)gpio_pin_;
    handle_ = 0;
    return true;
#endif
}

void ServoLgpio::close() {
#ifdef HAVE_LGPIO
    if (handle_ >= 0) {
        lgTxPwm(handle_, gpio_pin_, 0, 0);
        lgGpioFree(handle_, gpio_pin_);
        lgGpioChipClose(handle_);
        handle_ = -1;
    }
#endif
}

bool ServoLgpio::set_angle(double deg) {
    if (deg < 0.0) deg = 0.0;
    if (deg > 180.0) deg = 180.0;
    int us = min_pulse_us_ +
             (int)std::round((deg / 180.0) * (double)(max_pulse_us_ - min_pulse_us_));
    return set_pulse_us(us);
}

bool ServoLgpio::set_pulse_us(int us) {
#ifdef HAVE_LGPIO
    if (handle_ < 0) return false;
    double duty = pulse_us_to_duty(us);
    return lgTxPwm(handle_, gpio_pin_, (double)freq_hz_, duty) == 0;
#else
    std::cout << "[servo(stub)] gpio" << gpio_pin_ << " pulse " << us << "us\n";
    return true;
#endif
}

//==============================================================================
// DokoroHardwareController
//==============================================================================
DokoroHardwareController::DokoroHardwareController(Config &cfg) : cfg_(cfg) {
    pca_ = std::make_unique<Pca9685>(cfg.motor_hat_i2c_bus,
                                     cfg.motor_hat_i2c_addr);
    servo_ = std::make_unique<ServoLgpio>(cfg.servo_gpio_pin,
                                          cfg.servo_min_pulse_us,
                                          cfg.servo_max_pulse_us,
                                          cfg.servo_freq_hz);
}

DokoroHardwareController::~DokoroHardwareController() { shutdown(); }

bool DokoroHardwareController::init(bool simulate_hw) {
    simulate_hw_ = simulate_hw;
    if (simulate_hw_) {
        std::cout << "[hw] simulate-hw mode: no I2C/GPIO access\n";
        return true;
    }
    bool ok = pca_->open();
    if (!ok) {
        std::cerr << "[hw] PCA9685 open failed; check I2C bus / address\n";
        set_state_locked(HwState::ERROR);
        return false;
    }
    pca_->set_freq(1000.0);
    ok = servo_->open();
    if (!ok) {
        std::cerr << "[hw] servo (lgpio) open failed; check liblgpio / permissions\n";
    }
    motor_stop_locked();
    servo_angle_locked(cfg_.servo_idle_deg);
    set_state_locked(HwState::IDLE);
    stop_requested_ = false;
    std::cout << "[hw] initialised (bus=" << cfg_.motor_hat_i2c_bus
              << ", addr=0x" << std::hex << cfg_.motor_hat_i2c_addr
              << ", channel M" << cfg_.motor_channel
              << ", servo GPIO " << cfg_.servo_gpio_pin << ")\n";
    return true;
}

void DokoroHardwareController::shutdown() {
    if (simulate_hw_) return;
    std::lock_guard<std::mutex> lk(mtx_);
    motor_stop_locked();
    servo_angle_locked(cfg_.servo_idle_deg);
    set_state_locked(HwState::IDLE);
    pca_->close();
    servo_->close();
}

HwState DokoroHardwareController::state() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return state_;
}

bool DokoroHardwareController::is_busy() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return state_ != HwState::IDLE && state_ != HwState::ERROR;
}

bool DokoroHardwareController::sleep_ms_interruptible(int ms) {
    auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < end) {
        if (stop_requested_.load()) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

void DokoroHardwareController::set_state_locked(HwState s) { state_ = s; }

bool DokoroHardwareController::motor_dir_locked(MotorDir dir, int speed_pwm) {
    if (speed_pwm < 0) speed_pwm = 0;
    if (speed_pwm > 255) speed_pwm = 255;
    if (simulate_hw_) {
        std::cout << "[hw(stub)] motor dir=" << (int)dir
                  << " speed=" << speed_pwm << "\n";
        return true;
    }
    if (!pca_ || !pca_->is_open()) return false;
    int idx = cfg_.motor_channel - 1;
    if (idx < 0 || idx > 3) return false;
    const MotorPins &mp = MOTOR_PIN_MAP[idx];
    double duty = (double)speed_pwm / 255.0;
    switch (dir) {
        case MotorDir::FORWARD:
            pca_->set_on((uint8_t)mp.in1);
            pca_->set_off((uint8_t)mp.in2);
            pca_->set_duty((uint8_t)mp.pwm, duty);
            break;
        case MotorDir::BACKWARD:
            pca_->set_off((uint8_t)mp.in1);
            pca_->set_on((uint8_t)mp.in2);
            pca_->set_duty((uint8_t)mp.pwm, duty);
            break;
        case MotorDir::BRAKE:
            pca_->set_on((uint8_t)mp.in1);
            pca_->set_on((uint8_t)mp.in2);
            pca_->set_off((uint8_t)mp.pwm);
            break;
        case MotorDir::RELEASE:
        default:
            pca_->set_off((uint8_t)mp.in1);
            pca_->set_off((uint8_t)mp.in2);
            pca_->set_off((uint8_t)mp.pwm);
            break;
    }
    return true;
}

bool DokoroHardwareController::motor_stop_locked() {
    return motor_dir_locked(MotorDir::RELEASE, 0);
}

bool DokoroHardwareController::servo_angle_locked(int deg) {
    if (simulate_hw_) {
        std::cout << "[hw(stub)] servo angle=" << deg << "deg\n";
        return true;
    }
    return servo_->set_angle((double)deg);
}

bool DokoroHardwareController::feed_to_scan() {
    std::lock_guard<std::mutex> lk(mtx_);
    set_state_locked(HwState::FEEDING);
    bool ok = motor_dir_locked(MotorDir::FORWARD, cfg_.motor_speed_pwm);
    if (ok) ok = sleep_ms_interruptible(cfg_.t_feed_ms);
    motor_stop_locked();
    set_state_locked(HwState::IDLE);
    return ok;
}

bool DokoroHardwareController::return_to_top() {
    std::lock_guard<std::mutex> lk(mtx_);
    set_state_locked(HwState::RETURNING);
    bool ok = motor_dir_locked(MotorDir::BACKWARD, cfg_.motor_speed_pwm);
    if (ok) ok = sleep_ms_interruptible(cfg_.t_return_ms);
    motor_stop_locked();
    set_state_locked(HwState::IDLE);
    return ok;
}

bool DokoroHardwareController::eject_card() {
    std::lock_guard<std::mutex> lk(mtx_);
    set_state_locked(HwState::EJECTING);
    bool ok = servo_angle_locked(cfg_.servo_eject_deg);
    if (ok) {
        ok = motor_dir_locked(MotorDir::FORWARD, cfg_.motor_speed_pwm);
        if (ok) ok = sleep_ms_interruptible(cfg_.t_eject_ms);
        motor_stop_locked();
    }
    servo_angle_locked(cfg_.servo_idle_deg);
    set_state_locked(HwState::IDLE);
    return ok;
}

ScanResult DokoroHardwareController::scan_one_card(DetectFn detect) {
    ScanResult res;
    res.timestamp = std::chrono::steady_clock::now();
    {
        std::lock_guard<std::mutex> lk(mtx_);
        set_state_locked(HwState::SCANNING);
    }
    bool ok = feed_to_scan();  // locks internally, ends in IDLE
    if (ok) ok = sleep_ms_interruptible(cfg_.vision_settle_ms);
    if (ok && detect) {
        res = detect();  // run vision without holding the hw lock
        std::lock_guard<std::mutex> lk(mtx_);
        set_state_locked(HwState::IDLE);
    } else {
        std::lock_guard<std::mutex> lk(mtx_);
        set_state_locked(HwState::IDLE);
        res.success = false;
        res.message = ok ? "detection skipped" : "feed failed";
    }
    if (res.success) res.message = "scanned " + res.card.code();
    return res;
}

bool DokoroHardwareController::find_and_eject(const Card &target,
                                              int max_attempts, DetectFn detect) {
    if (max_attempts < 1) max_attempts = 1;
    int attempted = 0;
    while (attempted < max_attempts && !stop_requested_.load()) {
        ScanResult res = scan_one_card(detect);
        attempted++;
        if (!res.success) {
            std::cerr << "[hw] scan failed: " << res.message << "\n";
            return_to_top();
            continue;
        }
        if (res.card == target) {
            bool ok = eject_card();
            if (ok) std::cout << "[hw] ejected target " << target.code() << "\n";
            return ok;
        }
        std::cout << "[hw] non-match " << res.card.code()
                  << " (target " << target.code() << "), returning to top\n";
        return_to_top();
    }
    return false;
}

void DokoroHardwareController::set_timings(int t_feed_ms, int t_return_ms,
                                           int t_eject_ms,
                                           int vision_settle_ms) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (t_feed_ms >= 0) cfg_.t_feed_ms = t_feed_ms;
    if (t_return_ms >= 0) cfg_.t_return_ms = t_return_ms;
    if (t_eject_ms >= 0) cfg_.t_eject_ms = t_eject_ms;
    if (vision_settle_ms >= 0) cfg_.vision_settle_ms = vision_settle_ms;
}

void DokoroHardwareController::set_servo_angles(int idle_deg, int eject_deg) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (idle_deg >= 0) cfg_.servo_idle_deg = idle_deg;
    if (eject_deg >= 0) cfg_.servo_eject_deg = eject_deg;
    if (!simulate_hw_) servo_angle_locked(cfg_.servo_idle_deg);
}

void DokoroHardwareController::set_motor_speed(int pwm) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (pwm >= 0 && pwm <= 255) cfg_.motor_speed_pwm = pwm;
}

} // namespace doko

