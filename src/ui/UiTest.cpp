#include "ui/UiTest.h"

#include "gfx/Screenshot.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <type_traits>

static_assert(std::is_trivially_copyable_v<Params>, "UiTest snapshots Params byte for byte");
static_assert(std::is_trivially_copyable_v<UiActions>, "UiTest compares UiActions byte for byte");

namespace {

UiTest* gActive = nullptr; // the running test; the hooks are no-ops without one

// Radio buttons: clicking the one already selected does nothing, so each group may have exactly
// one control without an effect (which one depends on the start camera).
const std::map<std::string, const char*> kRadioGroup = {
    {"Overview > Camera > Orbit mode", "camera mode"},
    {"Overview > Camera > Fly mode", "camera mode"},
};

constexpr int kSettleFrames = 2;
constexpr int kMaxExpandRounds = 64;

} // namespace

// ImGui calls these when built with IMGUI_ENABLE_TEST_ENGINE and g.TestEngineHookItems is set.
void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* data) {
    if (gActive != nullptr && data != nullptr) gActive->hookItemAdd(ctx, id, bb, data);
}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext*, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    if (gActive != nullptr) gActive->hookItemInfo(id, label, flags);
}
void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }

UiTest::UiTest(Params& params) : params_(params) {}

UiTest::~UiTest() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        abort_ = true;
        appTurn_ = false;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
    if (gActive == this) gActive = nullptr;
    if (ImGui::GetCurrentContext() != nullptr) ImGui::GetCurrentContext()->TestEngineHookItems = false;
}

void UiTest::start() {
    gActive = this;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    g.TestEngineHookItems = true;
    g.IO.ConfigDebugHighlightIdConflicts = true;
    worker_ = std::thread([this] { run(); });
}

// ---------------------------------------------------------------------------------------------
// Frame loop side
// ---------------------------------------------------------------------------------------------

void UiTest::beginFrame() {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this] { return appTurn_ || done_ || abort_; });

    ImGuiIO& io = ImGui::GetIO();
    // Re-sent every frame so nothing else (a hovered OS cursor) moves ImGui's mouse.
    io.AddMousePosEvent(mouse_.x, mouse_.y);
    if (input_.button >= 0) io.AddMouseButtonEvent(ImGuiMouseButton_Left, input_.button == 1);
    for (unsigned c : input_.chars) io.AddInputCharacter(c);
    for (const auto& [key, down] : input_.keys) io.AddKeyEvent(key, down);
    if (input_.hashScene) {
        int w = 0, h = 0;
        glfwGetFramebufferSize(glfwGetCurrentContext(), &w, &h);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
        uint64_t hash = 1469598103934665603ull; // FNV-1a
        if (gfx::readFramebufferRgb(w, h, rgb_)) {
            for (unsigned char b : rgb_) hash = (hash ^ b) * 1099511628211ull;
        }
        lastHash_ = hash;
    }
    input_ = Input{};
    building_.clear();
    pendingInfo_ = Item{};
    orderNow_ = 0;
}

void UiTest::endFrame(UiActions& actions) {
    std::lock_guard<std::mutex> lock(mutex_);
    unsigned char* dst = reinterpret_cast<unsigned char*>(&actions_);
    const unsigned char* src = reinterpret_cast<const unsigned char*>(&actions);
    for (size_t i = 0; i < sizeof(UiActions); ++i) dst[i] |= src[i]; // bools: OR them in
    actions = UiActions{};
    idConflict_ = ImGui::GetCurrentContext()->DebugDrawIdConflicts;
    items_.swap(building_);
    if (!done_ && !abort_) {
        appTurn_ = false;
        cv_.notify_all();
    }
}

bool UiTest::finished() {
    std::lock_guard<std::mutex> lock(mutex_);
    return done_;
}

int UiTest::exitCode() {
    std::lock_guard<std::mutex> lock(mutex_);
    return exitCode_;
}

void UiTest::hookItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const void* itemData) {
    const auto* data = static_cast<const ImGuiLastItemData*>(itemData);
    Item item;
    item.id = id;
    item.rect = bb;
    item.window = ctx->CurrentWindow;
    item.order = orderNow_++;
    item.disabled = (data->ItemFlags & ImGuiItemFlags_Disabled) != 0;
    item.isTab = ctx->CurrentTabBar != nullptr && ImGui::TabBarFindTabByID(ctx->CurrentTabBar, id) != nullptr;
    if (pendingInfo_.id == id) { // tab items report their label before they are added
        item.label = pendingInfo_.label;
        item.statusFlags = pendingInfo_.statusFlags;
        item.hasInfo = true;
    }
    pendingInfo_ = Item{};
    building_.push_back(std::move(item));
}

