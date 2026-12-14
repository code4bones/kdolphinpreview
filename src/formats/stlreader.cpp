#include "stlreader.h"
#include <QFile>
#include <QFileInfo>
#include <QtEndian>
#include <charconv>
#include <cmath>

namespace {
constexpr quint32 maxTriangles = 3'000'000;

bool triangle(Mesh &mesh, QVector3D a, QVector3D b, QVector3D c) {
    // STL coordinates are commonly Z-up. Recompute flat normals because many
    // exporters write zeros in the normal field.
    const auto normal = QVector3D::crossProduct(b - a, c - a);
    const float length = normal.length();
    if (!std::isfinite(length) || mesh.vertices.size() >= 3 * maxTriangles)
        return false;
    if (length == 0)
        return true;
    const auto unit = normal / length;
    for (const auto &point : {a, b, c}) {
        mesh.indices.append(mesh.vertices.size());
        mesh.vertices.append({point, unit, {}, {0.58f, 0.68f, 0.81f, 1}});
    }
    return true;
}

QVector3D binaryPoint(const char *p) {
    return {qFromLittleEndian<float>(p), qFromLittleEndian<float>(p + 8), -qFromLittleEndian<float>(p + 4)};
}

bool binaryStl(QByteArrayView data, quint32 count, Mesh &mesh) {
    if (count > maxTriangles)
        return false;
    mesh.vertices.reserve(3 * count);
    mesh.indices.reserve(3 * count);
    for (quint32 i = 0; i < count; ++i) {
        const auto *p = data.data() + 84 + 50 * i + 12;
        if (!triangle(mesh, binaryPoint(p), binaryPoint(p + 12), binaryPoint(p + 24)))
            return false;
    }
    return true;
}

class AsciiStl {
    QByteArrayView rest;

    QByteArrayView token() {
        while (!rest.empty() && rest.front() <= ' ')
            rest.slice(1);
        qsizetype n = 0;
        while (n < rest.size() && rest[n] > ' ')
            ++n;
        auto word = rest.first(n);
        rest.slice(n);
        return word;
    }

    bool take(QByteArrayView expected) {
        return token().compare(expected, Qt::CaseInsensitive) == 0;
    }

    void skipName() {
        const auto end = rest.indexOf('\n');
        rest.slice(end < 0 ? rest.size() : end + 1);
    }

    bool point(QVector3D &out) {
        float xyz[3];
        for (auto &value : xyz) {
            auto word = token();
            if (word.startsWith('+'))
                word.slice(1);
            if (word.empty())
                return false;
            const auto result = std::from_chars(word.begin(), word.end(), value);
            if (result.ec != std::errc() || result.ptr != word.end() || !std::isfinite(value))
                return false;
        }
        out = {xyz[0], xyz[2], -xyz[1]};
        return true;
    }

public:
    explicit AsciiStl(QByteArrayView data) : rest(data.trimmed()) {}

    bool read(Mesh &mesh) {
        while (!rest.empty()) {
            if (!take("solid"))
                return false;
            skipName();
            auto tag = token();
            while (tag.compare("facet", Qt::CaseInsensitive) == 0) {
                QVector3D unused, a, b, c;
                if (!take("normal") || !point(unused) || !take("outer") || !take("loop")
                    || !take("vertex") || !point(a) || !take("vertex") || !point(b)
                    || !take("vertex") || !point(c) || !take("endloop") || !take("endfacet")
                    || !triangle(mesh, a, b, c))
                    return false;
                tag = token();
            }
            if (tag.compare("endsolid", Qt::CaseInsensitive) != 0)
                return false;
            skipName();
        }
        return true;
    }
};
} // namespace

Scene readStl(const QString &path) {
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return {.error = "Не удалось открыть STL"};
    if (file.size() > 512LL * 1024 * 1024)
        return {.error = "Размер STL превышает 512 МиБ"};
    const auto data = file.readAll();
    // A binary STL header can also start with "solid".
    const auto count = data.size() >= 84 ? qFromLittleEndian<quint32>(data.data() + 80) : 0;
    Mesh mesh;
    const bool ok = data.size() == 84 + 50LL * count ? binaryStl(data, count, mesh)
                                                    : AsciiStl(data).read(mesh);
    if (!ok || mesh.indices.isEmpty())
        return {.error = "Повреждённый или пустой STL либо превышен лимит в 3 млн треугольников"};
    return {.meshes = {std::move(mesh)}};
}
