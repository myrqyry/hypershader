#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>
#include <QCryptographicHash>
#include <QImageReader>
#include <QImage>
#include <QBuffer>
#include <QSaveFile>
#include <array>
#include <cmath>
#include <cstring>

struct HSHypbrMaterial {
    bool valid=false;
    QString id,manifest,atlas,error;
    int size=0;
    double widthM=0,heightM=0;
    QImage preview,packed;
};
inline QByteArray hsHypbrRead(const QDir&root,const QString&name,qint64 limit)
{
    const QFileInfo info(root.filePath(name));
    if(!info.isFile()||info.isSymLink()||info.size()<=0||info.size()>limit||
       info.canonicalPath()!=root.absolutePath())return {};
    QFile f(info.absoluteFilePath());
    if(!f.open(QIODevice::ReadOnly))return {};
    auto bytes=f.read(limit+1);
    return bytes.size()<=limit?bytes:QByteArray();
}
inline QImage hsHypbrDecode(QByteArray&bytes,QSize expected,bool requireOpaque=false)
{
    QBuffer buffer(&bytes);
    if(bytes.isEmpty()||!buffer.open(QIODevice::ReadOnly))return {};
    QImageReader reader(&buffer,"png");
    if(reader.size()!=expected)return {};
    auto image=reader.read();
    if(image.size()!=expected||(requireOpaque&&image.hasAlphaChannel()))return {};
    return image.convertToFormat(QImage::Format_RGB32);
}
inline HSHypbrMaterial hsLoadHypbr(const QString&manifest,bool retainAtlas=false)
{
    HSHypbrMaterial m;
    auto fail=[&](const QString&why){m.error=why;return m;};
    const QFileInfo info(manifest);
    if(info.fileName()!="material.json"||info.isSymLink()||info.canonicalPath().isEmpty())return fail("Choose a local material.json.");
    const QDir root(info.canonicalPath());
    const auto json=QJsonDocument::fromJson(hsHypbrRead(root,"material.json",256*1024));
    if(!json.isObject())return fail("Invalid or oversized manifest.");
    const auto obj=json.object(),recipe=obj.value("recipe").toObject(),maps=obj.value("maps").toObject();
    if(obj.value("schema").toDouble()!=1||obj.value("engine").toString()!="hypbr"||
       obj.value("engine_commit").toString()!="83a0cb859ad03324185632019402ba01ba31f242"||
       !obj.value("verification").toObject().value("passed").isBool()||
       !obj.value("verification").toObject().value("passed").toBool())
        return fail("Expected verified HypBR schema 1 from the supported engine revision.");
    m.id=recipe.value("id").toString();
    if(!QRegularExpression("^[A-Za-z0-9_-]{1,80}$").match(m.id).hasMatch())return fail("Invalid material ID.");
    const double size=recipe.value("size").toDouble();
    if(size!=512&&size!=1024&&size!=2048)return fail("Unsupported map size.");
    m.size=int(size);
    const auto setup=obj.value("shader_setup").toObject();
    if(setup.value("normal_space").toString()!="OpenGL (+Y)"||
       setup.value("orm_packing").toString()!="R=AO, G=Roughness, B=Metallic"||
       setup.value("albedo_colorspace").toString()!="sRGB"||setup.value("data_colorspace").toString()!="Linear")
        return fail("Unsupported normal, ORM or color-space convention.");
    const auto meters=obj.value("real_world_size_m").toArray();
    if(meters.size()==2){m.widthM=meters[0].toDouble();m.heightM=meters[1].toDouble();}
    if(!std::isfinite(m.widthM)||!std::isfinite(m.heightM)||m.widthM<=0||m.heightM<=0)
        return fail("Invalid material dimensions.");
    constexpr qint64 maxPng=64*1024*1024;
    const int pitch=m.size+2;
    auto packed=hsHypbrRead(root,"atlas.png",maxPng);
    auto atlas=hsHypbrDecode(packed,QSize(pitch*3,pitch),true);packed.clear();
    if(atlas.isNull())return fail("Missing or invalid packed atlas; run the HypBR atlas packer.");
    const char*names[]={"albedo_delit.png","normal.png","orm.png"};
    for(int i=0;i<3;i++){
        auto bytes=hsHypbrRead(root,names[i],maxPng);
        auto hash=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();
        if(bytes.isEmpty()||hash!=maps.value(names[i]).toString().toLatin1())return fail(QString("Map hash mismatch: %1").arg(names[i]));
        auto map=hsHypbrDecode(bytes,QSize(m.size,m.size));
        if(map.isNull())return fail(QString("Invalid map: %1").arg(names[i]));
        const int x=i*pitch,n=m.size;
        for(int y=0;y<pitch;y++){
            const auto *a=reinterpret_cast<const QRgb*>(atlas.constScanLine(y))+x;
            const auto *b=reinterpret_cast<const QRgb*>(map.constScanLine((y+n-1)%n));
            if(a[0]!=b[n-1]||a[n+1]!=b[0]||std::memcmp(a+1,b,size_t(n)*sizeof(QRgb)))
                return fail(QString("Atlas interior or repeat gutter mismatch: %1").arg(names[i]));
        }
    }
    // Thumbnail derived from the verified albedo, not untrusted preview metadata.
    m.preview=atlas.copy(1,1,m.size,m.size).scaled(192,192,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    m.manifest=info.canonicalFilePath();m.atlas=root.filePath("atlas.png");m.valid=true;
    if(retainAtlas)m.packed=std::move(atlas);
    return m;
}

// A/B/C each occupy a row of three guttered maps. No resampling, new
// sampler or runtime texture assembly. Only previously verified images
// from the worker are accepted here.
inline HSHypbrMaterial hsBuildHypbrMulti(const std::array<HSHypbrMaterial,3>&materials,const QString&directory)
{
    HSHypbrMaterial result;
    auto fail=[&](const QString&reason){result.error=reason;return result;};
    const int n=materials[0].size;
    if(n!=512&&n!=1024)return fail("Three-material atlases support 512 or 1024 px per map.");
    const int pitch=n+2;
    for(const auto&m:materials)
        if(!m.valid||m.size!=n||m.packed.size()!=QSize(3*pitch,pitch)||m.packed.format()!=QImage::Format_RGB32)
            return fail("Assign three verified bundles with the same map size.");
    QImage atlas(3*pitch,3*pitch,QImage::Format_RGB32);
    if(atlas.isNull())return fail("Could not allocate packed atlas.");
    for(int row=0;row<3;row++)
        for(int y=0;y<pitch;y++)
            std::memcpy(atlas.scanLine(row*pitch+y),materials[row].packed.constScanLine(y),size_t(3*pitch)*4);
    QByteArray png;QBuffer buffer(&png);
    if(!buffer.open(QIODevice::WriteOnly)||!atlas.save(&buffer,"PNG")||png.isEmpty()||png.size()>64*1024*1024)
        return fail("Could not encode packed atlas.");
    buffer.close();
    if(directory.isEmpty()||!QDir().mkpath(directory))return fail("Could not create material cache.");
    const QString canonical=QFileInfo(directory).canonicalFilePath();
    if(QFileInfo(directory).isSymLink()||canonical.isEmpty())return fail("Invalid material cache.");
    const QDir root(canonical);
    const auto hash=QString::fromLatin1(QCryptographicHash::hash(png,QCryptographicHash::Sha256).toHex());
    const QString name="multi-v1-"+hash+".png";
    const QString path=root.filePath(name);
    if(QFileInfo::exists(path)||QFileInfo(path).isSymLink()){
        if(hsHypbrRead(root,name,64*1024*1024)!=png)return fail("Existing cached atlas has changed; no file overwritten.");
    }else{
        QSaveFile file(path);file.setDirectWriteFallback(false);
        if(!file.open(QIODevice::WriteOnly)||file.write(png)!=png.size()||!file.commit())
            return fail("Could not save packed atlas.");
    }
    result.valid=true;result.size=n;result.atlas=path;
    result.id=materials[0].id+" / "+materials[1].id+" / "+materials[2].id;
    return result;
}
