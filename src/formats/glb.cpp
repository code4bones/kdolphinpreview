#include "glbreader.h"

class GlbFormat final : public QObject, public ModelFormat {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID MODEL_FORMAT_IID FILE "glb.json")
    Q_INTERFACES(ModelFormat)
public:
    Scene load(const QString &path, LoadMode) const override {
        return readGlb(path);
    }
};

#include "glb.moc"
