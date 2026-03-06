#ifndef __CONTROLS_MANAGER_H__
#define __CONTROLS_MANAGER_H__

#include <string>
#include <vector>
#include <functional>

// Describes a single trackbar to be created in the Controls window
struct TrackbarSpec {
    std::string name;
    int defaultValue;
    int maxValue;
};

// Manages the persistent "Controls" window and its trackbars.
// Call activate() with a set of TrackbarSpecs whenever the active
// processing function changes — the window is recreated with the
// correct trackbars. Use get() to read trackbar values by name.
class ControlsManager {
public:
    using UpdateCallback = std::function<void()>;

    explicit ControlsManager(UpdateCallback onUpdate);
    ~ControlsManager() = default;

    // (Re)create the Controls window with the given trackbar specs.
    // If specs is empty the Controls window is destroyed.
    void activate(const std::vector<TrackbarSpec>& specs);

    // Read the current value of a trackbar by name.
    int get(const std::string& name) const;

    // Destroy the Controls window (call on exit).
    void destroyControls();

private:
    static void onTrackbarChanged(int pos, void* userdata);

    UpdateCallback updateCallback_;
    std::vector<TrackbarSpec> activeSpecs_;
    bool windowExists_ = false;

    static constexpr const char* WINDOW_NAME = "Controls";
};

#endif