void UiTest::hookItemInfo(ImGuiID id, const char* label, int flags) {
    for (auto it = building_.rbegin(); it != building_.rend(); ++it) {
        if (it->id != id) continue;
        it->label = label != nullptr ? label : "";
        it->statusFlags = flags;
        it->hasInfo = true;
        return;
    }
    pendingInfo_.id = id;
    pendingInfo_.label = label != nullptr ? label : "";
    pendingInfo_.statusFlags = flags;
}

// ---------------------------------------------------------------------------------------------
// Worker side
// ---------------------------------------------------------------------------------------------

bool UiTest::frame(int count) {
    for (int i = 0; i < count; ++i) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (abort_) return false;
        appTurn_ = true;
        cv_.notify_all();
        cv_.wait(lock, [this] { return !appTurn_ || abort_; });
        if (abort_) return false;
        if (idConflict_ != 0) {
            const Item* item = find(idConflict_);
            const std::string name = item != nullptr ? displayName(*item) : std::to_string(idConflict_);
            bool known = false;
            for (const std::string& c : conflicts_) known = known || c == name;
            if (!known) conflicts_.push_back(name);
        }
    }
    return true;
}

const UiTest::Item* UiTest::find(ImGuiID id) const {
    for (const Item& item : items_)
        if (item.id == id) return &item;
    return nullptr;
}

std::vector<UiTest::Item> UiTest::sweep() {
    std::map<ImGuiID, Item> labeled;
    auto collect = [&] {
        for (const Item& item : items_)
            if (item.hasInfo) labeled[item.id] = item;
    };
    std::vector<ImGuiWindow*> windows;
    for (const Item& item : items_)
        if (item.window->ScrollMax.y > 0.0f && std::find(windows.begin(), windows.end(), item.window) == windows.end())
            windows.push_back(item.window);
    collect();
    for (ImGuiWindow* w : windows) {
        ImGui::SetScrollY(w, 0.0f);
        if (!frame(kSettleFrames)) break;
        collect();
        for (float last = -1.0f; w->Scroll.y > last && w->Scroll.y < w->ScrollMax.y;) {
            last = w->Scroll.y;
            ImGui::SetScrollY(w, w->Scroll.y + w->InnerRect.GetHeight() * 0.8f);
            if (!frame(kSettleFrames)) break;
            collect();
        }
        ImGui::SetScrollY(w, 0.0f);
        frame(kSettleFrames);
    }
    std::vector<Item> out;
    std::string section = "Header";
    for (const Item& item : items_) {
        const auto it = labeled.find(item.id);
        if (it == labeled.end()) continue;
        Item merged = it->second;
        merged.rect = item.rect;
        merged.window = item.window;
        merged.order = item.order;
        merged.section = section;
        sectionOf_[merged.id] = section;
        if (!merged.isTab && (merged.statusFlags & ImGuiItemStatusFlags_Openable))
            section = merged.label.substr(0, merged.label.find("##"));
        out.push_back(std::move(merged));
    }
    return out;
}

bool UiTest::showItem(ImGuiID id) {
    for (int attempt = 0; attempt < 4; ++attempt) {
        const Item* item = find(id);
        if (item == nullptr) return false;
        const ImRect clip = item->window->InnerClipRect;
        if (clip.Contains(item->rect)) return true;
        ImGui::SetScrollFromPosY(item->window, item->rect.GetCenter().y - item->window->Pos.y, 0.5f);
        if (!frame(kSettleFrames)) return false;
    }
    return false;
}

void UiTest::click(ImVec2 p) {
    mouse_ = p;
    frame();
    input_.button = 1;
    frame();
    input_.button = 0;
    frame(kSettleFrames);
}

void UiTest::drag(ImVec2 from, ImVec2 to) {
    mouse_ = from;
    frame();
    input_.button = 1;
    frame();
    constexpr int kSteps = 8;
    for (int i = 1; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        mouse_ = ImVec2(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t);
        frame();
    }
    input_.button = 0;
    frame(kSettleFrames);
}

void UiTest::type(ImVec2 p, const char* text) {
    click(p);
    for (const char* c = text; *c != '\0'; ++c) input_.chars.push_back(static_cast<unsigned char>(*c));
    frame();
    input_.keys = {{ImGuiKey_Enter, true}};
    frame();
    input_.keys = {{ImGuiKey_Enter, false}};
    frame(kSettleFrames);
}

uint64_t UiTest::sceneHash() {
    input_.hashScene = true;
    frame();
    return lastHash_;
}

bool UiTest::paramsChanged(const unsigned char* ref) const {
    return std::memcmp(&params_, ref, sizeof(Params)) != 0;
}

bool UiTest::actionsRaised() const {
    const UiActions none{};
    return std::memcmp(&actions_, &none, sizeof(UiActions)) != 0;
}

