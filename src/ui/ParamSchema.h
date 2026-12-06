#pragma once

// The one description of every tunable the settings panel shows: its id, panel section, group,
// label, type, range and display format. The ImGui panel (DebugUI) draws its controls from it, and
// the web page builds its own panel from the JSON it is exported as (src/platform/PageHooks), so
// both offer the same controls with the same limits.

#include "Params.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ui {

// Kind of value. Seed: an unsigned field edited as a non-negative int (0..kSeedMax).
enum class ParamKind { Float, Int, Bool, Color, Seed };

inline constexpr double kSeedMax = 2147483647.0; // INT_MAX: ImGui edits seeds as int

// A panel section: one collapsible block with its own Reset, inside a tab.
struct ParamSection {
    const char* id;    // stable API identifier, e.g. "waves"
    const char* tab;   // tab label in the panel
    const char* label; // section header
    bool defaultOpen;
};

struct ParamInfo {
    const char* id;      // Params path, e.g. "sky.horizonColor" (stable API identifier)
    ParamKind kind;
    const char* section; // ParamSection::id
    const char* group;   // sub-heading inside the section ("" for none)
    const char* label;
    double min;          // Float/Int/Seed; ignored for Bool. Color: components must be >= 0.
    double max;
    const char* format;  // ImGui printf format, e.g. "%.1f deg" (Float/Int)
    bool logarithmic;    // the slider maps position logarithmically
    bool web;            // also offered on the web page (false: desktop-only views, e.g. texture previews)
    void* (*field)(Params&); // where the value lives in a Params
};

const std::vector<ParamSection>& paramSections();
const std::vector<ParamInfo>& paramInfos(); // in panel order

// The entry whose field is at `address` inside `params`, or nullptr.
const ParamInfo* findParam(const Params& params, const void* address);
// The entry with this id, or nullptr.
const ParamInfo* findParam(const std::string& id);

// Cross-field rules the panel keeps while editing (life max >= life min, and so on). Applied after
// every edit of the section's struct, by both panels.
void keepFireOrdered(Params::Fire& f);
void keepSmokeOrdered(Params::Smoke& s);
void keepFlickerOrdered(Params::Flicker& f);

// Result of a write through the schema. Outside the declared range is refused, not clamped.
enum class SetResult { Ok, UnknownId, WrongKind, OutOfRange };

// Float, Int, Seed, or Bool (0/1). A value that would break one of the ordering rules
// (fire.lifeMax, fire.upSpeedMax, fire.stop2, smoke.lifeMax, smoke.size1, flicker.gustIntervalMax;
// see keep*Ordered) is accepted and the dependent field follows the rule, as in the ImGui panel.
// Read the values back to see the result.
SetResult setNumber(Params& params, const std::string& id, double value);
SetResult setColor(Params& params, const std::string& id, double r, double g, double b);
// Restores the section's parameters listed in the table to their Params defaults. Params fields
// with no table row (camera presets, near/far, and so on) are not edited by either panel. Returns
// false for an unknown section id.
bool resetSection(Params& params, const std::string& sectionId);

// JSON for the web page: the schema (sections and web-visible params with defaults) and the current
// values of those params.
std::string schemaJson();
std::string valuesJson(const Params& params);

inline constexpr int kSchemaVersion = 1;

} // namespace ui
