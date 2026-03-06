#include "slider.h"
#include "logger.h"

Slider::Slider(std::vector<SliderEntry> entries, ControlsManager& controls)
    : entries_(std::move(entries)),
      controls_(controls)
{
}

void Slider::next()
{
    currentIndex_ = (currentIndex_ + 1) % entries_.size();
    controls_.activate(entries_[currentIndex_].trackbars);
    DEBUG("Next -> {}", entries_[currentIndex_].name);
}

void Slider::previous()
{
    currentIndex_ = (currentIndex_ == 0) ? entries_.size() - 1 : currentIndex_ - 1;
    controls_.activate(entries_[currentIndex_].trackbars);
    DEBUG("Previous -> {}", entries_[currentIndex_].name);
}

void Slider::exec()
{
    // Activate controls on first call
    if (!initialised_) {
        controls_.activate(entries_[currentIndex_].trackbars);
        initialised_ = true;
    }
    entries_[currentIndex_].exec();
}

void Slider::reactivateControls()
{
    controls_.activate(entries_[currentIndex_].trackbars);
}

const std::string& Slider::currentName() const
{
    return entries_[currentIndex_].name;
}
