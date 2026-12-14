#include "render.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QSurfaceFormat>
#include <cstdio>

int runViewer(const QString &path);

static void addLocalPlugins() {
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath() + "/plugins");
}

int main(int argc, char **argv) {
    if (argc > 1 && QByteArrayView(argv[1]) == "--thumbnail") {
        QCoreApplication app(argc, argv);
        addLocalPlugins();
        const auto args = app.arguments();
        const QSize size(args.value(2).toInt(), args.value(3).toInt());
        if (args.size() != 5 || size.isEmpty() || size.width() > 2048 || size.height() > 2048)
            return 2;
        const Scene scene = loadModel(args.last(), LoadMode::Thumbnail);
        QString error = scene.error;
        const auto image = error.isEmpty() ? thumbnail(scene, size, error) : QImage();
        if (image.isNull()) {
            qWarning().noquote() << error;
            return 1;
        }
        QFile output;
        return output.open(stdout, QIODevice::WriteOnly) && image.save(&output, "PNG") ? 0 : 1;
    }

    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGL);
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setDepthBufferSize(24);
    fmt.setSamples(4);
    QSurfaceFormat::setDefaultFormat(fmt);
    QApplication app(argc, argv);
    app.setDesktopFileName("kdolphinpreview");
    addLocalPlugins();
    auto args = app.arguments().mid(1);
    if (args.value(0) == "--")
        args.removeFirst();
    if (args.size() != 1 || args.first() == "--help") {
        fprintf(stderr, "kdolphinpreview [--] FILE\nkdolphinpreview --thumbnail WIDTH HEIGHT FILE > preview.png\n");
        return args.value(0) == "--help" ? 0 : 2;
    }
    return runViewer(QDir::current().absoluteFilePath(args.first()));
}
