#include <KIO/ThumbnailCreator>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <QDataStream>
#include <QImage>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#ifdef GLB_PLUGIN
// One translated green triangle, deliberately far from the origin.
static QByteArray sample() {
    QByteArray json = R"({
        "asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
        "nodes":[{"mesh":0,"translation":[100,0,50]}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],
        "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0,1,0,1]}}],
        "buffers":[{"byteLength":36}],
        "bufferViews":[{"buffer":0,"byteLength":36}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":3,
                      "type":"VEC3","min":[-1,-1,0],"max":[1,1,0]}]
    })";
    while (json.size() % 4)
        json += ' ';
    QByteArray glb;
    QDataStream out(&glb, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.setFloatingPointPrecision(QDataStream::SinglePrecision);
    out << quint32(0x46546c67) << quint32(2) << quint32(28 + json.size() + 36);
    out << quint32(json.size()) << quint32(0x4e4f534a);
    out.writeRawData(json.data(), json.size());
    out << quint32(36) << quint32(0x004e4942);
    out << -1.f << -1.f << 0.f << 1.f << -1.f << 0.f << 0.f << 1.f << 0.f;
    return glb;
}

#endif

class PreviewTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    KIO::ThumbnailCreator *creator = nullptr;
    QString mime;

    void use(const QString &path, const QString &type) {
        const KPluginMetaData metadata(path);
        QCOMPARE(metadata.mimeTypes(), QStringList{type});
        auto result = KPluginFactory::instantiatePlugin<KIO::ThumbnailCreator>(metadata, this);
        QVERIFY2(result.plugin, qPrintable(result.errorString));
        creator = result.plugin;
        mime = type;
    }

    KIO::ThumbnailResult preview(const QByteArray &data, const QString &name = "Тест модели.GLB") {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
            qFatal("Failed to write test model");
        file.close();
        return creator->create(KIO::ThumbnailRequest(QUrl::fromLocalFile(file.fileName()),
                                                     {240, 160}, mime, 2, 0));
    }

private slots:
#ifdef GLB_PLUGIN
    void glb() {
        use(GLB_PLUGIN, "model/gltf-binary");
        const auto result = preview(sample());
        QVERIFY(result.isValid());
        const auto image = result.image();
        QCOMPARE(image.size(), QSize(240, 160));
        QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
        const auto center = image.pixelColor(120, 80);
        QCOMPARE(center.alpha(), 255);
        QVERIFY(center.green() > center.red() + 60);
    }

    void malformed() {
        use(GLB_PLUGIN, "model/gltf-binary");
        QVERIFY(!preview("garbage").isValid());
        auto truncated = sample();
        truncated.chop(1);
        QVERIFY(!preview(truncated).isValid());
        auto invalid = sample();
        invalid[20] = '!';
        QVERIFY(!preview(invalid).isValid());
    }

    void unsupported() {
        use(GLB_PLUGIN, "model/gltf-binary");
        QVERIFY(!preview(sample(), "model.txt").isValid());
        QVERIFY(!creator->create(KIO::ThumbnailRequest(QUrl("https://example.invalid/a.glb"),
                                                      {64, 64}, "model/gltf-binary", 1, 0)).isValid());
    }
#endif

#ifdef STL_PLUGIN
    void asciiStl() {
        use(STL_PLUGIN, "model/stl");
        const QByteArray text = "solid A\nfacet normal 0 0 0\nouter loop\n"
                                "vertex -1 0 -1\nvertex 1 0 -1\nvertex 0 0 +1e0\n"
                                "endloop\nendfacet\nendsolid A\n";
        const auto result = preview(text, "Тест модели.STL");
        QVERIFY(result.isValid());
        QCOMPARE(result.image().pixelColor(120, 80).alpha(), 255);
        QVERIFY(!preview(text.chopped(15), "cut.stl").isValid());
        QVERIFY(!preview("solid empty\nendsolid empty", "empty.stl").isValid());
    }

    void binaryStl() {
        use(STL_PLUGIN, "model/stl");
        QByteArray data;
        QDataStream out(&data, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);
        out.setFloatingPointPrecision(QDataStream::SinglePrecision);
        out.writeRawData(QByteArray("solid binary").leftJustified(80, ' ').data(), 80);
        out << quint32(1) << 0.f << 0.f << 0.f;
        out << -1.f << 0.f << -1.f << 1.f << 0.f << -1.f << 0.f << 0.f << 1.f << quint16(0);
        const auto result = preview(data, "binary.stl");
        QVERIFY(result.isValid());
        QCOMPARE(result.image().pixelColor(120, 80).alpha(), 255);
        QVERIFY(!preview(data.chopped(1), "short.stl").isValid());
        data[80] = 2;
        QVERIFY(!preview(data, "count.stl").isValid());
    }
#endif

#ifdef BLENDER_PLUGIN
    void invalidBlend() {
        use(BLENDER_PLUGIN, "application/x-blender");
        QVERIFY(!preview("broken", "broken.blend").isValid());
    }

    void compressedBlend() {
        use(BLENDER_PLUGIN, "application/x-blender");
        const QString blender = qEnvironmentVariable("KDOLPHINPREVIEW_BLENDER",
                                                      QStandardPaths::findExecutable("blender"));
        if (blender.isEmpty())
            QSKIP("Set KDOLPHINPREVIEW_BLENDER to test Blender export");
        QFile file(dir.filePath("cube.blend"));
        QProcess generate;
        generate.start(blender, {"--background", "--factory-startup", "--disable-autoexec", "--offline-mode",
                                 "--python-exit-code", "1", "--python-expr",
                                 "import bpy,sys; bpy.ops.wm.save_as_mainfile(filepath=sys.argv[-1],"
                                 "compress=True, check_existing=False)", "--", file.fileName()});
        QVERIFY(generate.waitForFinished(30000));
        QCOMPARE(generate.exitCode(), 0);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto result = preview(file.readAll(), "Куб с пробелами.blend");
        QVERIFY(result.isValid());
        QCOMPARE(result.image().pixelColor(120, 80).alpha(), 255);
    }
#endif
};

QTEST_GUILESS_MAIN(PreviewTest)
#include "preview.moc"
