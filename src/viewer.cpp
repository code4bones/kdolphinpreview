#include "render.h"
#include <QApplication>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QKeyEvent>
#include <QLabel>
#include <QOpenGLWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <cmath>

class Viewer final : public QOpenGLWidget {
public:
    explicit Viewer(const QString &path) {
        setWindowTitle(QFileInfo(path).fileName() + " — KDolphinPreview");
        resize(1100, 750);
        setMouseTracking(true);
        setCursor(Qt::OpenHandCursor);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(20, 20, 20, 28);
        layout->addStretch();
        layout->addWidget(&status, 0, Qt::AlignCenter);
        layout->addStretch();
        layout->addWidget(&hint, 0, Qt::AlignCenter);
        for (auto *label : {&status, &hint}) {
            label->setTextFormat(Qt::PlainText);
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
            label->setStyleSheet("color:#e4e9f1; background:rgba(38,44,55,218);"
                                 "border-radius:8px; font-size:14px;");
            label->setAlignment(Qt::AlignCenter);
            label->setContentsMargins(18, 10, 18, 10);
        }
        status.setWordWrap(true);
        status.setText("Загрузка модели…");
        idle.setSingleShot(true);
        connect(&idle, &QTimer::timeout, &hint, &QLabel::hide);
        connect(&loading, &QFutureWatcher<Scene>::finished, this, [this] {
            auto scene = loading.future().takeResult();
            if (!scene.error.isEmpty()) {
                status.setText(scene.error);
                return;
            }
            if (!isValid()) {
                status.setText("Для просмотра требуется OpenGL 3.3");
                return;
            }
            makeCurrent();
            auto error = renderer.upload(scene);
            doneCurrent();
            if (!error.isEmpty()) {
                status.setText(error);
                return;
            }
            ready = true;
            status.hide();
            idle.start(4200);
            update();
        });
        loading.setFuture(QtConcurrent::run(loadModel, path, LoadMode::Viewer));
    }

    ~Viewer() override {
        // Renderer releases its resources before the base widget destroys the context.
        if (isValid())
            makeCurrent();
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QOpenGLWidget::resizeEvent(event);
        hint.setText(width() < 760
            ? "ЛКМ  вращать    ПКМ  двигать    Колесо  масштаб\nR  сброс     F11  окно     Esc  выход"
            : "ЛКМ  вращать     ПКМ  двигать     Колесо  масштаб     R  сброс     F11  окно     Esc  выход");
    }

    void paintGL() override {
        if (ready)
            renderer.draw(size() * devicePixelRatioF(), camera, false);
        else {
            glClearColor(0.075, 0.086, 0.11, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        }
    }

    void mousePressEvent(QMouseEvent *e) override {
        last = e->position();
        setCursor(Qt::ClosedHandCursor);
    }

    void mouseReleaseEvent(QMouseEvent *) override { setCursor(Qt::OpenHandCursor); }

    void mouseMoveEvent(QMouseEvent *e) override {
        const auto delta = e->position() - last;
        last = e->position();
        if (e->buttons() & Qt::LeftButton) {
            camera.yaw += delta.x() * 0.45;
            camera.pitch += delta.y() * 0.45;
        } else if (e->buttons() & (Qt::RightButton | Qt::MiddleButton)) {
            camera.pan += QPointF(2 * delta.x() / width(), -2 * delta.y() / height());
        } else {
            hint.show();
            idle.start(2800);
            return;
        }
        hint.hide();
        update();
    }

    void wheelEvent(QWheelEvent *e) override {
        const float factor = std::pow(1.15, e->angleDelta().y() / 120.0);
        const float zoom = qBound(0.08f, camera.zoom * factor, 50.0f);
        const QPointF cursor(2 * e->position().x() / width() - 1, 1 - 2 * e->position().y() / height());
        camera.pan = cursor + (camera.pan - cursor) * (zoom / camera.zoom);
        camera.zoom = zoom;
        update();
    }

    void keyPressEvent(QKeyEvent *e) override {
        switch (e->key()) {
        case Qt::Key_Escape: close(); break;
        case Qt::Key_F11: isFullScreen() ? showNormal() : showFullScreen(); break;
        case Qt::Key_R:
        case Qt::Key_Home: camera = {}; update(); break;
        default: QOpenGLWidget::keyPressEvent(e);
        }
    }

private:
    QFutureWatcher<Scene> loading;
    QLabel status, hint;
    QTimer idle;
    QPointF last;
    Camera camera;
    Renderer renderer;
    bool ready = false;
};

int runViewer(const QString &path) {
    Viewer viewer(path);
    viewer.showFullScreen();
    return QApplication::exec();
}
