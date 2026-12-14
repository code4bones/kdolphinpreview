#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#include "render.h"
#include <QMatrix4x4>

namespace {
constexpr auto vertexShader = R"(
#version 330 core
layout(location=0) in vec3 point;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 color;
uniform mat4 mvp;
uniform mat3 rotation;
out vec3 N;
out vec2 UV;
out vec4 tint;
void main() {
    gl_Position = mvp * vec4(point, 1);
    N = rotation * normal;
    UV = uv;
    tint = color;
}
)";
constexpr auto fragmentShader = R"(
#version 330 core
in vec3 N;
in vec2 UV;
in vec4 tint;
uniform sampler2D albedo;
uniform bool textured;
out vec4 pixel;
void main() {
    vec4 base = tint;
    if (textured) base *= texture(albedo, UV);
    if (base.a < 0.4) discard;
    vec3 n = normalize(N);
    if (n.z < 0) n = -n;
    vec3 key = normalize(vec3(-0.55,0.8,0.65));
    float diffuse = max(dot(n,key),0);
    float edge = pow(1.0 - clamp(n.z,0,1),3);
    float gloss = pow(max(dot(n,normalize(key+vec3(0,0,1))),0),36);
    vec3 light = vec3(0.23 + 0.1*n.y) + diffuse*vec3(0.79,0.77,0.74);
    vec3 rgb = base.rgb*light + 0.055*gloss + edge*vec3(0.055,0.075,0.11);
    pixel = vec4(pow(max(rgb,vec3(0)),vec3(1.0/2.2)),1);
}
)";

QString attach(GLuint program, GLenum kind, const char *code) {
    const auto shader = glCreateShader(kind);
    glShaderSource(shader, 1, &code, nullptr);
    glCompileShader(shader);
    GLint ok;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    char log[1024] = {};
    if (ok)
        glAttachShader(program, shader);
    else
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    glDeleteShader(shader);
    return ok ? QString() : QString("GLSL: ") + log;
}
} // namespace

Renderer::~Renderer() {
    for (const auto &b : batches) {
        glDeleteVertexArrays(1, &b.vao);
        glDeleteBuffers(1, &b.vertices);
        glDeleteBuffers(1, &b.indices);
        glDeleteTextures(1, &b.texture);
    }
    if (program)
        glDeleteProgram(program);
}

QString Renderer::upload(const Scene &scene) {
    program = glCreateProgram();
    if (auto error = attach(program, GL_VERTEX_SHADER, vertexShader); !error.isEmpty())
        return error;
    if (auto error = attach(program, GL_FRAGMENT_SHADER, fragmentShader); !error.isEmpty())
        return error;
    glLinkProgram(program);
    GLint ok;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
        return "Не удалось связать шейдеры OpenGL";

    auto lo = scene.meshes.first().vertices.first().position, hi = lo;
    glActiveTexture(GL_TEXTURE0);
    for (const auto &mesh : scene.meshes) {
        for (const auto &v : mesh.vertices)
            for (int i = 0; i < 3; ++i) {
                lo[i] = qMin(lo[i], v.position[i]);
                hi[i] = qMax(hi[i], v.position[i]);
            }
        Batch b{};
        glGenVertexArrays(1, &b.vao);
        glBindVertexArray(b.vao);
        glGenBuffers(1, &b.vertices);
        glBindBuffer(GL_ARRAY_BUFFER, b.vertices);
        glBufferData(GL_ARRAY_BUFFER, mesh.vertices.size() * sizeof(Vertex), mesh.vertices.data(), GL_STATIC_DRAW);
        auto attribute = [](unsigned index, int count, size_t offset) {
            glEnableVertexAttribArray(index);
            glVertexAttribPointer(index, count, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                  reinterpret_cast<const void *>(offset));
        };
        attribute(0, 3, offsetof(Vertex, position));
        attribute(1, 3, offsetof(Vertex, normal));
        attribute(2, 2, offsetof(Vertex, uv));
        attribute(3, 4, offsetof(Vertex, color));
        glGenBuffers(1, &b.indices);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b.indices);
        b.count = mesh.indices.size();
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, b.count * sizeof(quint32), mesh.indices.data(), GL_STATIC_DRAW);
        if (!mesh.texture.isNull()) {
            glGenTextures(1, &b.texture);
            glBindTexture(GL_TEXTURE_2D, b.texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, mesh.texture.width(), mesh.texture.height(),
                         0, GL_RGBA, GL_UNSIGNED_BYTE, mesh.texture.constBits());
            glGenerateMipmap(GL_TEXTURE_2D);
        }
        batches.append(b);
    }
    glBindVertexArray(0);
    center = (lo + hi) / 2;
    radius = 0;
    for (const auto &mesh : scene.meshes)
        for (const auto &v : mesh.vertices)
            radius = qMax(radius, (v.position - center).length());
    if (radius <= 0 || !qIsFinite(radius))
        return "Пустая геометрия";
    if (glGetError() != GL_NO_ERROR)
        return "Не удалось загрузить модель в OpenGL";
    return {};
}

void Renderer::draw(QSize size, const Camera &camera, bool transparent) {
    glViewport(0, 0, size.width(), size.height());
    if (transparent)
        glClearColor(0, 0, 0, 0);
    else
        glClearColor(0.075, 0.086, 0.11, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (batches.isEmpty() || size.isEmpty())
        return;

    QMatrix4x4 rotation;
    rotation.rotate(camera.pitch, 1, 0, 0);
    rotation.rotate(camera.yaw, 0, 1, 0);
    const float extent = 0.91f * camera.zoom * qMin(size.width(), size.height());
    QMatrix4x4 mvp;
    mvp.translate(camera.pan.x(), camera.pan.y(), 0);
    mvp.scale(extent / size.width(), extent / size.height(), -0.95f);
    mvp *= rotation;
    mvp.scale(1 / radius);
    mvp.translate(-center);

    glEnable(GL_DEPTH_TEST);
    glUseProgram(program);
    glUniformMatrix4fv(glGetUniformLocation(program, "mvp"), 1, GL_FALSE, mvp.constData());
    glUniformMatrix3fv(glGetUniformLocation(program, "rotation"), 1, GL_FALSE, rotation.normalMatrix().constData());
    glActiveTexture(GL_TEXTURE0);
    for (const auto &b : batches) {
        glBindVertexArray(b.vao);
        glBindTexture(GL_TEXTURE_2D, b.texture);
        glUniform1i(glGetUniformLocation(program, "textured"), b.texture != 0);
        glDrawElements(GL_TRIANGLES, b.count, GL_UNSIGNED_INT, nullptr);
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);
}
