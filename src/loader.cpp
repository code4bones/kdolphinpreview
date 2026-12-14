#include "format.h"
#include <QCoreApplication>
#include <QDir>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QPluginLoader>

Scene loadModel(const QString &path, LoadMode mode) {
    const auto mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    for (const auto &root : QCoreApplication::libraryPaths()) {
        QDir dir(root + "/kdolphinpreview/formats");
        for (const auto &name : dir.entryList({"*.so"}, QDir::Files)) {
            QPluginLoader plugin(dir.absoluteFilePath(name));
            const auto info = plugin.metaData();
            if (info["IID"] != MODEL_FORMAT_IID || info["MetaData"]["MimeType"] != mime)
                continue;
            if (auto *format = qobject_cast<ModelFormat *>(plugin.instance()))
                return format->load(path, mode);
            return {.error = plugin.errorString()};
        }
    }
    return {.error = "Нет обработчика для " + mime};
}
