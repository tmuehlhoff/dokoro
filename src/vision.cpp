#include "vision.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

namespace doko {

CardDetector::CardDetector(const VisionCfg &vc) : cfg_(vc) {}
CardDetector::~CardDetector() { close(); }

void CardDetector::close() {
    std::lock_guard<std::mutex> lk(frame_mtx_);
    cap_feeder_.release();
    cap_table_.release();
    feeder_frame_.release();
    table_frame_.release();
    opened_ = false;
    net_ready_ = false;
}

bool CardDetector::open_camera(cv::VideoCapture &cap, int cam_id) {
    cap.release();
    // Prefer V4L2 on Bookworm; fall back to default backend.
    bool opened = cap.open(cam_id, cv::CAP_V4L2);
    if (!opened) opened = cap.open(cam_id);
    if (!opened) {
        std::cerr << "[vision] cannot open camera " << cam_id << "\n";
        return false;
    }
    cap.set(cv::CAP_PROP_FRAME_WIDTH, cfg_.width);
    cap.set(cv::CAP_PROP_FRAME_HEIGHT, cfg_.height);
    cap.set(cv::CAP_PROP_FPS, cfg_.fps);
    std::cout << "[vision] opened camera " << cam_id << " "
              << cfg_.width << "x" << cfg_.height << "@" << cfg_.fps << "\n";
    return true;
}

bool CardDetector::open() {
    if (!cfg_.simulate) {
        if (!open_camera(cap_feeder_, cfg_.cam_id_feeder)) return false;
        if (cfg_.cam_mode == CamMode::DUAL &&
            !open_camera(cap_table_, cfg_.cam_id_table)) {
            cap_feeder_.release();
            return false;
        }
    }
    if (!cfg_.onnx_model_path.empty()) {
        net_ready_ = load_onnx();
        if (!net_ready_)
            std::cerr << "[vision] ONNX model not loaded; running in "
                         "detection-disabled mode\n";
    }
    if (!cfg_.labels_path.empty()) load_labels_file(cfg_.labels_path);

    feeder_roi_px_ = to_px(cfg_.roi_feeder, cfg_.width, cfg_.height);
    table_roi_px_ = to_px(cfg_.roi_table, cfg_.width, cfg_.height);

    opened_ = true;
    std::cout << "[vision] detector open (simulate=" << cfg_.simulate
              << ", net=" << net_ready_ << ")\n";
    return true;
}

bool CardDetector::load_onnx() {
    try {
        net_ = cv::dnn::readNetFromONNX(cfg_.onnx_model_path);
        if (net_.empty()) {
            std::cerr << "[vision] readNetFromONNX returned empty net\n";
            return false;
        }
        // Prefer CPU backend/target for Raspberry Pi.
        net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
        std::cout << "[vision] ONNX model loaded: " << cfg_.onnx_model_path
                  << "\n";
        return true;
    } catch (cv::Exception const &e) {
        std::cerr << "[vision] ONNX load error: " << e.what() << "\n";
        return false;
    }
}

bool CardDetector::load_labels_file(const std::string &path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        std::cerr << "[vision] cannot open labels file " << path << "\n";
        return false;
    }
    class_labels_.clear();
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        auto c = parse_card(line);
        if (c) class_labels_.push_back(*c);
    }
    std::cout << "[vision] loaded " << class_labels_.size() << " class labels\n";
    return true;
}

void CardDetector::set_class_labels(const std::vector<Card> &labels) {
    class_labels_ = labels;
}

cv::Rect CardDetector::to_px(const RectI &roi, int width,
                             int height) const {
    cv::Rect r;
    if (roi.valid()) {
        r.x = std::clamp(roi.x, 0, width);
        r.y = std::clamp(roi.y, 0, height);
        r.width = std::clamp(roi.w, 1, width - r.x);
        r.height = std::clamp(roi.h, 1, height - r.y);
    } else {
        r = cv::Rect(0, 0, width, height);
    }
    return r;
}
cv::Mat CardDetector::preprocess(const cv::Mat &roi) {
    cv::Mat resized;
    cv::resize(roi, resized, cv::Size(cfg_.input_width, cfg_.input_height));
    cv::Mat blob;
    cv::dnn::blobFromImage(resized, blob, 1.0 / 255.0,
                           cv::Size(cfg_.input_width, cfg_.input_height),
                           cv::Scalar(0, 0, 0), true, false, CV_32F);
    return blob;
}

int CardDetector::infer_class(const cv::Mat &blob, float &confidence) {
    confidence = 0.0f;
    if (!net_ready_) return -1;
    net_.setInput(blob);
    cv::Mat prob = net_.forward();
    prob = prob.reshape(1, 1);
    double min_val, max_val;
    cv::Point min_loc, max_loc;
    cv::minMaxLoc(prob, &min_val, &max_val, &min_loc, &max_loc);
    confidence = (float)max_val;
    int idx = max_loc.x;
    if (idx < 0 || idx >= (int)class_labels_.size()) return -1;
    return idx;
}

