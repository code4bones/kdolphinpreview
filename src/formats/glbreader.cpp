#include "glbreader.h"
#include <QFile>
#include <QFileInfo>
#include <QtEndian>
#include <assimp/IOSystem.hpp>
#include <assimp/Importer.hpp>
#include <assimp/config.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <cmath>

namespace {
// ReadFileFromMemory handles the main document. Never follow references
// to other files while generating a preview of an untrusted model.
class NoExternalFiles final : public Assimp::IOSystem {
public:
    bool Exists(const char *) const override { return false; }
    char getOsSeparator() const override { return '/'; }
    Assimp::IOStream *Open(const char *, const char *) override { return nullptr; }
    void Close(Assimp::IOStream *) override {}
};

QImage baseTexture(const aiScene &scene, const aiMaterial &mat) {
    aiString name;
    if (mat.GetTexture(aiTextureType_BASE_COLOR, 0, &name) != AI_SUCCESS)
        return {};
    const auto *tex = scene.GetEmbeddedTexture(name.C_Str());
    if (!tex || tex->mHeight)
        return {};
    const auto *data = reinterpret_cast<const uchar *>(tex->pcData);
    return QImage::fromData(data, tex->mWidth).convertToFormat(QImage::Format_RGBA8888);
}

QVector4D rgba(aiColor4D c) {
    return {c.r, c.g, c.b, c.a};
}

QVector3D vec(aiVector3D v) {
    return {v.x, v.y, v.z};
}
} // namespace

Scene readGlb(const QString &path) {
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return {.error = "Не удалось открыть файл"};
    if (file.size() > 512LL * 1024 * 1024)
        return {.error = "Размер GLB превышает 512 МиБ"};
    const auto header = file.peek(20);
    if (header.size() != 20 || !header.startsWith("glTF") || !header.endsWith("JSON")
        || qFromLittleEndian<quint32>(header.data() + 4) != 2
        || qFromLittleEndian<quint32>(header.data() + 8) != file.size()
        || qFromLittleEndian<quint32>(header.data() + 12) > file.size() - 20)
        return {.error = "Некорректный заголовок GLB 2.0"};

    Assimp::Importer importer;
    importer.SetIOHandler(new NoExternalFiles);
    importer.SetPropertyFloat(AI_CONFIG_PP_GSN_MAX_SMOOTHING_ANGLE, 65.0f);
    // Bake node transforms into world space. Restore glTF's top-left UV
    // origin because we upload Qt image rows directly.
    const unsigned flags = aiProcess_Triangulate | aiProcess_SortByPType | aiProcess_FlipUVs
                         | aiProcess_GenSmoothNormals | aiProcess_PreTransformVertices
                         | aiProcess_ValidateDataStructure;
    const auto data = file.readAll();
    const auto *src = importer.ReadFileFromMemory(data.data(), data.size(), flags, "glb");
    if (!src)
        return {.error = QString::fromUtf8(importer.GetErrorString())};

    Scene result;
    QHash<unsigned, QImage> textures;
    for (unsigned m = 0; m < src->mNumMeshes; ++m) {
        const auto &in = *src->mMeshes[m];
        if (!(in.mPrimitiveTypes & aiPrimitiveType_TRIANGLE) || !in.HasNormals())
            continue;
        const auto &mat = *src->mMaterials[in.mMaterialIndex];
        aiColor4D base(1, 1, 1, 1);
        mat.Get(AI_MATKEY_BASE_COLOR, base);
        Mesh mesh;
        if (in.HasTextureCoords(0)) {
            if (!textures.contains(in.mMaterialIndex))
                textures.insert(in.mMaterialIndex, baseTexture(*src, mat));
            mesh.texture = textures.value(in.mMaterialIndex);
        }
        mesh.vertices.reserve(in.mNumVertices);
        for (unsigned i = 0; i < in.mNumVertices; ++i) {
            const auto p = vec(in.mVertices[i]);
            if (!std::isfinite(p.lengthSquared()))
                return {.error = "Некорректные координаты GLB"};
            const auto uv = in.HasTextureCoords(0) ? vec(in.mTextureCoords[0][i]).toVector2D() : QVector2D();
            auto color = rgba(base);
            if (in.HasVertexColors(0))
                color *= rgba(in.mColors[0][i]);
            mesh.vertices.append({p, vec(in.mNormals[i]), uv, color});
        }
        mesh.indices.reserve(3LL * in.mNumFaces);
        for (unsigned f = 0; f < in.mNumFaces; ++f) {
            const auto &face = in.mFaces[f];
            if (face.mNumIndices == 3)
                for (int j = 0; j < 3; ++j)
                    mesh.indices.append(face.mIndices[j]);
        }
        if (!mesh.indices.isEmpty())
            result.meshes.append(std::move(mesh));
    }
    if (result.meshes.isEmpty())
        result.error = "В GLB нет треугольников";
    return result;
}
