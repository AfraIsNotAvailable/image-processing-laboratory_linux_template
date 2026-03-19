#include "opencv2/opencv.hpp"
#include "common.h"
#include "slider.h"
#include "controls_manager.h"

#include "spaces.h"

#include <iostream>
#include <algorithm>
#include <cmath>

static constexpr const char* MAIN_WINDOW_NAME = "Image Processing";

static void updateMainWindowTitle(const std::string& effectName) {
    std::string title = std::string(MAIN_WINDOW_NAME);
    if (!effectName.empty()) {
        title += " - " + effectName;
    }
    cv::setWindowTitle(MAIN_WINDOW_NAME, title);
}

// ============================================================================
// Global flag — set by ControlsManager callback whenever a trackbar moves
// ============================================================================
static bool g_needsUpdate = true;

// ============================================================================
// Processing functions
//
// Each effect receives:
//   - const cv::Mat& src      : the source image
//   - OutputImages& outputs   : push_back named output images here
//   - ControlsManager& controls (optional — use 2-arg form if not needed)
// ============================================================================

void bi_level_color_map(const cv::Mat &src, OutputImages &outputs, ControlsManager &controls) {
    cv::Mat gray;
    if (src.channels() == 1) gray = src;
    else cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);

    cv::Mat dst(gray.rows, gray.cols, CV_8UC1);
    int threshold = controls.getEffective("Threshold");

    for (int i = 0; i < gray.rows; ++i)
        for (int j = 0; j < gray.cols; ++j)
            dst.at<uchar>(i, j) = gray.at<uchar>(i, j) > threshold ? 255 : 0;

    outputs.push_back({"Bi-Level", dst});
}

void negative(const cv::Mat &src, OutputImages &outputs) {
    cv::Mat gray;
    if (src.channels() == 1) gray = src;
    else cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);

    cv::Mat dst(gray.rows, gray.cols, CV_8UC1);
    for (int i = 0; i < gray.rows; ++i)
        for (int j = 0; j < gray.cols; ++j)
            dst.at<uchar>(i, j) = 255 - gray.at<uchar>(i, j);

    outputs.push_back({"Negative", dst});
}

void additive_factor(const cv::Mat &src, OutputImages &outputs, ControlsManager &controls) {
    cv::Mat gray;
    if (src.channels() == 1) gray = src;
    else cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);

    cv::Mat dst(gray.rows, gray.cols, CV_8UC1);
    // Slider 0-255 maps to -128..+127
    int factor = controls.getEffective("Additive Factor");

    for (int i = 0; i < gray.rows; ++i) {
        for (int j = 0; j < gray.cols; ++j) {
            int val = gray.at<uchar>(i, j) + factor;
            dst.at<uchar>(i, j) = static_cast<uchar>(std::clamp(val, 0, 255));
        }
    }

    outputs.push_back({"Adjusted", dst});
}

void multiplicative(const cv::Mat &src, OutputImages &outputs, ControlsManager &controls) {
    cv::Mat gray;
    if (src.channels() == 1) gray = src;
    else cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);

    cv::Mat dst(gray.rows, gray.cols, CV_8UC1);
    const float factor = static_cast<float>(controls.getEffective("Multiplicative"));

    cv::multiply(gray, cv::Scalar(factor), dst);

    outputs.push_back({"Multiplied", dst});
}

void view_placeholder(const cv::Mat& /*src*/, OutputImages &outputs) {
    cv::Mat dst(256, 256, CV_8UC3);

    const int half = 128;
    dst(cv::Rect(0, 0, half, half)).setTo(cv::Scalar(255, 255, 255));     // white
    dst(cv::Rect(half, 0, half, half)).setTo(cv::Scalar(0, 0, 255));       // red
    dst(cv::Rect(0, half, half, half)).setTo(cv::Scalar(0, 255, 0));       // green
    dst(cv::Rect(half, half, half, half)).setTo(cv::Scalar(0, 255, 255));  // yellow

    outputs.push_back({"Placeholder", dst});
}

