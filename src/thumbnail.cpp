#include <KIO/ThumbnailCreator>
#include <KPluginFactory>
#include <QImage>
#include <QProcess>

class ModelThumbnail final : public KIO::ThumbnailCreator {
    Q_OBJECT
public:
    using ThumbnailCreator::ThumbnailCreator;

    KIO::ThumbnailResult create(const KIO::ThumbnailRequest &request) override {
        const auto size = request.targetSize().boundedTo({2048, 2048});
        if (!request.url().isLocalFile() || size.isEmpty())
            return KIO::ThumbnailResult::fail();

        // Keep the importer and graphics driver out of the KIO worker.
        QProcess renderer;
        renderer.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        renderer.start("kdolphinpreview", {"--thumbnail", QString::number(size.width()),
                                           QString::number(size.height()), request.url().toLocalFile()});
        if (!renderer.waitForFinished(15000)) {
            renderer.kill();
            renderer.waitForFinished();
            return KIO::ThumbnailResult::fail();
        }
        if (renderer.exitStatus() != QProcess::NormalExit || renderer.exitCode())
            return KIO::ThumbnailResult::fail();
        const auto image = QImage::fromData(renderer.readAllStandardOutput(), "PNG");
        return image.isNull() ? KIO::ThumbnailResult::fail() : KIO::ThumbnailResult::pass(image);
    }
};

K_PLUGIN_CLASS_WITH_JSON(ModelThumbnail, "thumbnail.json")
#include "thumbnail.moc"
