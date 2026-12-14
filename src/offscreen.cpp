#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include "render.h"

namespace {
// The thumbnail process has no window system, even when Dolphin uses Wayland.
struct Offscreen {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;

    bool create(QSize size) {
        display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, nullptr, nullptr);
        if (!display || !eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API))
            return false;
        const EGLint configAttrs[] = {
            EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_DEPTH_SIZE, 24, EGL_NONE
        };
        EGLConfig config;
        EGLint count;
        if (!eglChooseConfig(display, configAttrs, &config, 1, &count) || !count)
            return false;
        const EGLint dims[] = {EGL_WIDTH, size.width(), EGL_HEIGHT, size.height(), EGL_NONE};
        surface = eglCreatePbufferSurface(display, config, dims);
        const EGLint attrs[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                                EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, attrs);
        return surface && context && eglMakeCurrent(display, surface, surface, context);
    }

    ~Offscreen() {
        if (!display)
            return;
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context)
            eglDestroyContext(display, context);
        if (surface)
            eglDestroySurface(display, surface);
        eglTerminate(display);
    }
};
} // namespace

QImage thumbnail(const Scene &scene, QSize size, QString &error) {
    const auto target = qMax(size.width(), size.height()) <= 1024 ? size * 2 : size;
    Offscreen surface;
    if (!surface.create(target)) {
        error = "Не удалось создать контекст EGL 3.3";
        return {};
    }
    Renderer renderer;
    error = renderer.upload(scene);
    if (!error.isEmpty())
        return {};
    renderer.draw(target, {}, true);
    QImage image(target, QImage::Format_RGBA8888);
    glReadPixels(0, 0, target.width(), target.height(), GL_RGBA, GL_UNSIGNED_BYTE, image.bits());
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    image.flip();
#else
    image = image.mirrored();
#endif
    return image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