void rgb_channels(const cv::Mat &src, OutputImages &outputs, ControlsManager &controls) {
    cv::Mat bgr;
    if (src.channels() == 1) {
        cv::cvtColor(src, bgr, cv::COLOR_GRAY2BGR);
    } else {
        bgr = src;
    }

    std::vector<cv::Mat> channels;
    cv::split(bgr, channels); // channels[0]=B, [1]=G, [2]=R

    const int mode = controls.getRadio("Channel Mode");
    // mode 0 = Colored (tinted), mode 1 = Grayscale

    if (mode == 1) {
        // Grayscale: output each channel as a single-channel image
        outputs.push_back({"Blue",  channels[0]});
        outputs.push_back({"Green", channels[1]});
        outputs.push_back({"Red",   channels[2]});
    } else {
        // Colored: tint each channel with its color
        auto makeTinted = [](const cv::Mat& ch, int channelIndex) {
            cv::Mat tinted(ch.rows, ch.cols, CV_8UC3, cv::Scalar(0, 0, 0));
            std::vector<cv::Mat> planes = {
                cv::Mat::zeros(ch.size(), CV_8UC1),
                cv::Mat::zeros(ch.size(), CV_8UC1),
                cv::Mat::zeros(ch.size(), CV_8UC1)
            };
            planes[channelIndex] = ch;
            cv::merge(planes, tinted);
            return tinted;
        };

        outputs.push_back({"Blue",  makeTinted(channels[0], 0)});
        outputs.push_back({"Green", makeTinted(channels[1], 1)});
        outputs.push_back({"Red",   makeTinted(channels[2], 2)});
    }
}

// forward declarations
static cv::Mat ensureBgr(const cv::Mat& image);

// ---------------------------------------------------------------------------
// Histogram / PDF utilities used by several effects
// ---------------------------------------------------------------------------

static std::vector<int> computeHistogram(const cv::Mat& gray, int bins = 256) {
    std::vector<int> hist(bins, 0);
    for (int i = 0; i < gray.rows; ++i) {
        for (int j = 0; j < gray.cols; ++j) {
            int val = gray.at<uchar>(i, j);
            int idx = (val * bins) / 256;
            if (idx >= bins) idx = bins - 1;
            hist[idx]++;
        }
    }
    return hist;
}

static std::vector<float> computePDF(const std::vector<int>& hist, int total) {
    std::vector<float> pdf(hist.size());
    if (total <= 0) return pdf;
    for (size_t i = 0; i < hist.size(); ++i) {
        pdf[i] = static_cast<float>(hist[i]) / static_cast<float>(total);
    }
    return pdf;
}

static cv::Mat drawHistogramInt(const std::vector<int>& hist, int width = 256, int height = 200) {
    int bins = static_cast<int>(hist.size());
    cv::Mat img(height, width, CV_8UC1, cv::Scalar(255));
    int maxv = *std::max_element(hist.begin(), hist.end());
    if (maxv == 0) maxv = 1;
    float binW = static_cast<float>(width) / bins;
    for (int i = 0; i < bins; ++i) {
        float hval = static_cast<float>(hist[i]) / static_cast<float>(maxv);
        int barH = static_cast<int>(hval * height);
        cv::rectangle(img,
                      cv::Point(static_cast<int>(i * binW), height - barH),
                      cv::Point(static_cast<int>((i + 1) * binW), height),
                      cv::Scalar(0),
                      cv::FILLED);
    }
    return img;
}

static cv::Mat drawHistogramFloat(const std::vector<float>& pdf, int width = 256, int height = 200) {
    int bins = static_cast<int>(pdf.size());
    cv::Mat img(height, width, CV_8UC1, cv::Scalar(255));
    float maxv = 0.0f;
    for (float v : pdf) maxv = std::max(maxv, v);
    if (maxv == 0.0f) maxv = 1.0f;
    float binW = static_cast<float>(width) / bins;
    for (int i = 0; i < bins; ++i) {
        float hval = pdf[i] / maxv;
        int barH = static_cast<int>(hval * height);
        cv::rectangle(img,
                      cv::Point(static_cast<int>(i * binW), height - barH),
                      cv::Point(static_cast<int>((i + 1) * binW), height),
                      cv::Scalar(0),
                      cv::FILLED);
    }
    return img;
}

// ---------------------------------------------------------------------------
// New effects: histogram/PDF, m‑bin histogram, gray‑level reduction, Floyd‑Steinberg,
// and HSV hue quantization
// ---------------------------------------------------------------------------

