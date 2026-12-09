#ifndef DOKORO_VISION_HPP
#define DOKORO_VISION_HPP

#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "card.hpp"
#include "config.hpp"

namespace doko {

struct Detection {
    Card card;
    float confidence = 0.0f;
    cv::Rect roi;
    std::string message;
    bool success = false;
};

struct VisionCfg {
    bool simulate = false;
    std::string onnx_model_path = "model.onnx";
    std::string labels_path = "labels.txt";
    CamMode cam_mode = CamMode::SINGLE;
    int cam_id_feeder = 0;
    int cam_id_table = 1;
    int width = 640;
    int height = 480;
    int fps = 15;
    RectI roi_feeder{};
    RectI roi_table{};
    int settle_ms = 150;
    int input_width = 224;
    int input_height = 224;
    float conf_threshold = 0.5f;
};

class CardDetector {
  public:
    CardDetector(const VisionCfg &vc);
    ~CardDetector();
    CardDetector(const CardDetector &) = delete;
    CardDetector &operator=(const CardDetector &) = delete;

    bool open();
    void close();
    [[nodiscard]] bool is_open() const { return opened_; }
    [[nodiscard]] bool simulate() const { return cfg_.simulate; }

    Detection detect_feeder();
    Detection detect_table();

    cv::Mat feeder_frame(bool with_overlay = true);
    cv::Mat table_frame(bool with_overlay = true);

    void set_class_labels(const std::vector<Card> &labels);
    [[nodiscard]] const std::vector<Card> &class_labels() const {
        return class_labels_;
    }

    // Pixel ROIs for the current frame size.
    [[nodiscard]] cv::Rect feeder_roi_px() const { return feeder_roi_px_; }
    [[nodiscard]] cv::Rect table_roi_px() const { return table_roi_px_; }

    // Run detection on an arbitrary frame + ROI (used by the scan-frame API).
    Detection detect_frame(const cv::Mat &frame, const cv::Rect &roi);

    // Convert a normalized RectI to pixel coordinates for a given frame size.
    cv::Rect to_px(const RectI &roi, int width, int height) const;

  private:
    VisionCfg cfg_;
    bool opened_ = false;
    bool net_ready_ = false;

    cv::VideoCapture cap_feeder_;
    cv::VideoCapture cap_table_;
    cv::dnn::Net net_;
    std::vector<Card> class_labels_;

    std::mutex frame_mtx_;
    cv::Mat feeder_frame_;
    cv::Mat table_frame_;
    cv::Rect feeder_roi_px_;
    cv::Rect table_roi_px_;

    bool open_camera(cv::VideoCapture &cap, int cam_id);
    bool load_onnx();
    bool load_labels_file(const std::string &path);
    cv::Mat preprocess(const cv::Mat &roi);
    int infer_class(const cv::Mat &blob, float &confidence);
    Detection run_inference(const cv::Mat &frame, const cv::Rect &roi);
    cv::Mat draw_overlay(cv::Mat frame, const cv::Rect &roi,
                         const Detection &det);
};

} // namespace doko

#endif // DOKORO_VISION_HPP
