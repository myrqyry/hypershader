#pragma once
#include "shader_performance_model.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

// Scene-owned, versioned snapshots of bounded artist controls only. Keep
// the serialized value independent of runtime/compile revision identity.
inline constexpr const char *HSNamedLookKey="perf_named_looks";
inline constexpr int HSNamedLookLimit=64, HSNamedLookFieldLimit=256;
inline constexpr int HSNamedLookByteLimit=512*1024;

inline bool hsNamedLookRead(obs_data_t *settings,QJsonArray &out)
{
 const QByteArray raw=obs_data_get_string(settings,HSNamedLookKey);
 if(raw.isEmpty()){out={};return true;}
 if(raw.size()>HSNamedLookByteLimit)return false;
 QJsonParseError err{};
 const auto doc=QJsonDocument::fromJson(raw,&err);
 if(err.error!=QJsonParseError::NoError||!doc.isObject())return false;
 const auto root=doc.object();
 if(root.value("version").toInt(-1)!=1||!root.value("looks").isArray())return false;
 out=root.value("looks").toArray();
 if(out.size()>HSNamedLookLimit)return false;
 QSet<QString> identities;
 for(const auto entry:out){
  if(!entry.isObject())return false;
  const auto item=entry.toObject();
  const QString path=item.value("shader").toString(),name=item.value("name").toString();
  if(path.isEmpty()||path.size()>4096||name.isEmpty()||name.size()>80||name!=name.trimmed()||
     !item.value("values").isObject())return false;
  // Length prefix avoids ambiguous separator characters in names or paths.
  const QString key=QString::number(path.size())+":"+path+name.toCaseFolded();
  if(identities.contains(key))return false;
  identities.insert(key);
  const auto values=item.value("values").toObject();
  if(values.isEmpty()||values.size()>HSNamedLookFieldLimit)return false;
  for(auto i=values.begin();i!=values.end();++i)
   if(!i.key().startsWith("param_")||i.key().size()>256||!i.value().isDouble()||
      !std::isfinite(i.value().toDouble()))return false;
 }
 return true;
}
inline bool hsNamedLookWrite(obs_data_t *settings,const QJsonArray &items)
{
 const QByteArray raw=QJsonDocument(QJsonObject{{"version",1},{"looks",items}}).toJson(QJsonDocument::Compact);
 if(raw.size()>HSNamedLookByteLimit)return false;
 obs_data_set_string(settings,HSNamedLookKey,raw.constData());return true;
}
inline bool hsNamedLookMatches(const QJsonObject &item,const QString &path,const QString &name)
{
 return item.value("shader").toString()==path&&
        item.value("name").toString().compare(name,Qt::CaseInsensitive)==0;
}
inline QStringList hsNamedLookNames(obs_data_t *settings,const QString &path)
{
 QJsonArray items;QStringList names;
 if(!hsNamedLookRead(settings,items))return names;
 for(const auto entry:items){
  const auto item=entry.toObject();
  if(item.value("shader").toString()==path)names<<item.value("name").toString();
 }
 return names;
}
inline bool hsSaveNamedLook(obs_data_t *settings,const QString &path,const QString &input,const HSLook &look)
{
 const QString name=input.trimmed();
 QJsonArray items;
 if(path.isEmpty()||path.size()>4096||name.isEmpty()||name.size()>80||
    look.isEmpty()||look.size()>HSNamedLookFieldLimit||
    !hsNamedLookRead(settings,items)||items.size()>=HSNamedLookLimit)return false;
 for(const auto entry:items)if(hsNamedLookMatches(entry.toObject(),path,name))return false;
 QJsonObject values;
 for(auto i=look.begin();i!=look.end();++i){
  if(!i.key().startsWith("param_")||i.key().size()>256||!std::isfinite(i.value()))return false;
  values.insert(i.key(),i.value());
 }
 items.append(QJsonObject{{"shader",path},{"name",name},{"values",values}});
 return hsNamedLookWrite(settings,items);
}
inline HSLook hsNamedLook(obs_data_t *settings,const QString &path,const QString &name,
                          const QVector<HSPerformanceField> &fields)
{
 QJsonArray items;HSLook out;
 if(!hsNamedLookRead(settings,items))return out;
 for(const auto entry:items){
  const auto item=entry.toObject();
  if(!hsNamedLookMatches(item,path,name))continue;
  const auto values=item.value("values").toObject();
  for(const auto &f:fields){
   const auto v=values.value(f.key);
   if(v.isDouble()&&std::isfinite(v.toDouble()))out[f.key]=hsBound(f,v.toDouble());
  }
  break;
 }
 return out;
}
inline bool hsDeleteNamedLook(obs_data_t *settings,const QString &path,const QString &name)
{
 QJsonArray items;
 if(!hsNamedLookRead(settings,items))return false;
 for(int i=0;i<items.size();++i)if(hsNamedLookMatches(items[i].toObject(),path,name)){
  items.removeAt(i);return hsNamedLookWrite(settings,items);
 }
 return false;
}