void histogram_and_pdf(const cv::Mat& src, OutputImages& outputs, ControlsManager& /*controls*/) {
    cv::Mat gray;
    if (src.channels() == 1) gray = src;
    else cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);

    auto hist = computeHistogram(gray, 256);
    auto pdf = computePDF(hist, gray.rows * gray.cols);
    cv::Mat histImg = drawHistogramInt(hist);
    cv::Mat pdfImg  = drawHistogramFloat(pdf);

    outputs.push_back({"Histogram", histImg});
    outputs.push_back({"PDF", pdfImg});
}

void histogram_m_bins(const cv::Mat& src, OutputImages& outputs, ControlsManager& controls) {
    int m = controls.getEffective("Bins (m)");
    m = std::clamp(m, 2, 256);

    cv::Mat gray;
    if (src.channels() == 1) gray = src;
    else cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);

    auto hist = computeHistogram(gray, m);
    cv::Mat histImg = drawHistogramInt(hist);
    outputs.push_back({"Histogram (m bins)", histImg});
}

void gray_level_reduction(const cv::Mat& src, OutputImages& outputs, ControlsManager& controls) {
    int WL = controls.getEffective("Levels (WL)");
    WL = std::clamp(WL, 2, 128);

    cv::Mat gray;
    if (src.channels() == 1) gray = src;
    else cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);

    cv::Mat dst(gray.size(), CV_8UC1);
    float scale = 255.0f / static_cast<float>(WL - 1);
    for (int i = 0; i < gray.rows; ++i) {
        for (int j = 0; j < gray.cols; ++j) {
            int g = gray.at<uchar>(i, j);
            int q = (g * WL) / 256; // 0..WL-1
            dst.at<uchar>(i, j) = static_cast<uchar>(q * scale);
        }
    }

    auto hist = computeHistogram(dst, WL);
    cv::Mat histImg = drawHistogramInt(hist);
    outputs.push_back({"Reduced", dst});
    outputs.push_back({"Histogram", histImg});
}

void floyd_steinberg(const cv::Mat& src, OutputImages& outputs, ControlsManager& controls) {
    int WL = controls.getEffective("Levels (WL)");
    WL = std::clamp(WL, 2, 128);

    cv::Mat gray;
    if (src.channels() == 1) gray = src;
    else cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);

    cv::Mat fimg;
    gray.convertTo(fimg, CV_32F);
    int rows = fimg.rows;
    int cols = fimg.cols;
    float scale = 255.0f / static_cast<float>(WL - 1);

    auto clampf = [](float v) { return std::clamp(v, 0.0f, 255.0f); };

    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < cols; ++j) {
            float old = fimg.at<float>(i, j);
            float quant = std::round(old * static_cast<float>(WL - 1) / 255.0f) * scale;
            float err = old - quant;
            fimg.at<float>(i, j) = quant;
            if (j + 1 < cols) fimg.at<float>(i, j + 1) = clampf(fimg.at<float>(i, j + 1) + err * 7.0f / 16.0f);
            if (i + 1 < rows) {
                if (j > 0) fimg.at<float>(i + 1, j - 1) = clampf(fimg.at<float>(i + 1, j - 1) + err * 3.0f / 16.0f);
                fimg.at<float>(i + 1, j) = clampf(fimg.at<float>(i + 1, j) + err * 5.0f / 16.0f);
                if (j + 1 < cols) fimg.at<float>(i + 1, j + 1) = clampf(fimg.at<float>(i + 1, j + 1) + err * 1.0f / 16.0f);
            }
        }
    }

    cv::Mat dst;
    fimg.convertTo(dst, CV_8UC1);
    auto hist = computeHistogram(dst, WL);
    cv::Mat histImg = drawHistogramInt(hist);
    outputs.push_back({"Floyd-Steinberg", dst});
    outputs.push_back({"Histogram", histImg});
}

void hsv_hue_quantization(const cv::Mat& src, OutputImages& outputs, ControlsManager& controls) {
    int levels = controls.getEffective("Hue Levels");
    levels = std::clamp(levels, 2, 128);
    int mode = controls.getRadio("S/V Mode");

    cv::Mat bgr = ensureBgr(src);
    cv::Mat dst(bgr.size(), CV_8UC3);
    for (int i = 0; i < bgr.rows; ++i) {
        for (int j = 0; j < bgr.cols; ++j) {
            cv::Vec3b pix = bgr.at<cv::Vec3b>(i, j);
            HSV hsv(pix[2], pix[1], pix[0]); // convert BGR->HSV
            float h = hsv.h;
            float newh = std::round(h * levels / 360.0f) * (360.0f / levels);
            if (newh >= 360.0f) newh = 0.0f;
            hsv.h = newh;
            if (mode == 1) { hsv.s = 100.0f; hsv.v = 100.0f; }
            RGB rgb = hsv.toRGB();
            dst.at<cv::Vec3b>(i, j) = cv::Vec3b(rgb.B(), rgb.G(), rgb.R());
        }
    }
    outputs.push_back({"HSV Quantized", dst});
}

