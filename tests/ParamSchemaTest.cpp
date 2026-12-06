// Checks the parameter schema (src/ui/ParamSchema.cpp) that the ImGui panel and the web page share:
// every entry is well formed, writes are refused instead of clamped, and resets restore defaults.
// Runs without a GPU. Exit code 0 means every check passed.

#include "ui/ParamSchema.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
        ++failures;
    }
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

void checkTable() {
    std::set<std::string> sections;
    for (const ui::ParamSection& s : ui::paramSections())
        check(sections.insert(s.id).second, std::string("duplicate section ") + s.id);

    std::set<std::string> ids;
    Params params;
    for (const ui::ParamInfo& info : ui::paramInfos()) {
        const std::string id = info.id;
        check(ids.insert(id).second, "duplicate id " + id);
        check(sections.count(info.section) == 1, id + ": unknown section " + info.section);
        check(std::strlen(info.label) > 0, id + ": empty label");
        check(ui::findParam(id) == &info, id + ": findParam(id) does not return it");
        check(ui::findParam(params, info.field(params)) == &info, id + ": findParam(address) does not return it");
        if (info.kind == ui::ParamKind::Float || info.kind == ui::ParamKind::Int || info.kind == ui::ParamKind::Seed) {
            check(info.min < info.max, id + ": min >= max");
        }
    }
    check(ui::findParam("no.such.param") == nullptr, "findParam accepts an unknown id");
}

// The Params defaults must lie inside the declared ranges, or the web page could not show them.
void checkDefaultsInRange() {
    Params defaults;
    for (const ui::ParamInfo& info : ui::paramInfos()) {
        const void* f = info.field(defaults);
        double v = 0.0;
        switch (info.kind) {
        case ui::ParamKind::Float: v = *static_cast<const float*>(f); break;
        case ui::ParamKind::Int: v = *static_cast<const int*>(f); break;
        case ui::ParamKind::Seed: v = *static_cast<const unsigned*>(f); break;
        case ui::ParamKind::Bool:
        case ui::ParamKind::Color: continue;
        }
        // Compare in float, the precision the ranges are written in.
        check(static_cast<float>(v) >= static_cast<float>(info.min) &&
                  static_cast<float>(v) <= static_cast<float>(info.max),
              std::string(info.id) + ": default " + std::to_string(v) + " is outside its range");
    }
}

