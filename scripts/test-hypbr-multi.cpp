#include "ui/hypbr_material.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <cstdio>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(int argc,char**argv){
 QCoreApplication app(argc,argv);if(argc!=2)return 2;
 auto material=hsLoadHypbr(QString::fromUtf8(argv[1]),true);
 CHECK(material.valid&&!material.packed.isNull());
 QTemporaryDir temp;CHECK(temp.isValid());
 std::array<HSHypbrMaterial,3> materials={material,material,material};
 // Distinct, already-validated pixel inputs for exercising the compositor.
 for(int i=0;i<3;i++){
  materials[i].packed=materials[i].packed.copy();
  materials[i].packed.fill(qRgb(30+i*70,50+i,200-i));
 }
 auto m=hsBuildHypbrMulti(materials,temp.path());
 CHECK(m.valid&&QFileInfo(m.atlas).isFile());
 QImage out(m.atlas);CHECK(out.size()==QSize(1542,1542));
 for(int i=0;i<3;i++){
  CHECK(out.copy(0,i*514,1542,514).convertToFormat(QImage::Format_RGB32)==materials[i].packed);
 }
 auto again=hsBuildHypbrMulti(materials,temp.path());CHECK(again.valid&&again.atlas==m.atlas);
 std::swap(materials[0],materials[1]);auto swapped=hsBuildHypbrMulti(materials,temp.path());
 CHECK(swapped.valid&&swapped.atlas!=m.atlas);
 materials[0].size=1024;CHECK(!hsBuildHypbrMulti(materials,temp.path()).valid);
 materials[0].size=2048;CHECK(!hsBuildHypbrMulti(materials,temp.path()).valid);
 materials[0]=material;materials[1].valid=false;CHECK(!hsBuildHypbrMulti(materials,temp.path()).valid);
 materials[1]=material;
 QFile corrupt(swapped.atlas);CHECK(corrupt.open(QIODevice::WriteOnly|QIODevice::Truncate));corrupt.write("bad");corrupt.close();
 materials={material,material,material};
 for(int i=0;i<3;i++){materials[i].packed=materials[i].packed.copy();materials[i].packed.fill(qRgb(30+i*70,50+i,200-i));}
 std::swap(materials[0],materials[1]);
 CHECK(!hsBuildHypbrMulti(materials,temp.path()).valid);
 CHECK(QFileInfo(swapped.atlas).size()==3);
 // Full 1024 compositor path and dimensions, without new shipping assets.
 for(int i=0;i<3;i++){
  materials[i]=material;materials[i].size=1024;materials[i].packed=QImage(3078,1026,QImage::Format_RGB32);
  materials[i].packed.fill(qRgb(10+i*80,30,200-i*50));
 }
 auto large=hsBuildHypbrMulti(materials,temp.path());
 CHECK(large.valid&&QImage(large.atlas).size()==QSize(3078,3078));
 puts("HYPBR_MULTI_UNIT_PASS=1 sizes=512,1024");
}