void UiTest::restore(const std::vector<unsigned char>& snapshot) {
    std::memcpy(&params_, snapshot.data(), sizeof(Params));
    actions_ = UiActions{};
    mouse_ = ImVec2(-1000.0f, -1000.0f); // park the mouse so nothing stays hovered
    frame(kSettleFrames);
}

std::string UiTest::displayName(const Item& item) const {
    std::string label = item.label.substr(0, item.label.find("##"));
    if (label.empty()) label = item.label.empty() ? "(unlabeled)" : item.label;
    std::string section = item.section;
    if (section.empty()) {
        const auto it = sectionOf_.find(item.id);
        if (it != sectionOf_.end()) section = it->second;
    }
    return tab_ + " > " + section + " > " + label;
}

void UiTest::testWidget(const Item& start, std::vector<unsigned char>& dirty, const std::vector<unsigned char>& base) {
    Result r;
    r.name = displayName(start);
    if (start.disabled) {
        results_.push_back({r.name, "skip", "disabled"});
        return;
    }
    const ImGuiID id = start.id;
    const bool inputable = (start.statusFlags & ImGuiItemStatusFlags_Inputable) != 0;
    restore(base);
    if (!showItem(id)) {
        results_.push_back({r.name, "fail", "could not scroll it into view"});
        return;
    }
    const uint64_t before = sceneHash();

    // Try the gestures a user would, stopping at the first one that does something.
    const char* how = nullptr;
    for (int attempt = 0; attempt < 5 && how == nullptr; ++attempt) {
        const Item* item = find(id);
        if (item == nullptr) break;
        const ImRect b = item->rect;
        const float y = b.GetCenter().y;
        const ImVec2 at25(b.Min.x + b.GetWidth() * 0.25f, y), at75(b.Min.x + b.GetWidth() * 0.75f, y);
        switch (attempt) {
        case 0: click(at25); how = "click"; break;
        case 1: click(at75); how = "click"; break;
        case 2: drag(b.GetCenter(), ImVec2(b.Max.x + b.GetWidth(), y)); how = "drag"; break;
        case 3: drag(b.GetCenter(), ImVec2(b.Min.x - b.GetWidth(), y)); how = "drag"; break;
        case 4:
            if (!inputable) continue;
            type(b.GetCenter(), "123"); // no field defaults to this
            how = "typing";
            break;
        }
        if (!paramsChanged(base.data()) && !actionsRaised()) how = nullptr;
        // Close anything a gesture opened (a text field, a color picker) before the next try.
        input_.keys = {{ImGuiKey_Escape, true}};
        frame();
        input_.keys = {{ImGuiKey_Escape, false}};
        frame();
    }

    const bool changed = paramsChanged(base.data());
    const bool acted = actionsRaised();
    if (how == nullptr) {
        r.outcome = "fail";
        r.detail = "no click, drag or typing changed a setting or raised an action";
    } else if (acted && !changed) {
        r.outcome = "ok";
        r.detail = std::string(how) + " raised a panel action";
    } else {
        dirty.assign(reinterpret_cast<const unsigned char*>(&params_),
                     reinterpret_cast<const unsigned char*>(&params_) + sizeof(Params));
        frame(kSettleFrames);
        const bool visible = sceneHash() != before;
        r.outcome = visible ? "ok" : "no-visible";
        r.detail = std::string(how) + (visible ? " changed the setting and the picture"
                                               : " changed the setting; no change in this view");
    }
    if (r.outcome == "fail") {
        const auto group = kRadioGroup.find(r.name);
        if (group != kRadioGroup.end() && ++radioNoEffect_[group->second] == 1) {
            r.outcome = "skip";
            r.detail = "the already selected radio button of its group";
        }
    }
    results_.push_back(r);
    restore(base);
}

void UiTest::testReset(const Item& reset, const std::vector<const std::vector<unsigned char>*>& dirtyStates,
                       const std::vector<unsigned char>& base) {
    const std::string name = tab_ + " > " + reset.section + " > Reset";
    if (dirtyStates.empty()) {
        results_.push_back({name, "skip", "no control in this section changed anything to reset"});
        return;
    }
    for (const std::vector<unsigned char>* dirty : dirtyStates) {
        restore(*dirty);
        if (!showItem(reset.id)) break;
        const Item* item = find(reset.id);
        if (item == nullptr) break;
        click(item->rect.GetCenter());
        if (paramsChanged(dirty->data())) {
            results_.push_back({name, "ok", "click restored a changed setting"});
            restore(base);
            return;
        }
    }
    results_.push_back({name, "fail", "click did not restore any changed setting of its section"});
    restore(base);
}

