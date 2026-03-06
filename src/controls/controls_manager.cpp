#include "controls_manager.h"
#include "opencv2/opencv.hpp"

#include <algorithm>

ControlsManager::ControlsManager(std::string windowName, UpdateCallback onUpdate)
    : windowName_(std::move(windowName)),
      updateCallback_(std::move(onUpdate))
{
}

void ControlsManager::activate(const std::vector<TrackbarSpec>& specs) {
    // Destroy the old Controls state so we start fresh.
    if (windowExists_) {
        cv::destroyWindow(windowName_);
        windowExists_ = false;
    }

    activeSpecs_ = specs;
    toggleBindings_.clear();
    toggleBindings_.reserve(activeSpecs_.size());

    cv::namedWindow(windowName_, cv::WINDOW_AUTOSIZE | cv::WINDOW_GUI_EXPANDED);
    windowExists_ = true;

    rebuildingControls_ = true;

    for (std::size_t index = 0; index < activeSpecs_.size(); ++index) {
        auto& spec = activeSpecs_[index];
        const int range = std::max(0, spec.maxValue - spec.minValue);
        const int defaultPos = std::clamp(spec.defaultValue - spec.minValue, 0, range);

        cv::createTrackbar(spec.name, windowName_, nullptr, range,
                           &ControlsManager::onTrackbarChanged, this);
        cv::setTrackbarPos(spec.name, windowName_, defaultPos);

        toggleBindings_.push_back(ToggleBinding{this, index});
        cv::createButton(spec.name + " ON/OFF",
                         &ControlsManager::onToggleChanged,
                         &toggleBindings_.back(),
                         cv::QT_CHECKBOX,
                         spec.enabled);
    }

    rebuildingControls_ = false;
}

int ControlsManager::get(const std::string& name) const {
    if (!windowExists_) return 0;

    const auto* spec = findSpec(name);
    if (!spec) return 0;

    const int pos = cv::getTrackbarPos(name, windowName_);
    return spec->minValue + pos;
}

int ControlsManager::getEffective(const std::string& name) const {
    const auto* spec = findSpec(name);
    if (!spec) return 0;
    if (!spec->enabled) {
        return spec->neutralValue;
    }
    return get(name);
}

void ControlsManager::destroyControls() {
    if (windowExists_) {
        cv::destroyWindow(windowName_);
        windowExists_ = false;
    }
}

void ControlsManager::onTrackbarChanged(int /*pos*/, void* userdata) {
    auto* self = static_cast<ControlsManager*>(userdata);
    if (self && self->updateCallback_) {
        self->updateCallback_();
    }
}

void ControlsManager::onToggleChanged(int state, void* userdata) {
    auto* binding = static_cast<ToggleBinding*>(userdata);
    if (!binding || !binding->self) return;

    auto* self = binding->self;
    if (self->rebuildingControls_) return;
    if (binding->index >= self->activeSpecs_.size()) return;

    self->activeSpecs_[binding->index].enabled = (state != 0);
    if (self->updateCallback_) {
        self->updateCallback_();
    }
}

const TrackbarSpec* ControlsManager::findSpec(const std::string& name) const {
    for (const auto& spec : activeSpecs_) {
        if (spec.name == name) {
            return &spec;
        }
    }
    return nullptr;
}
