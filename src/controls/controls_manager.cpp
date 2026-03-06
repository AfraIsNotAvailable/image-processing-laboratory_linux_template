#include "controls_manager.h"
#include "opencv2/opencv.hpp"

ControlsManager::ControlsManager(UpdateCallback onUpdate)
    : updateCallback_(std::move(onUpdate))
{
}

void ControlsManager::activate(const std::vector<TrackbarSpec>& specs) {
    // Destroy the old Controls window (if any) so we start fresh
    if (windowExists_) {
        cv::destroyWindow(WINDOW_NAME);
        windowExists_ = false;
    }

    activeSpecs_ = specs;

    if (specs.empty()) {
        return; // nothing to show
    }

    cv::namedWindow(WINDOW_NAME, cv::WINDOW_AUTOSIZE);
    windowExists_ = true;

    for (const auto& spec : specs) {
        // Pass nullptr as value pointer (avoids the deprecated int* API)
        cv::createTrackbar(spec.name, WINDOW_NAME, nullptr, spec.maxValue,
                           &ControlsManager::onTrackbarChanged, this);
        cv::setTrackbarPos(spec.name, WINDOW_NAME, spec.defaultValue);
    }
}

int ControlsManager::get(const std::string& name) const {
    if (!windowExists_) return 0;
    return cv::getTrackbarPos(name, WINDOW_NAME);
}

void ControlsManager::destroyControls() {
    if (windowExists_) {
        cv::destroyWindow(WINDOW_NAME);
        windowExists_ = false;
    }
}

void ControlsManager::onTrackbarChanged(int /*pos*/, void* userdata) {
    auto* self = static_cast<ControlsManager*>(userdata);
    if (self && self->updateCallback_) {
        self->updateCallback_();
    }
}