void checkWrites() {
    using ui::SetResult;
    Params p;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    check(ui::setNumber(p, "camera.fovDeg", 50.0) == SetResult::Ok && p.camera.fovDeg == 50.0f, "set a float");
    const ui::ParamInfo* fov = ui::findParam("camera.fovDeg");
    check(ui::setNumber(p, "camera.fovDeg", fov->max) == SetResult::Ok, "max is accepted");
    check(ui::setNumber(p, "camera.fovDeg", fov->min) == SetResult::Ok, "min is accepted");
    check(ui::setNumber(p, "camera.fovDeg", fov->max + 1.0) == SetResult::OutOfRange, "above max is refused");
    check(ui::setNumber(p, "camera.fovDeg", fov->min - 1.0) == SetResult::OutOfRange, "below min is refused");
    check(p.camera.fovDeg == static_cast<float>(fov->min), "a refused write leaves the value alone (no clamping)");
    check(ui::setNumber(p, "camera.fovDeg", nan) == SetResult::OutOfRange, "NaN is refused");
    check(ui::setNumber(p, "camera.fovDeg", inf) == SetResult::OutOfRange, "infinity is refused");
    check(ui::setNumber(p, "camera.fovDeg", -inf) == SetResult::OutOfRange, "-infinity is refused");

    check(ui::setNumber(p, "lanterns.count", 30.0) == SetResult::Ok && p.lanterns.count == 30, "set an int");
    check(ui::setNumber(p, "lanterns.count", 30.5) == SetResult::OutOfRange, "a fraction for an int is refused");
    check(ui::setNumber(p, "lanterns.seed", 7.0) == SetResult::Ok && p.lanterns.seed == 7u, "set a seed");
    check(ui::setNumber(p, "lanterns.seed", -1.0) == SetResult::OutOfRange, "a negative seed is refused");
    check(ui::setNumber(p, "lanterns.seed", ui::kSeedMax + 1.0) == SetResult::OutOfRange, "seed above max refused");

    check(ui::setNumber(p, "scene.paused", 1.0) == SetResult::Ok && p.scene.paused, "set a bool");
    check(ui::setNumber(p, "scene.paused", 0.0) == SetResult::Ok && !p.scene.paused, "clear a bool");
    check(ui::setNumber(p, "scene.paused", 0.5) == SetResult::OutOfRange, "a bool takes only 0 or 1");

    check(ui::setNumber(p, "sky.horizonColor", 1.0) == SetResult::WrongKind, "a number for a color is refused");
    check(ui::setColor(p, "camera.fovDeg", 1, 1, 1) == SetResult::WrongKind, "a color for a number is refused");
    check(ui::setColor(p, "sky.horizonColor", 0.5, 2.0, 0.0) == SetResult::Ok &&
              p.sky.horizonColor == glm::vec3(0.5f, 2.0f, 0.0f),
          "set an HDR color");
    check(ui::setColor(p, "sky.horizonColor", -0.1, 0, 0) == SetResult::OutOfRange, "a negative color is refused");
    check(ui::setColor(p, "sky.horizonColor", nan, 0, 0) == SetResult::OutOfRange, "a NaN color is refused");
    check(ui::setNumber(p, "no.such.param", 1.0) == SetResult::UnknownId, "unknown id (number)");
    check(ui::setColor(p, "no.such.param", 1, 1, 1) == SetResult::UnknownId, "unknown id (color)");

    // The panel's ordering rules hold after a write through the schema too.
    Params q;
    check(ui::setNumber(q, "fire.lifeMin", ui::findParam("fire.lifeMin")->max) == SetResult::Ok, "set fire.lifeMin");
    check(q.fire.lifeMax >= q.fire.lifeMin, "fire life max follows life min");
}

void checkReset() {
    Params p;
    const Params defaults;
    p.waves.amplitudeScale = ui::findParam("waves.amplitudeScale")->max;
    p.camera.fovDeg = static_cast<float>(ui::findParam("camera.fovDeg")->max);
    check(ui::resetSection(p, "waves"), "reset a known section");
    check(p.waves.amplitudeScale == defaults.waves.amplitudeScale, "reset restores the section");
    check(p.camera.fovDeg != defaults.camera.fovDeg, "reset leaves other sections alone");
    check(!ui::resetSection(p, "no-such-section"), "reset of an unknown section is refused");
}

void checkJson() {
    const std::string schema = ui::schemaJson();
    check(schema.rfind("{\"version\":1,", 0) == 0, "schema JSON starts with the version");
    check(contains(schema, "\"id\":\"sky.horizonColor\",\"kind\":\"color\""), "schema lists a color");
    check(contains(schema, "\"id\":\"camera.flySpeed\""), "schema lists camera.flySpeed");
    check(contains(schema, "\"logarithmic\":true"), "schema marks logarithmic sliders");
    check(!contains(schema, "rendering.vsync"), "desktop-only params stay out of the web schema");
    check(contains(schema, "\"suffix\":\" deg\""), "format units become a suffix");

    Params p;
    p.camera.fovDeg = 50.0f;
    const std::string values = ui::valuesJson(p);
    check(values.front() == '{' && values.back() == '}', "values JSON is an object");
    check(contains(values, "\"camera.fovDeg\":50"), "values JSON carries the current value");
}

} // namespace

int main() {
    checkTable();
    checkDefaultsInRange();
    checkWrites();
    checkReset();
    checkJson();
    if (failures == 0) std::printf("param schema: all checks passed (%zu params)\n", ui::paramInfos().size());
    return failures == 0 ? 0 : 1;
}