Detection CardDetector::run_inference(const cv::Mat &frame, const cv::Rect &roi) {
    Detection det;
    det.roi = roi;
    det.success = false;
    if (frame.empty()) {
        det.message = "empty frame";
        return det;
    }
    cv::Mat crop = frame(roi);
    if (cfg_.simulate) {
        det.card = class_labels_.empty() ? Card{Suit::HERZ, Rank::ASS}
                                         : class_labels_[0];
        det.confidence = 0.99f;
        det.success = true;
        det.message = "simulate";
        return det;
    }
    if (!net_ready_) {
        det.message = "no model";
        return det;
    }
    cv::Mat blob = preprocess(crop);
    float conf = 0.0f;
    int idx = infer_class(blob, conf);
    if (idx < 0) {
        det.message = "inference failed";
        return det;
    }
    det.card = class_labels_[idx];
    det.confidence = conf;
    det.success = conf >= cfg_.conf_threshold;
    if (!det.success) det.message = "below threshold";
    return det;
}

cv::Mat CardDetector::draw_overlay(cv::Mat frame, const cv::Rect &roi,
                                   const Detection &det) {
    if (frame.empty()) return frame;
    cv::rectangle(frame, roi, cv::Scalar(0, 255, 0), 2);
    cv::putText(frame, det.card.code() + " " +
                             std::to_string((int)(det.confidence * 100)) + "%",
                cv::Point(roi.x, std::max(roi.y - 10, 20)),
                cv::FONT_HERSHEY_SIMPLEX, 0.7, cv::Scalar(0, 255, 0), 2);
    if (!det.message.empty() && !det.success) {
        cv::putText(frame, det.message, cv::Point(roi.x, roi.y + roi.height + 20),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(0, 0, 255), 2);
    }
    return frame;
}

Detection CardDetector::detect_feeder() {
    std::lock_guard<std::mutex> lk(frame_mtx_);
    if (cfg_.simulate) {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(cfg_.settle_ms));
        return run_inference(feeder_frame_, feeder_roi_px_);
    }
    if (!cap_feeder_.isOpened()) {
        Detection d;
        d.message = "feeder camera closed";
        return d;
    }
    cv::Mat frame;
    if (!cap_feeder_.read(frame)) {
        Detection d;
        d.message = "feeder frame grab failed";
        return d;
    }
    feeder_frame_ = frame.clone();
    std::this_thread::sleep_for(
        std::chrono::milliseconds(cfg_.settle_ms));
    return run_inference(feeder_frame_, feeder_roi_px_);
}

Detection CardDetector::detect_table() {
    std::lock_guard<std::mutex> lk(frame_mtx_);
    bool dual = (cfg_.cam_mode == CamMode::DUAL && cap_table_.isOpened());
    cv::Mat &frame = dual ? table_frame_ : feeder_frame_;
    cv::Rect &roi = dual ? table_roi_px_ : feeder_roi_px_;
    cv::VideoCapture &cap = dual ? cap_table_ : cap_feeder_;
    if (cfg_.simulate) {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(cfg_.settle_ms));
        return run_inference(frame, roi);
    }
    if (!cap.isOpened()) {
        Detection d;
        d.message = "table camera closed";
        return d;
    }
    if (!cap.read(frame)) {
        Detection d;
        d.message = "table frame grab failed";
        return d;
    }
    if (dual)
        table_frame_ = frame.clone();
    else
        feeder_frame_ = frame.clone();
    std::this_thread::sleep_for(
        std::chrono::milliseconds(cfg_.settle_ms));
    return run_inference(frame, roi);
}

cv::Mat CardDetector::feeder_frame(bool with_overlay) {
    std::lock_guard<std::mutex> lk(frame_mtx_);
    cv::Mat out;
    if (feeder_frame_.empty()) {
        out = cv::Mat(cfg_.height, cfg_.width, CV_8UC3, cv::Scalar(40, 40, 40));
        cv::putText(out, "NO FEEDER CAM", cv::Point(30, cfg_.height / 2),
                    cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(100, 100, 100), 2);
        return out;
    }
    out = feeder_frame_.clone();
    if (with_overlay) {
        cv::rectangle(out, feeder_roi_px_, cv::Scalar(0, 255, 255), 2);
        cv::putText(out, "FEEDER ROI",
                    cv::Point(feeder_roi_px_.x,
                              feeder_roi_px_.y - 8),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6,
                    cv::Scalar(0, 255, 255), 2);
    }
    return out;
}

cv::Mat CardDetector::table_frame(bool with_overlay) {
    std::lock_guard<std::mutex> lk(frame_mtx_);
    cv::Mat out;
    cv::Mat &src = (cfg_.cam_mode == CamMode::DUAL) ? table_frame_
                                                    : feeder_frame_;
    if (src.empty()) {
        out = cv::Mat(cfg_.height, cfg_.width, CV_8UC3, cv::Scalar(40, 40, 40));
        cv::putText(out, "NO TABLE CAM", cv::Point(30, cfg_.height / 2),
                    cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(100, 100, 100), 2);
        return out;
    }
    out = src.clone();
    cv::Rect roi = (cfg_.cam_mode == CamMode::DUAL) ? table_roi_px_
                                                    : feeder_roi_px_;
    if (with_overlay) {
        cv::rectangle(out, roi, cv::Scalar(0, 255, 255), 2);
        cv::putText(out, "TABLE ROI", cv::Point(roi.x, roi.y - 8),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(0, 255, 255), 2);
    }
    return out;
}

Detection CardDetector::detect_frame(const cv::Mat &frame, const cv::Rect &roi) {
    return run_inference(frame, roi);
}

} // namespace doko


