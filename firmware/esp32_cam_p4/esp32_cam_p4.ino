/*
 * Dokoro ESP32-CAM remote P4 client (AI-Thinker).
 *
 * Captures a JPEG frame and POSTs it to the Dokoro Pi:
 *   POST http://<DOKORO_PI_IP>:8080/api/v1/remote/scan-frame
 *
 * Features:
 *   - Wi-Fi station mode
 *   - Physical trigger button (GPIO default 13, active-low, INPUT_PULLUP)
 *   - Optional continuous / auto-trigger mode (interval in ms)
 *   - Flash LED pulse before capture (configurable GPIO)
 *   - JPEG quality / framesize tuning
 *
 * NOTE (AI-Thinker): the onboard flash LED shares GPIO 4 with camera data
 * pin Y2. To keep the camera working, the default FLASH_LED_GPIO is set to a
 * free GPIO (14) for an external LED. Set FLASH_LED_GPIO to 4 only if you do
 * not need Y2 (camera will lose a data bit) or have modified the board.
 */
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_camera.h>
#include <soc/soc.h>
#include <soc/rtc_cntl_reg.h>

// ---------------------------------------------------------------------------
// User configuration — edit these for your installation.
// ---------------------------------------------------------------------------
const char *WIFI_SSID = "YOUR_SSID";
const char *WIFI_PASSWORD = "YOUR_PASSWORD";

// Dokoro Pi address (the LOCAL_TABLE_HOST running the C++ web server).
const char *DOKORO_PI_IP = "192.168.1.42";
const uint16_t DOKORO_PI_PORT = 8080;

// Camera trigger button (active low).
const uint8_t TRIGGER_GPIO = 13;

// Flash LED pulse (external LED recommended on AI-Thinker).
const uint8_t FLASH_LED_GPIO = 14;
const bool USE_FLASH_LED = true;

// Auto-trigger: capture & POST every AUTO_INTERVAL_MS when > 0.
// Set to 0 to use only the physical button.
const uint32_t AUTO_INTERVAL_MS = 0;

// ---------------------------------------------------------------------------
// AI-Thinker camera pinout.
// ---------------------------------------------------------------------------
#define PWDN_GPIO_NUM 32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM 0
#define SIOD_GPIO_NUM 26
#define SIOC_GPIO_NUM 27
#define Y9_GPIO_NUM 35
#define Y8_GPIO_NUM 34
#define Y7_GPIO_NUM 39
#define Y6_GPIO_NUM 36
#define Y5_GPIO_NUM 19
#define Y4_GPIO_NUM 18
#define Y3_GPIO_NUM 5
#define Y2_GPIO_NUM 4
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM 23
#define PCLK_GPIO_NUM 21

static bool camera_ready = false;
static uint32_t last_auto_trigger = 0;
static bool last_button_state = HIGH;

static void flash_pulse(int ms) {
#if USE_FLASH_LED
    if (FLASH_LED_GPIO != 0) {  // GPIO 0 is XCLK; never drive it
        digitalWrite(FLASH_LED_GPIO, HIGH);
        delay(ms);
        digitalWrite(FLASH_LED_GPIO, LOW);
    }
#endif
}
static bool init_camera() {
    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer = LEDC_TIMER_0;
    config.pin_d0 = Y2_GPIO_NUM;
    config.pin_d1 = Y3_GPIO_NUM;
    config.pin_d2 = Y4_GPIO_NUM;
    config.pin_d3 = Y5_GPIO_NUM;
    config.pin_d4 = Y6_GPIO_NUM;
    config.pin_d5 = Y7_GPIO_NUM;
    config.pin_d6 = Y8_GPIO_NUM;
    config.pin_d7 = Y9_GPIO_NUM;
    config.pin_xclk = XCLK_GPIO_NUM;
    config.pin_pclk = PCLK_GPIO_NUM;
    config.pin_vsync = VSYNC_GPIO_NUM;
    config.pin_href = HREF_GPIO_NUM;
    config.pin_sscb_sda = SIOD_GPIO_NUM;
    config.pin_sscb_scl = SIOC_GPIO_NUM;
    config.pin_pwdn = PWDN_GPIO_NUM;
    config.pin_reset = RESET_GPIO_NUM;
    config.xclk_freq_hz = 20000000;
    config.pixel_format = PIXFORMAT_JPEG;
    config.frame_size = FRAMESIZE_QVGA;  // 320x240 — good compromise
    config.jpeg_quality = 12;            // 0..63, lower = better quality
    config.fb_count = 1;

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("Camera init failed (0x%x)\n", err);
        return false;
    }
    sensor_t *s = esp_camera_sensor_get();
    s->set_hmirror(s, 1);   // mirror so the Pi sees the card right-side up
    camera_ready = true;
    return true;
}

