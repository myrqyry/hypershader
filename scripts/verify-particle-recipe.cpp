#include "../tools/native-graph/particle_recipe.hpp"
#include <QFile>
#include <iostream>
#include <functional>
#define CHECK(x) do{if(!(x)){std::cerr<<"recipe failure "<<__LINE__<<": "<<#x<<std::endl;return 1;}}while(0)
static bool rejects(const ParticleRecipe&r,const QJsonObject&doc){
 try{r.compile(doc);return false;}catch(const std::exception&){return true;}
}
int main(int argc,char**argv){
 CHECK(argc==2);QFile file(QString::fromLocal8Bit(argv[1]));CHECK(file.open(QIODevice::ReadOnly));
 auto code=QString::fromUtf8(file.readAll());ParticleRecipe r(code);
 auto doc=r.starter();auto defaults=r.validate(doc);
 CHECK(defaults.contains("emitter2_rate")&&defaults["emitter2_rate"]==0);
 CHECK(defaults.contains("emitter_shape")&&defaults.contains("collision_mode")&&defaults.contains("turbulence"));
 CHECK(defaults.contains("sprite_texture")&&defaults.contains("alpha_curve_mid")&&defaults.contains("audio_emit_gain"));
 // Old v1 documents with omitted optional controls remain valid.
 auto legacy=doc;auto oldNodes=doc["nodes"].toArray();
 for(int i=0;i<oldNodes.size();i++){auto n=oldNodes[i].toObject();n["values"]=QJsonObject{};oldNodes[i]=n;}
 legacy["nodes"]=oldNodes;CHECK(r.validate(legacy)==defaults);
 auto nodes=doc["nodes"].toArray();auto n=nodes[0].toObject();auto v=n["values"].toObject();
 v["emission_rate"]=77.0;v["emitter2_rate"]=45;v["emitter_shape"]=2;n["values"]=v;nodes[0]=n;doc["nodes"]=nodes;
 CHECK(r.compile(doc).contains("// @particle_value emission_rate 77.000000000"));
 CHECK(r.compile(doc).contains("hs_pass_particle_state_previous.Load"));
 CHECK(r.compile(doc).contains("// @particle_value emitter2_rate 45.000000000")&&r.compile(doc).contains("// @particle_value emitter_shape 2"));
 CHECK(r.compile(doc).contains("(77.000000000)+audioBirths()")&&!r.compile(doc).contains("uniform float emission_rate;"));
 CHECK(r.catalog()["categories"].toArray()[0].toObject()["nodes"].toArray().size()==4);
 auto bad=doc;bad["domain"]="shader";CHECK(rejects(r,bad));
 auto broken=doc;auto edges=doc["edges"].toArray();edges.removeLast();broken["edges"]=edges;CHECK(rejects(r,broken));
 auto duplicate=doc;auto dup=nodes;dup[1]=dup[0];duplicate["nodes"]=dup;CHECK(rejects(r,duplicate));
 auto illegal=doc;auto altered=n;auto wrong=v;wrong["emission_rate"]=121;altered["values"]=wrong;auto list=nodes;list[0]=altered;illegal["nodes"]=list;CHECK(rejects(r,illegal));
 wrong=v;wrong["particle_count"]=32.5;altered["values"]=wrong;list[0]=altered;illegal["nodes"]=list;CHECK(rejects(r,illegal));
 wrong=v;wrong["injected"]="bad shader";altered["values"]=wrong;list[0]=altered;illegal["nodes"]=list;CHECK(rejects(r,illegal));
 auto wrongLink=doc;auto links=doc["edges"].toArray();links[0]=links[1];wrongLink["edges"]=links;CHECK(rejects(r,wrongLink));
 std::cout<<"PARTICLE_RECIPE_PASS=1"<<std::endl;
}
