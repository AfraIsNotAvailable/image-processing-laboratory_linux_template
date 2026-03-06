#ifndef __SLIDER_H__
#define __SLIDER_H__

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "controls_manager.h"

// One entry in the slider carousel: a named processing function
// plus the trackbar specs it needs.
struct SliderEntry {
    std::string name;
    std::function<void()> exec;
    std::vector<TrackbarSpec> trackbars;
};

class Slider {
  std::vector<SliderEntry> entries_;
  ControlsManager& controls_;

  std::size_t currentIndex_ = 0;
  bool initialised_ = false;

public:
  Slider(std::vector<SliderEntry> entries, ControlsManager& controls);
  ~Slider() = default;

  void next();
  void previous();
  void exec();

  // Re-activate controls for the current entry (useful after
  // destroyAllWindows or image reload).
  void reactivateControls();

  const std::string& currentName() const;
};

#endif