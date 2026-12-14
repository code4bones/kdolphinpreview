#include "glbreader.h"
#include "stlreader.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace {
QString blenderPath() {
    QString path = qEnvironmentVariable("KDOLPHINPREVIEW_BLENDER");
    if (path.isEmpty()) {
        QSettings settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                               + "/kdolphinpreviewrc", QSettings::IniFormat);
        path = settings.value("Blender/Executable").toString();
    }
    if (path.isEmpty())
        path = QStandardPaths::findExecutable("blender");
    if (path.isEmpty()) {
        // Portable Blender installations often register a launcher outside PATH.
        const auto desktop = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, "Blender3D.desktop");
        if (!desktop.isEmpty()) {
            QSettings entry(desktop, QSettings::IniFormat);
            const auto command = QProcess::splitCommand(entry.value("Desktop Entry/Exec").toString());
            const QFileInfo launcher(command.value(0));
            if (launcher.isAbsolute() && (launcher.fileName() == "blender-launcher" || launcher.fileName() == "blender"))
                path = launcher.dir().filePath("blender");
        }
    }
    const QFileInfo exe(path);
    return exe.isAbsolute() && exe.isFile() && exe.isExecutable() ? exe.canonicalFilePath() : QString();
}

// Pass only fixed paths to Python, never interpolate file names into code.
constexpr auto exportScene = R"PY(
import bpy
bpy.ops.wm.open_mainfile(filepath="/input.blend", load_ui=False, use_scripts=False)
import sys
if sys.argv[-1] == "thumbnail":
    # KIO cancels slow requests. Blender's native STL exporter skips the
    # cost of importing glTF tools and converting textures for a small preview.
    result = bpy.ops.wm.stl_export(filepath="/out/scene.stl", apply_modifiers=True)
else:
    result = bpy.ops.export_scene.gltf(
        filepath="/out/scene.glb", export_format="GLB", use_active_scene=True,
        use_visible=True, export_animations=False, export_skins=False, export_apply=True)
if "FINISHED" not in result:
    raise RuntimeError("Blender export failed")
)PY";

QStringList sandbox(const QString &executable, const QString &input, const QString &output) {
    QStringList args = {
        "--unshare-all", "--die-with-parent", "--new-session", "--clearenv",
        "--setenv", "HOME", "/tmp", "--setenv", "PATH", "/usr/bin", "--setenv", "LANG", "C.UTF-8",
        "--ro-bind", "/usr", "/usr", "--symlink", "usr/bin", "/bin",
        "--symlink", "usr/lib", "/lib", "--symlink", "usr/lib64", "/lib64",
        "--ro-bind-try", "/etc/ld.so.cache", "/etc/ld.so.cache",
        // Ubuntu's BLAS and LAPACK symlinks resolve through update-alternatives.
        "--ro-bind-try", "/etc/alternatives", "/etc/alternatives",
        "--ro-bind-try", "/etc/fonts", "/etc/fonts",
        "--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp",
        "--ro-bind", input, "/input.blend", "--bind", output, "/out", "--chdir", "/tmp"
    };
    QString binary = executable;
    if (!binary.startsWith("/usr/")) {
        // Portable builds need the adjacent versioned scripts and libraries.
        args << "--ro-bind" << QFileInfo(binary).absolutePath() << "/opt/blender";
        binary = "/opt/blender/" + QFileInfo(binary).fileName();
    }
    args << binary << "--background" << "--factory-startup" << "--disable-autoexec"
         << "--offline-mode" << "--threads" << "4" << "--python-exit-code" << "1"
         << "--python-expr" << exportScene;
    return args;
}
} // namespace

class BlenderFormat final : public QObject, public ModelFormat {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID MODEL_FORMAT_IID FILE "blender.json")
    Q_INTERFACES(ModelFormat)
public:
    Scene load(const QString &path, LoadMode mode) const override {
        QFile input(path);
        if (!QFileInfo(path).isFile() || !input.open(QIODevice::ReadOnly))
            return {.error = "Не удалось открыть файл Blender"};
        const auto header = input.peek(16);
        if (!header.startsWith("BLENDER") && !header.startsWith("\x28\xb5\x2f\xfd")
            && !header.startsWith("\x1f\x8b"))
            return {.error = "Некорректный заголовок Blender"};
        const auto executable = blenderPath();
        if (executable.isEmpty())
            return {.error = "Blender не найден. Укажите путь в kdolphinpreviewrc, раздел [Blender], ключ Executable."};
        QTemporaryDir output;
        if (!output.isValid())
            return {.error = "Не удалось создать временную папку"};

        QProcess process;
        process.setStandardOutputFile(QProcess::nullDevice());
        const bool preview = mode == LoadMode::Thumbnail;
        auto args = sandbox(executable, QFileInfo(input).absoluteFilePath(), output.path());
        args << "--" << (preview ? "thumbnail" : "viewer");
        process.start("/usr/bin/bwrap", args);
        if (!process.waitForStarted(3000))
            return {.error = "Не удалось запустить bubblewrap"};
        if (!process.waitForFinished(60000)) {
            process.kill();
            process.waitForFinished();
            return {.error = "Blender не завершил экспорт за 60 секунд"};
        }
        const QFileInfo model(output.filePath(preview ? "scene.stl" : "scene.glb"));
        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0
            || !model.isFile() || model.isSymLink()) {
            qWarning().noquote() << process.readAllStandardError().right(1500);
            return {.error = "Не удалось экспортировать сцену Blender. Проверьте версию Blender и доступность bubblewrap."};
        }
        return preview ? readStl(model.filePath()) : readGlb(model.filePath());
    }
};

#include "blender.moc"