// Helper to reload image
bool loadImage(const std::string& path, cv::Mat& img) {
    cv::Mat newImg = FileUtils::readImage(path, cv::IMREAD_COLOR);
    if (newImg.empty()) {
        ERROR("Failed to load image: {}", path);
        return false;
    }
    img = newImg;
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

// Render the source image and all named outputs in an auto-sized grid.
// Each cell gets a label bar drawn above the image.
static void renderGrid(const cv::Mat& src, const OutputImages& outputs) {
    if (src.empty()) return;

    // Total panels: source + all outputs
    const int N = 1 + static_cast<int>(outputs.size());
    if (N == 0) return;

    // Compute grid dimensions
    const int gridCols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(N))));
    const int gridRows = static_cast<int>(std::ceil(static_cast<double>(N) / gridCols));

    // Determine uniform cell size (based on the largest image)
    static constexpr int LABEL_H  = 30;

    int cellW = src.cols;
    int cellH = src.rows;
    for (const auto& [name, mat] : outputs) {
        if (!mat.empty()) {
            cellW = std::max(cellW, mat.cols);
            cellH = std::max(cellH, mat.rows);
        }
    }

    const int totalCellH = cellH + LABEL_H;
    cv::Mat canvas(gridRows * totalCellH, gridCols * cellW, CV_8UC3, cv::Scalar(40, 40, 40));

    // Helper: place one panel at grid position
    auto placePanel = [&](int idx, const std::string& label, const cv::Mat& image) {
        const int row = idx / gridCols;
        const int col = idx % gridCols;
        const int x0  = col * cellW;
        const int y0  = row * totalCellH;

        // Draw label bar
        cv::rectangle(canvas,
                      cv::Point(x0, y0),
                      cv::Point(x0 + cellW, y0 + LABEL_H),
                      cv::Scalar(30, 30, 30), cv::FILLED);
        cv::putText(canvas, label,
                    cv::Point(x0 + 6, y0 + 20),
                    cv::FONT_HERSHEY_SIMPLEX, 0.55,
                    cv::Scalar(220, 220, 220), 1, cv::LINE_AA);

        // Resize image to cell and place it
        if (!image.empty()) {
            cv::Mat bgr = ensureBgr(image);
            cv::Mat resized;
            cv::resize(bgr, resized, cv::Size(cellW, cellH), 0.0, 0.0, cv::INTER_AREA);
            resized.copyTo(canvas(cv::Rect(x0, y0 + LABEL_H, cellW, cellH)));
        }
    };

    // Panel 0: source image
    placePanel(0, "Source", src);

    // Remaining panels: outputs in insertion order
    for (int i = 0; i < static_cast<int>(outputs.size()); ++i) {
        placePanel(i + 1, outputs[i].first, outputs[i].second);
    }

    cv::imshow(MAIN_WINDOW_NAME, canvas);
}

