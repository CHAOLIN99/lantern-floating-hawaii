#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gfx {

// A vertex + fragment program loaded from files under SHADER_DIR.
// Source files may contain `#include "common/foo.glsl"` lines (paths relative to SHADER_DIR);
// each file is included at most once per stage, and `#line` directives keep error lines correct.
class Shader {
public:
    Shader() = default;
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Paths are relative to SHADER_DIR. Returns false (and keeps any previous program) on failure.
    bool load(const std::string& vertPath, const std::string& fragPath);
    bool reload();

    void use() const { glUseProgram(program_); }
    GLuint id() const { return program_; }
    bool valid() const { return program_ != 0; }
    const std::string& name() const { return vertPath_; }
    const std::string& lastError() const { return lastError_; }

    GLint uniformLocation(const char* name);
    void set(const char* name, int v);
    void set(const char* name, const glm::ivec2& v);
    void set(const char* name, float v);
    void set(const char* name, const float* values, int count);
    void set(const char* name, const glm::vec2& v);
    void set(const char* name, const glm::vec3& v);
    void set(const char* name, const glm::vec4& v);
    void set(const char* name, const glm::mat4& v);
    // The binding is remembered and re-applied after every successful reload.
    void bindUniformBlock(const char* blockName, GLuint bindingPoint);

private:
    void applyBlockBindings();

    std::string vertPath_;
    std::string fragPath_;
    GLuint program_ = 0;
    std::unordered_map<std::string, GLint> uniformCache_;
    std::unordered_map<std::string, GLuint> blockBindings_;
    std::string lastError_;
};

// Owns every shader so F5 can recompile all of them at once.
class ShaderLibrary {
public:
    // The returned reference stays valid for the lifetime of the library.
    Shader& create(const std::string& vertPath, const std::string& fragPath);
    // Recompiles all shaders. Shaders that fail keep their previous program. Returns the failure count.
    int reloadAll();
    const std::string& lastReport() const { return lastReport_; }

private:
    std::vector<std::unique_ptr<Shader>> shaders_;
    std::string lastReport_;
};

} // namespace gfx
