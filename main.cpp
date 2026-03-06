#include "opencv2/opencv.hpp"
#include "common.h"
#include "slider.h"
#include "controls_manager.h"

#include "spaces.h"

#include <iostream>
#include <algorithm>

static constexpr const char* MAIN_WINDOW_NAME = "Image Processing";

// ============================================================================
// Global flag — set by ControlsManager callback whenever a trackbar moves
// ============================================================================
static bool g_needsUpdate = true;

// ============================================================================
// Processing functions
// ============================================================================

void bi_level_color_map(const cv::Mat &src, cv::Mat &dst, ControlsManager &controls) {
    int threshold = controls.getEffective("Threshold");

    for (int i = 0; i < src.rows; ++i)
        for (int j = 0; j < src.cols; ++j)
            dst.at<uchar>(i, j) = src.at<uchar>(i, j) > threshold ? 255 : 0;
}

void negative(const cv::Mat &src, cv::Mat &dst) {
    for (int i = 0; i < src.rows; ++i)
        for (int j = 0; j < src.cols; ++j)
            dst.at<uchar>(i, j) = 255 - src.at<uchar>(i, j);
}

void additive_factor(const cv::Mat &src, cv::Mat &dst, ControlsManager &controls) {
    // Slider 0-255 maps to -128..+127
    int factor = controls.getEffective("Additive Factor") - 128;

    for (int i = 0; i < src.rows; ++i) {
        for (int j = 0; j < src.cols; ++j) {
            int val = src.at<uchar>(i, j) + factor;
            dst.at<uchar>(i, j) = static_cast<uchar>(std::clamp(val, 0, 255));
        }
    }
}

// Helper to reload image and recreate output buffer
bool loadImage(const std::string& path, cv::Mat& img, cv::Mat& outImg) {
    cv::Mat newImg = FileUtils::readImage(path, cv::IMREAD_GRAYSCALE);
    if (newImg.empty()) {
        ERROR("Failed to load image: {}", path);
        return false;
    }
    img = newImg;
    outImg = cv::Mat(img.rows, img.cols, CV_8UC1);
    g_needsUpdate = true;
    DEBUG("Image loaded: {} ({}x{})", path, img.cols, img.rows);
    return true;
}

static cv::Mat ensureBgr(const cv::Mat& image) {
    if (image.channels() == 3) {
        return image.clone();
    }

    cv::Mat converted;
    cv::cvtColor(image, converted, cv::COLOR_GRAY2BGR);
    return converted;
}

static void renderSideBySide(const cv::Mat& src, const cv::Mat& dst) {
    if (src.empty() || dst.empty()) {
        return;
    }

    cv::Mat left = ensureBgr(src);
    cv::Mat right = ensureBgr(dst);

    if (right.size() != left.size()) {
        cv::resize(right, right, left.size(), 0.0, 0.0, cv::INTER_NEAREST);
    }

    cv::putText(left, "Input", cv::Point(16, 36), cv::FONT_HERSHEY_SIMPLEX, 1.0,
                cv::Scalar(0, 255, 0), 2, cv::LINE_AA);
    cv::putText(right, "Output", cv::Point(16, 36), cv::FONT_HERSHEY_SIMPLEX, 1.0,
                cv::Scalar(0, 255, 0), 2, cv::LINE_AA);

    cv::Mat combined;
    cv::hconcat(left, right, combined);
    cv::imshow(MAIN_WINDOW_NAME, combined);
}

static bool hasQtBackend() {
    const std::string info = cv::getBuildInformation();
    const bool hasGuiSection = info.find("GUI:") != std::string::npos;
    const bool hasQt = info.find("QT") != std::string::npos;
    return hasGuiSection && hasQt;
}

int main() {
    Logger::init();

    if (!hasQtBackend()) {
        ERROR("OpenCV Qt backend not detected. Rebuild/install OpenCV with WITH_QT=ON.");
        Logger::destroy();
        return -1;
    }

    cv::namedWindow(MAIN_WINDOW_NAME, cv::WINDOW_AUTOSIZE | cv::WINDOW_GUI_EXPANDED);

    DEBUG("Opening file {}", IMAGE("PI-L1/cameraman.bmp"));
    cv::Mat img, outImg;
    if (!loadImage(IMAGE("PI-L1/cameraman.bmp"), img, outImg)) {
        Logger::destroy();
        return -1;
    }

    DEBUG("image loaded with {} {}", img.rows, img.cols);
    INFO("Controls:");
    INFO("  Left/Right arrows: cycle through processing functions");
    INFO("  O: open file dialog to load new image");
    INFO("  Enter: save current output");
    INFO("  Space: refresh windows");
    INFO("  ESC: exit");

    // Controls manager — the callback sets the global update flag
    ControlsManager controls(MAIN_WINDOW_NAME, []() { g_needsUpdate = true; });

    // Processing functions that the user can slide through.
    // Each entry declares the trackbars it needs — the Slider +
    // ControlsManager handle creation/teardown automatically.
    Slider slider(
        {
            { "Bi-Level",
              [&]() { bi_level_color_map(img, outImg, controls); },
                            { {"Threshold", 127, 255, 127, true, 0} },
                            "Binary thresholding" },

            { "Negative",
              [&]() { negative(img, outImg); },
                            {} /* no trackbars */,
                            "Pixel inversion" },

            { "Additive Factor",
              [&]() { additive_factor(img, outImg, controls); },
                            { {"Additive Factor", 128, 255, 128, true, 0} },
                            "Brightness shift" },
        },
        controls
    );

    // Main loop
    int keyCode = -1;
    bool running = true;
    while (running) {
        // Execute the current processing function.
        slider.exec();
        renderSideBySide(img, outImg);

        // Wait for key (non-blocking with 30ms timeout)
        keyCode = cv::waitKey(30);
        if (keyCode == -1) continue;

        KEY operation = resolvedKey(keyCode);

        switch (operation) {
            case KEY::LEFT_ARROW:
                slider.previous();        // also re-activates controls
                g_needsUpdate = true;
                break;
            case KEY::RIGHT_ARROW:
                slider.next();            // also re-activates controls
                g_needsUpdate = true;
                break;
            case KEY::ENTER:
                FileUtils::quickSave(outImg);
                break;
            case KEY::SPACE:
                slider.reactivateControls();
                g_needsUpdate = true;
                break;
            case KEY::ESC:
                running = false;
                break;
            default:
                if (keyCode == 'o' || keyCode == 'O') {
                    std::string newPath = FileUtils::openFileDialog();
                    if (!newPath.empty()) {
                        loadImage(newPath, img, outImg);
                        slider.reactivateControls();
                    }
                }
                break;
        }
    }

    controls.destroyControls();
    Logger::destroy();
    return 0;
}