void UiTest::run() {
    frame(5);
    const std::vector<unsigned char> base(reinterpret_cast<const unsigned char*>(&params_),
                                          reinterpret_cast<const unsigned char*>(&params_) + sizeof(Params));
    restore(base);
    const uint64_t h0 = sceneHash();
    frame(3);
    const bool staticScene = sceneHash() == h0;
    std::printf("[UI test] paused scene is %s between frames\n", staticScene ? "identical" : "NOT identical");

    std::vector<ImGuiID> tabs;
    std::vector<std::string> tabNames;
    for (const Item& item : items_) {
        if (item.isTab && item.hasInfo) {
            tabs.push_back(item.id);
            tabNames.push_back(item.label.substr(0, item.label.find("##")));
        }
    }
    std::vector<ImGuiID> tested;
    auto seen = [&tested](ImGuiID id) {
        for (ImGuiID t : tested)
            if (t == id) return true;
        return false;
    };
    int opened = 0;

    for (size_t t = 0; t < tabs.size() && !abort_; ++t) {
        tab_ = tabNames[t];
        restore(base);
        if (const Item* item = find(tabs[t])) click(item->rect.GetCenter());
        frame(kSettleFrames);

        // Open every header and tree node, including the ones a header reveals.
        std::vector<ImGuiID> tried;
        for (int round = 0; round < kMaxExpandRounds && !abort_; ++round) {
            std::vector<Item> closed;
            for (const Item& item : sweep()) {
                if (item.isTab || !(item.statusFlags & ImGuiItemStatusFlags_Openable) ||
                    (item.statusFlags & ImGuiItemStatusFlags_Opened) ||
                    std::find(tried.begin(), tried.end(), item.id) != tried.end())
                    continue;
                closed.push_back(item);
            }
            if (closed.empty()) break;
            for (const Item& c : closed) {
                tried.push_back(c.id);
                const std::string name = displayName(c);
                if (!showItem(c.id)) {
                    results_.push_back({name, "fail", "could not scroll it into view"});
                    continue;
                }
                // Click the arrow end of the header: its right end holds the Reset button.
                const Item* item = find(c.id);
                click(ImVec2(item->rect.Min.x + item->rect.GetHeight(), item->rect.GetCenter().y));
                item = find(c.id);
                const bool open = item != nullptr && (item->statusFlags & ImGuiItemStatusFlags_Opened);
                results_.push_back({name, open ? "ok" : "fail", open ? "click opened it" : "click did not open it"});
                opened += open ? 1 : 0;
            }
        }

        // Every widget now drawn in this tab (plus the header row the first time).
        std::vector<Item> widgets;
        for (const Item& item : sweep()) {
            if (item.isTab || (item.statusFlags & ImGuiItemStatusFlags_Openable) || seen(item.id)) continue;
            widgets.push_back(item);
            tested.push_back(item.id);
        }
        std::vector<std::vector<unsigned char>> dirty(widgets.size());
        for (size_t i = 0; i < widgets.size() && !abort_; ++i) {
            if (widgets[i].label == "Reset") continue;
            testWidget(widgets[i], dirty[i], base);
        }
        // A Reset button covers the widgets between it and the next Reset button.
        for (size_t i = 0; i < widgets.size() && !abort_; ++i) {
            if (widgets[i].label != "Reset") continue;
            std::vector<const std::vector<unsigned char>*> states;
            for (size_t j = i + 1; j < widgets.size() && widgets[j].label != "Reset"; ++j)
                if (!dirty[j].empty() && states.size() < 3) states.push_back(&dirty[j]);
            testReset(widgets[i], states, base);
        }
    }

    int ok = 0, quiet = 0, failed = 0, skipped = 0;
    for (const Result& r : results_) {
        const char* tag = r.outcome == "ok" ? "PASS" : r.outcome == "no-visible" ? "PASS*" : r.outcome == "fail" ? "FAIL" : "SKIP";
        std::printf("[UI test] %-5s %-60s %s\n", tag, r.name.c_str(), r.detail.c_str());
        ok += r.outcome == "ok";
        quiet += r.outcome == "no-visible";
        failed += r.outcome == "fail";
        skipped += r.outcome == "skip";
    }
    for (const std::string& c : conflicts_) {
        std::printf("[UI test] FAIL  %-60s two widgets share this ImGui ID, so only one of them responds\n",
                    c.c_str());
        ++failed;
    }
    std::printf("[UI test] %zu tabs, %d sections opened, %zu controls: %d pass, %d pass without a visible change "
                "in this view (PASS*), %d skipped, %d failed%s\n",
                tabs.size(), opened, results_.size(), ok, quiet, skipped, failed,
                staticScene ? "" : " (the scene was not static, so the visible-change column is unreliable)");

    std::lock_guard<std::mutex> lock(mutex_);
    exitCode_ = (failed == 0 && !tabs.empty()) ? 0 : 1;
    done_ = true;
    appTurn_ = true;
    cv_.notify_all();
}
