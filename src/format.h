#pragma once

#include <QImage>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QtPlugin>

struct Vertex {
    QVector3D position, normal;
    QVector2D uv;
    QVector4D color;
};

struct Mesh {
    QList<Vertex> vertices;
    QList<quint32> indices;
    QImage texture;
};

struct Scene {
    QList<Mesh> meshes;
    QString error;
};

enum class LoadMode { Thumbnail, Viewer };

class ModelFormat {
public:
    virtual ~ModelFormat() = default;
    virtual Scene load(const QString &path, LoadMode mode) const = 0;
};

#define MODEL_FORMAT_IID "org.kdolphinpreview.ModelFormat/1.0"
Q_DECLARE_INTERFACE(ModelFormat, MODEL_FORMAT_IID)

Scene loadModel(const QString &path, LoadMode mode);
