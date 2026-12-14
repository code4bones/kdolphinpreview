#include "stlreader.h"

class StlFormat final : public QObject, public ModelFormat {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID MODEL_FORMAT_IID FILE "stl.json")
    Q_INTERFACES(ModelFormat)
public:
    Scene load(const QString &path, LoadMode) const override {
        return readStl(path);
    }
};

#include "stl.moc"
