#pragma once

#include "Params.h"
#include "ui/DebugUI.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// --ui-test: drives the real ImGui panel the way a user would and checks that every control does
// something. A worker thread walks every tab, opens every section, and clicks, drags or types into
// each widget through ImGui's own input queue (io.AddMouse*Event), then checks that the click
// changed Params or raised a UiAction, and whether the rendered scene changed. Widgets are found
// through ImGui's test-engine item hooks (IMGUI_ENABLE_TEST_ENGINE), so the panel needs no test-only
// code. The worker and the app's frame loop take turns, so only one of them
// touches ImGui or Params at a time.
class UiTest {
public:
    explicit UiTest(Params& params);
    ~UiTest();
    UiTest(const UiTest&) = delete;
    UiTest& operator=(const UiTest&) = delete;

    void start(); // after the ImGui context exists
    // Frame loop side. beginFrame() goes between the backend NewFrame and ImGui::NewFrame (the scene
    // is already in the back buffer); endFrame() goes after the panel is drawn. endFrame() records
    // and clears the panel's actions, so the test never saves files or moves the camera.
    void beginFrame();
    void endFrame(UiActions& actions);
    bool finished();
    int exitCode();

    struct Item {
        ImGuiID id = 0;
        ImRect rect;
        ImGuiWindow* window = nullptr;
        std::string label; // as passed to ImGui, including any "##" part
        std::string section; // the last tree node / header above it (set by sweep())
        int statusFlags = 0;
        int order = 0;
        bool isTab = false;
        bool disabled = false;
        bool hasInfo = false; // widgets report a label; bare boxes (plots, images) don't
    };
    // Test-engine hook targets (main thread, during the frame).
    void hookItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const void* itemData);
    void hookItemInfo(ImGuiID id, const char* label, int flags);

private:
    struct Input {
        int button = -1; // -1: unchanged, 0: release, 1: press
        std::vector<unsigned> chars;
        std::vector<std::pair<ImGuiKey, bool>> keys;
        bool hashScene = false;
    };
    struct Result {
        std::string name;
        std::string outcome; // "ok", "no-visible", "fail", "skip"
        std::string detail;
    };

    void run();                    // worker thread
    bool frame(int count = 1);     // worker: let the app draw `count` frames; false once aborted
    const Item* find(ImGuiID id) const;
    // Every item of the current view in drawing order, labeled: widgets only report their label
    // while on screen, so this scrolls each scrolling window from top to bottom once.
    std::vector<Item> sweep();
    bool showItem(ImGuiID id);     // scroll the item fully into view
    void click(ImVec2 p);
    void drag(ImVec2 from, ImVec2 to);
    void type(ImVec2 p, const char* text);
    uint64_t sceneHash();
    bool paramsChanged(const unsigned char* ref) const;
    bool actionsRaised() const;
    void restore(const std::vector<unsigned char>& snapshot);
    std::string displayName(const Item& item) const;
    void testWidget(const Item& item, std::vector<unsigned char>& dirty, const std::vector<unsigned char>& base);
    void testReset(const Item& reset, const std::vector<const std::vector<unsigned char>*>& dirtyStates,
                   const std::vector<unsigned char>& base);

    Params& params_;
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool appTurn_ = false; // false: the worker runs, true: the app draws a frame
    bool done_ = false;
    std::atomic<bool> abort_{false};
    int exitCode_ = 1;

    // Shared, touched only by whichever side holds the turn.
    Input input_;
    ImVec2 mouse_{-1000.0f, -1000.0f}; // off the panel until the first gesture
    std::vector<Item> building_; // filled by the hooks during a frame
    std::vector<Item> items_;    // last finished frame
    Item pendingInfo_; // a label reported before its item was added
    int orderNow_ = 0;
    UiActions actions_;
    ImGuiID idConflict_ = 0;
    uint64_t lastHash_ = 0;
    std::vector<unsigned char> rgb_;

    std::string tab_;
    std::map<ImGuiID, std::string> sectionOf_; // from the last sweep()
    std::map<std::string, int> radioNoEffect_; // radio group -> buttons that did nothing
    std::vector<Result> results_;
    std::vector<std::string> conflicts_;
};