// Save all output images with their names embedded in the filename.
static void saveAllOutputs(const OutputImages& outputs) {
    if (outputs.empty()) {
        WARN("No outputs to save.");
        return;
    }
    for (const auto& [name, mat] : outputs) {
        if (mat.empty()) continue;

        // Build a filename: timestamp_name.bmp
        auto secSinceEpoch = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();

        // Sanitize the name for use in a filename
        std::string safeName = name;
        std::replace(safeName.begin(), safeName.end(), ' ', '_');

        std::string path = std::string(ExportFolder) + "/"
                           + std::to_string(secSinceEpoch) + "_" + safeName + ".bmp";
        FileUtils::saveImage(mat, path);
    }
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

    cv::namedWindow(MAIN_WINDOW_NAME, cv::WINDOW_NORMAL | cv::WINDOW_GUI_EXPANDED);

    DEBUG("Opening file {}", IMAGE("PI-L3/cameraman.bmp"));
    cv::Mat img;
    if (!loadImage(IMAGE("PI-L3/cameraman.bmp"), img)) {
        Logger::destroy();
        return -1;
    }

    DEBUG("image loaded with {} {}", img.rows, img.cols);
    INFO("Controls:");
    INFO("  Left/Right arrows: cycle through processing functions");
    INFO("  O: open file dialog to load new image");
    INFO("  Enter: save all outputs");
    INFO("  Space: refresh windows");
    INFO("  ESC: exit");

    // Controls manager — the callback sets the global update flag
    ControlsManager controls(MAIN_WINDOW_NAME, []() { g_needsUpdate = true; });

    // Processing functions that the user can slide through.
    // Each entry declares the trackbars it needs — the Slider +
    // ControlsManager handle creation/teardown automatically.
    //
    // Effects use either the 3-arg form (src, outputs, controls)
    // or the 2-arg form (src, outputs) — see SliderEntry constructors.
    Slider slider(
        {
            { "Bi-Level",
              EffectFn3(bi_level_color_map),
                        { {"Threshold", 127, 255, 127, true, 0} },
                        "Binary thresholding" },

            { "Negative",
              EffectFn2(negative),
                        {} /* no trackbars */,
                        "Pixel inversion" },

            { "Additive Factor",
              EffectFn3(additive_factor),
                        { {"Additive Factor", 128, 255, 128, true, 0} },
                        "Brightness shift" },

            { "Multiplicative",
              EffectFn3(multiplicative),
                        { {"Multiplicative", 1, 35, 1, true, 0} },
                        "Saturating multiplication" },

            { "View Placeholder",
              EffectFn2(view_placeholder),
                        {} /* no trackbars */,
                        "Static 4-quadrant reference" },

            { "RGB Channels",
              EffectFn3(rgb_channels),
                        {} /* no trackbars */,
                        "Split into color-tinted R, G, B channels",
                        { {"Channel Mode", {"Colored", "Grayscale"}, 1} } },

            // L3 additions
            { "Histogram & PDF",
              EffectFn3(histogram_and_pdf),
                        {} /* no trackbars */,
                        "Compute and display histogram + PDF" },

            { "Histogram (m bins)",
              EffectFn3(histogram_m_bins),
                        { {"Bins (m)", 256, 256, 256, true, 2} },
                        "Histogram computed with m<=256 bins" },

            { "Gray Level Reduction",
              EffectFn3(gray_level_reduction),
                        { {"Levels (WL)", 4, 128, 4, true, 2} },
                        "Uniform quantization into WL gray levels" },

            { "Floyd-Steinberg",
              EffectFn3(floyd_steinberg),
                        { {"Levels (WL)", 4, 128, 4, true, 2} },
                        "Error-diffused quantization (Floyd–Steinberg)" },

            { "HSV Hue Quantization",
              EffectFn3(hsv_hue_quantization),
                        { {"Hue Levels", 6, 128, 6, true, 2} },
                        "Reduce hue levels in HSV space",
                        { {"S/V Mode", {"Keep Original", "Set to Max"}, 0} } },
        },
        controls
    );

    // Main loop
    int keyCode = -1;
    bool running = true;
    std::string displayedEffectName;
    OutputImages lastOutputs;  // keep last outputs for saving
    while (running) {
        if (slider.applyPendingSelection()) {
            g_needsUpdate = true;
        }

        const std::string currentEffectName = slider.currentName();
        if (currentEffectName != displayedEffectName) {
            updateMainWindowTitle(currentEffectName);
            displayedEffectName = currentEffectName;
        }

        // Execute the current processing function.
        lastOutputs = slider.exec(img);
        renderGrid(img, lastOutputs);

        // Wait for key (non-blocking with 30ms timeout)
        keyCode = WaitKey(30);

        // Detect window close via the X button
        if (cv::getWindowProperty(MAIN_WINDOW_NAME, cv::WND_PROP_VISIBLE) < 1) {
            running = false;
            break;
        }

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
                saveAllOutputs(lastOutputs);
                break;
            case KEY::SPACE:
                slider.reactivateControls();
                g_needsUpdate = true;
                break;
            case KEY::ESC:
                running = false;
                break;
            default:
                if (keyCode >= '1' && keyCode <= '9') {
                    slider.selectByIndex(static_cast<std::size_t>(keyCode - '1'));
                    g_needsUpdate = true;
                } else if (keyCode == 'o' || keyCode == 'O') {
                    std::string newPath = FileUtils::openFileDialog();
                    if (!newPath.empty()) {
                        loadImage(newPath, img);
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
