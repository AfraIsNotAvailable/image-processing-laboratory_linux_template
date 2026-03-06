#include "opencv2/opencv.hpp"
#include "common.h"
#include "slider.h"
#include "controls_manager.h"

#include "spaces.h"

#include <iostream>
#include <algorithm>

// ============================================================================
// Global flag — set by ControlsManager callback whenever a trackbar moves
// ============================================================================
static bool g_needsUpdate = true;

// ============================================================================
// Processing functions
// ============================================================================

void bi_level_color_map(const cv::Mat &src, cv::Mat &dst, ControlsManager &controls) {
    int threshold = controls.get("Threshold");

    for (int i = 0; i < src.rows; ++i)
        for (int j = 0; j < src.cols; ++j)
            dst.at<uchar>(i, j) = src.at<uchar>(i, j) > threshold ? 255 : 0;

    imshow("input image", src);
    imshow("black&white", dst);
}

void negative(const cv::Mat &src, cv::Mat &dst) {
    for (int i = 0; i < src.rows; ++i)
        for (int j = 0; j < src.cols; ++j)
            dst.at<uchar>(i, j) = 255 - src.at<uchar>(i, j);
    imshow("input image", src);
    imshow("negative", dst);
}

void additive_factor(const cv::Mat &src, cv::Mat &dst, ControlsManager &controls) {
    // Slider 0-255 maps to -128..+127
    int factor = controls.get("Additive Factor") - 128;

    for (int i = 0; i < src.rows; ++i) {
        for (int j = 0; j < src.cols; ++j) {
            int val = src.at<uchar>(i, j) + factor;
            dst.at<uchar>(i, j) = static_cast<uchar>(std::clamp(val, 0, 255));
        }
    }

    imshow("input image", src);
    imshow("additive factor", dst);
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

// Helper: destroy only image display windows (not the Controls window)
static void destroyImageWindows() {
    // OpenCV has no "destroy all except" API, so we destroy known names.
    // This is called on function switch / image reload to clear stale windows.
    cv::destroyAllWindows();
}

int main() {
    Logger::init();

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
    ControlsManager controls([]() { g_needsUpdate = true; });

    // Processing functions that the user can slide through.
    // Each entry declares the trackbars it needs — the Slider +
    // ControlsManager handle creation/teardown automatically.
    Slider slider(
        {
            { "Bi-Level",
              [&]() { bi_level_color_map(img, outImg, controls); },
              { {"Threshold", 127, 255} } },

            { "Negative",
              [&]() { negative(img, outImg); },
              {} /* no trackbars */ },

            { "Additive Factor",
              [&]() { additive_factor(img, outImg, controls); },
              { {"Additive Factor", 0, 255} } },
        },
        controls
    );

    // Main loop
    int keyCode = -1;
    bool running = true;
    while (running) {
        // Execute the current processing function
        slider.exec();

        // Wait for key (non-blocking with 30ms timeout)
        keyCode = cv::waitKey(30);
        if (keyCode == -1) continue;

        KEY operation = resolvedKey(keyCode);

        switch (operation) {
            case KEY::LEFT_ARROW:
                destroyImageWindows();
                slider.previous();        // also re-activates controls
                g_needsUpdate = true;
                break;
            case KEY::RIGHT_ARROW:
                destroyImageWindows();
                slider.next();            // also re-activates controls
                g_needsUpdate = true;
                break;
            case KEY::ENTER:
                FileUtils::quickSave(outImg);
                break;
            case KEY::SPACE:
                destroyImageWindows();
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
                        destroyImageWindows();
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
