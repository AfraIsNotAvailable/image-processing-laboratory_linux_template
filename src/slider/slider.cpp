#include "slider.h"
#include "logger.h"

#include "opencv2/opencv.hpp"

Slider::Slider(std::vector<SliderEntry> entries, ControlsManager& controls)
    : entries_(std::move(entries)),
      controls_(controls)
{
}

void Slider::next()
{
    if (entries_.empty()) {
        return;
    }
    selectByIndex((currentIndex_ + 1) % entries_.size());
}

void Slider::previous()
{
    if (entries_.empty()) {
        return;
    }
    const auto previousIndex = (currentIndex_ == 0) ? entries_.size() - 1 : currentIndex_ - 1;
    selectByIndex(previousIndex);
}

void Slider::selectByIndex(std::size_t idx)
{
    if (entries_.empty() || idx >= entries_.size()) {
        return;
    }
    currentIndex_ = idx;
    activateCurrent();
    DEBUG("Select -> {}", entries_[currentIndex_].name);
}

bool Slider::applyPendingSelection()
{
    if (!pendingIndex_.has_value()) {
        return false;
    }

    const std::size_t idx = *pendingIndex_;
    pendingIndex_.reset();

    if (entries_.empty() || idx >= entries_.size() || idx == currentIndex_) {
        return false;
    }

    selectByIndex(idx);
    return true;
}

OutputImages Slider::exec(const cv::Mat& src)
{
    OutputImages outputs;
    if (entries_.empty()) {
        return outputs;
    }

    // Activate controls on first call
    if (!initialised_) {
        activateCurrent();
        initialised_ = true;
    }
    entries_[currentIndex_].process(src, outputs, controls_);
    return outputs;
}

void Slider::reactivateControls()
{
    activateCurrent();
}

const std::string& Slider::currentName() const
{
    static const std::string emptyName;
    if (entries_.empty()) {
        return emptyName;
    }
    return entries_[currentIndex_].name;
}

void Slider::activateCurrent()
{
    if (entries_.empty()) {
        return;
    }

    controls_.activate(entries_[currentIndex_].trackbars,
                        entries_[currentIndex_].radioGroups);
    effectButtonBindings_.clear();
    ensureEffectButtons();
}

void Slider::ensureEffectButtons()
{
    if (entries_.empty()) {
        return;
    }

    effectButtonBindings_.reserve(entries_.size());
    for (std::size_t index = 0; index < entries_.size(); ++index) {
        effectButtonBindings_.push_back(EffectButtonBinding{this, index});
        cv::createButton(entries_[index].name,
                         &Slider::onEffectButtonPressed,
                         &effectButtonBindings_.back(),
                         cv::QT_PUSH_BUTTON,
                         0);
    }
}

void Slider::onEffectButtonPressed(int /*state*/, void* userdata)
{
    auto* binding = static_cast<EffectButtonBinding*>(userdata);
    if (!binding || !binding->self) {
        return;
    }

    binding->self->pendingIndex_ = binding->index;
}
