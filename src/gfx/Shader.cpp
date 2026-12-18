#include "gfx/Shader.h"

#include "gfx/GLPlatform.h"

#include <glm/gtc/type_ptr.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace gfx {

namespace fs = std::filesystem;

namespace {

struct Preprocessed {
    std::string source;
    std::vector<std::string> files; // index = GLSL source-string number used in #line
};

bool readFile(const fs::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// Returns the quoted path if `line` is an #include directive, otherwise an empty string.
std::string parseInclude(const std::string& line) {
    size_t i = line.find_first_not_of(" \t");
    if (i == std::string::npos || line.compare(i, 8, "#include") != 0) return {};
    size_t open = line.find('"', i + 8);
    if (open == std::string::npos) return {};
    size_t close = line.find('"', open + 1);
    if (close == std::string::npos) return {};
    return line.substr(open + 1, close - open - 1);
}

// Each file is included at most once, so include cycles are harmless.
bool preprocess(const std::string& relPath, Preprocessed& pp, std::string& err) {
    std::string text;
    if (!readFile(fs::path(SHADER_DIR) / relPath, text)) {
        err = "cannot read " + (fs::path(SHADER_DIR) / relPath).string();
        return false;
    }
    const int fileIndex = static_cast<int>(pp.files.size());
    pp.files.push_back(relPath);

    if (fileIndex != 0) pp.source += "#line 1 " + std::to_string(fileIndex) + "\n";

    std::istringstream lines(text);
    std::string line;
    int lineNo = 0;
    while (std::getline(lines, line)) {
        ++lineNo;
        std::string inc = parseInclude(line);
        if (inc.empty()) {
            pp.source += line;
            pp.source += '\n';
            continue;
        }
        bool already = false;
        for (const std::string& f : pp.files) already = already || (f == inc);
        if (!already) {
            if (!preprocess(inc, pp, err)) {
                err += "\n  included from " + relPath + ":" + std::to_string(lineNo);
                return false;
            }
        }
        pp.source += "#line " + std::to_string(lineNo + 1) + " " + std::to_string(fileIndex) + "\n";
    }
    return true;
}

std::string fileLegend(const Preprocessed& pp) {
    std::string s = "  (source numbers:";
    for (size_t i = 0; i < pp.files.size(); ++i) s += " " + std::to_string(i) + "=" + pp.files[i];
    return s + ")";
}

GLuint compileStage(GLenum stage, const std::string& relPath, bool& clipVarying, std::string& err) {
    Preprocessed pp;
    if (!preprocess(relPath, pp, err)) return 0;
    if (!adaptShaderSource(pp.source, stage, clipVarying, err)) {
        err = relPath + ": " + err;
        return 0;
    }

    GLuint sh = glCreateShader(stage);
    const char* src = pp.source.c_str();
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<size_t>(len > 1 ? len : 1), '\0');
        glGetShaderInfoLog(sh, len, nullptr, log.data());
        err = "compile error in " + relPath + ":\n" + log.c_str() + fileLegend(pp);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

} // namespace

Shader::~Shader() {
    if (program_) glDeleteProgram(program_);
}

bool Shader::load(const std::string& vertPath, const std::string& fragPath) {
    vertPath_ = vertPath;
    fragPath_ = fragPath;
    return reload();
}

bool Shader::reload() {
    lastError_.clear();
    bool clipVarying = false;
    GLuint vs = compileStage(GL_VERTEX_SHADER, vertPath_, clipVarying, lastError_);
    if (!vs) return false;
    GLuint fs = compileStage(GL_FRAGMENT_SHADER, fragPath_, clipVarying, lastError_);
    if (!fs) {
        glDeleteShader(vs);
        return false;
    }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<size_t>(len > 1 ? len : 1), '\0');
        glGetProgramInfoLog(prog, len, nullptr, log.data());
        lastError_ = "link error in " + vertPath_ + " + " + fragPath_ + ":\n" + log.c_str();
        glDeleteProgram(prog);
        return false;
    }

    if (program_) glDeleteProgram(program_);
    program_ = prog;
    uniformCache_.clear();
    applyBlockBindings();
    return true;
}

GLint Shader::uniformLocation(const char* name) {
    auto it = uniformCache_.find(name);
    if (it != uniformCache_.end()) return it->second;
    GLint loc = glGetUniformLocation(program_, name);
    uniformCache_.emplace(name, loc);
    return loc;
}

void Shader::set(const char* name, int v) { glUniform1i(uniformLocation(name), v); }
void Shader::set(const char* name, const glm::ivec2& v) { glUniform2i(uniformLocation(name), v.x, v.y); }
void Shader::set(const char* name, float v) { glUniform1f(uniformLocation(name), v); }
void Shader::set(const char* name, const float* values, int count) {
    glUniform1fv(uniformLocation(name), count, values);
}
void Shader::set(const char* name, const glm::vec2& v) { glUniform2fv(uniformLocation(name), 1, glm::value_ptr(v)); }
void Shader::set(const char* name, const glm::vec3& v) { glUniform3fv(uniformLocation(name), 1, glm::value_ptr(v)); }
void Shader::set(const char* name, const glm::vec4& v) { glUniform4fv(uniformLocation(name), 1, glm::value_ptr(v)); }
void Shader::set(const char* name, const glm::mat4& v) {
    glUniformMatrix4fv(uniformLocation(name), 1, GL_FALSE, glm::value_ptr(v));
}

void Shader::bindUniformBlock(const char* blockName, GLuint bindingPoint) {
    blockBindings_[blockName] = bindingPoint;
    applyBlockBindings();
}

void Shader::applyBlockBindings() {
    if (!program_) return;
    for (const auto& [name, binding] : blockBindings_) {
        GLuint idx = glGetUniformBlockIndex(program_, name.c_str());
        if (idx != GL_INVALID_INDEX) glUniformBlockBinding(program_, idx, binding);
    }
}

Shader& ShaderLibrary::create(const std::string& vertPath, const std::string& fragPath) {
    shaders_.push_back(std::make_unique<Shader>());
    Shader& s = *shaders_.back();
    if (!s.load(vertPath, fragPath)) std::fprintf(stderr, "[Shader] %s\n", s.lastError().c_str());
    return s;
}

int ShaderLibrary::reloadAll() {
    int failures = 0;
    lastReport_.clear();
    for (const auto& s : shaders_) {
        if (!s->reload()) {
            ++failures;
            std::fprintf(stderr, "[Shader] %s\n", s->lastError().c_str());
            lastReport_ += s->lastError() + "\n";
        }
    }
    if (failures == 0) lastReport_ = "All " + std::to_string(shaders_.size()) + " shaders reloaded";
    std::fprintf(stderr, "[Shader] reload: %d of %zu failed\n", failures, shaders_.size());
    return failures;
}

} // namespace gfx
