#pragma once
#include "format.h"

struct Camera {
    float pitch = 18, yaw = -28, zoom = 1;
    QPointF pan;
};

// Use only with a current desktop GL 3.3 context, including destruction.
class Renderer {
public:
    Renderer() = default;
    Q_DISABLE_COPY_MOVE(Renderer)
    ~Renderer();
    QString upload(const Scene &scene);
    void draw(QSize size, const Camera &camera, bool transparent);

private:
    struct Batch {
        unsigned vao, vertices, indices, texture;
        int count;
    };
    QList<Batch> batches;
    unsigned program = 0;
    QVector3D center;
    float radius = 1;
};

QImage thumbnail(const Scene &scene, QSize size, QString &error);