static String server_url() {
    String u = "http://";
    u += DOKORO_PI_IP;
    u += ":";
    u += DOKORO_PI_PORT;
    u += "/api/v1/remote/scan-frame";
    return u;
}

static bool post_jpeg(const uint8_t *buf, size_t len) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("WiFi not connected");
        return false;
    }
    HTTPClient http;
    http.begin(server_url());
    http.addHeader("Content-Type",
                   "multipart/form-data; boundary=----DokoroBoundary");
    http.setTimeout(10000);

    String body;
    body.reserve(len + 256);
    body += "------DokoroBoundary\r\n";
    body += "Content-Disposition: form-data; name=\"image\"; filename=\"frame.jpg\"\r\n";
    body += "Content-Type: image/jpeg\r\n\r\n";
    body.concat((const char *)buf, len);   // append raw jpeg bytes
    body += "\r\n------DokoroBoundary--\r\n";

    int code = http.POST((const uint8_t *)body.c_str(), body.length());
    String payload = http.getString();
    http.end();

    Serial.printf("POST -> HTTP %d: %s\n", code, payload.c_str());
    return code >= 200 && code < 300;
}

static bool capture_and_post() {
    if (!camera_ready) return false;
    flash_pulse(50);  // pulse flash before capture
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
        Serial.println("Frame buffer capture failed");
        return false;
    }
    bool ok = post_jpeg(fb->buf, fb->len);
    esp_camera_fb_return(fb);
    return ok;
}

void setup() {
    WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);  // disable brownout detector
    Serial.begin(115200);

    pinMode(TRIGGER_GPIO, INPUT_PULLUP);
#if USE_FLASH_LED
    if (FLASH_LED_GPIO != 0) {
        pinMode(FLASH_LED_GPIO, OUTPUT);
        digitalWrite(FLASH_LED_GPIO, LOW);
    }
#endif

    Serial.println("\n[esp32-cam] Dokoro remote P4 client");
    Serial.print("Connecting to WiFi ");
    Serial.println(WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    uint8_t tries = 0;
    while (WiFi.status() != WL_CONNECTED && tries < 40) {
        delay(500);
        Serial.print(".");
        tries++;
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println(" WiFi failed");
        while (true) { delay(1000); }
    }
    Serial.println("");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    Serial.print("Posting to: ");
    Serial.println(server_url());

    if (!init_camera()) {
        Serial.println("Camera init failed — continuing without camera");
    } else {
        Serial.println("Camera ready");
    }
}

void loop() {
    bool button_pressed = (digitalRead(TRIGGER_GPIO) == LOW);

    // Debounced button trigger (falling edge).
    if (button_pressed && !last_button_state) {
        Serial.println("Trigger button pressed");
        flash_pulse(50);
        capture_and_post();
        delay(400);  // debounce / avoid double-trigger
    }
    last_button_state = button_pressed;

    // Auto-trigger mode.
    if (AUTO_INTERVAL_MS > 0 && camera_ready) {
        uint32_t now = millis();
        if (now - last_auto_trigger >= AUTO_INTERVAL_MS) {
            last_auto_trigger = now;
            capture_and_post();
        }
    }

    delay(50);
}

