#include "ui/hypbr_material.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <cstdio>
#include <algorithm>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(int argc,char**argv){
 QCoreApplication app(argc,argv);if(argc!=2)return 2;
 QDir source(QString::fromUtf8(argv[1]));
 auto original=hsLoadHypbr(source.filePath("material.json"));
 CHECK(original.valid&&original.id=="classic_red_brick"&&original.size==512&&original.preview.width()>0);
 QTemporaryDir temp;CHECK(temp.isValid());QDir d(temp.path());
 for(const auto& name:{"material.json","albedo_delit.png","normal.png","orm.png","atlas.png","preview.png"})
  CHECK(QFile::copy(source.filePath(name),d.filePath(name)));
 auto load=[&]{return hsLoadHypbr(d.filePath("material.json"));};
 CHECK(load().valid);
 QImage atlas(d.filePath("atlas.png"));atlas.setPixelColor(0,0,QColor(1,2,3));CHECK(atlas.save(d.filePath("atlas.png")));
 CHECK(!load().valid);
 QImage alpha=QImage(source.filePath("atlas.png")).convertToFormat(QImage::Format_ARGB32);
 alpha.setPixelColor(0,0,QColor(0,0,0,0));CHECK(alpha.save(d.filePath("atlas.png"))&&!load().valid);
 CHECK(QFile::remove(d.filePath("atlas.png"))&&QFile::copy(source.filePath("atlas.png"),d.filePath("atlas.png")));
 QFile map(d.filePath("normal.png"));CHECK(map.open(QIODevice::Append));CHECK(map.write("x")==1);map.close();CHECK(!load().valid);
 CHECK(QFile::remove(map.fileName())&&QFile::copy(source.filePath("normal.png"),map.fileName()));
 QFile mf(d.filePath("material.json"));CHECK(mf.open(QIODevice::ReadOnly));auto receipt=mf.readAll();mf.close();
 auto change=[&](QByteArray bytes){if(!mf.open(QIODevice::WriteOnly|QIODevice::Truncate))return false;auto n=mf.write(bytes);mf.close();return n==bytes.size();};
 auto bad=receipt;bad.replace("\"passed\": true","\"passed\": false");CHECK(change(bad)&&!load().valid);
 bad=receipt;bad.replace("\"size\": 512","\"size\": 8192");CHECK(change(bad)&&!load().valid);
 bad=receipt;bad.replace("classic_red_brick","../escape");CHECK(change(bad)&&!load().valid);
 CHECK(change(receipt)&&load().valid);
 CHECK(QFile::remove(map.fileName())&&QFile::link(source.filePath("normal.png"),map.fileName())&&!load().valid);
 CHECK(QFile::remove(map.fileName()));
 // Synthetic larger bundles exercise the same validation bounds without
 // generating additional material assets or claiming GPU qualification.
 for(int n:{1024,2048}){
  auto obj=QJsonDocument::fromJson(receipt).object();auto recipe=obj.value("recipe").toObject();recipe["size"]=n;obj["recipe"]=recipe;
  QJsonObject maps;QImage packed(3*(n+2),n+2,QImage::Format_RGB32);
  int i=0;
  for(const char*name:{"albedo_delit.png","normal.png","orm.png"}){
   QImage img(n,n,QImage::Format_RGB32);const QRgb color=qRgb(24+40*i,100+i,180-i);img.fill(color);
   CHECK(img.save(d.filePath(name)));auto bytes=hsHypbrRead(d,name,64*1024*1024);
   maps[name]=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
   for(int y=0;y<n+2;y++){auto*row=reinterpret_cast<QRgb*>(packed.scanLine(y));std::fill(row+i*(n+2),row+(i+1)*(n+2),color);}i++;
  }
  obj["maps"]=maps;CHECK(packed.save(d.filePath("atlas.png"))&&change(QJsonDocument(obj).toJson()));
  auto large=load();CHECK(large.valid&&large.size==n&&large.preview.size()==QSize(192,192));
 }
 puts("HYPBR_MANIFEST_PASS=1 sizes=512,1024,2048");
}
