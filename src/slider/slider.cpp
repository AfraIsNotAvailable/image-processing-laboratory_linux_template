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
    selectByIndex((currentIndex_ + 1) % entries_.size());
}

void Slider::previous()
{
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

void Slider::exec()
{
    // Activate controls on first call
    if (!initialised_) {
        activateCurrent();
        initialised_ = true;
    }
    entries_[currentIndex_].exec();
}

void Slider::reactivateControls()
{
    activateCurrent();
}

const std::string& Slider::currentName() const
{
    return entries_[currentIndex_].name;
}

void Slider::activateCurrent()
{
    controls_.activate(entries_[currentIndex_].trackbars);
    recreateEffectSelectors();
}

void Slider::recreateEffectSelectors()
{
    radioBindings_.clear();
    radioBindings_.reserve(entries_.size());

    rebuildingRadios_ = true;
    for (std::size_t index = 0; index < entries_.size(); ++index) {
        radioBindings_.push_back(RadioBinding{this, index});
        cv::createButton(entries_[index].name,
                         &Slider::onEffectSelected,
                         &radioBindings_.back(),
                         cv::QT_RADIOBOX,
                         index == currentIndex_);
    }
    rebuildingRadios_ = false;
}

void Slider::onEffectSelected(int state, void* userdata)
{
    if (state == 0) {
        return;
    }

    auto* binding = static_cast<RadioBinding*>(userdata);
    if (!binding || !binding->self) {
        return;
    }

    auto* self = binding->self;
    if (self->rebuildingRadios_) {
        return;
    }

    self->selectByIndex(binding->index);
}
