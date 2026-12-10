#pragma once
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QList>
#include <cmath>
#include <stdexcept>

// The particle graph is intentionally a distinct document domain. It lowers
// one typed emitter -> forces -> lifetime -> renderer chain into the same
// native persistent effect shipped in the filter catalog. No arbitrary code
// or document strings are interpolated into executable shader source.
class ParticleRecipe {
    struct Param {
        QString key, type, label, stage;
        double minimum, maximum, step, initial;
        int offset, length;
    };
    QString effect;
    QList<Param> params;
    static QStringList stages() {
        return {"particle_emitter","particle_forces","particle_lifetime","particle_renderer"};
    }
    static QStringList labels() {return {"Emitter","Forces","Lifetime","Renderer"};}
    static QStringList streams() {return {"emitted_particles","moving_particles","aged_particles"};}
    static void require(bool yes,const char *message){if(!yes)throw std::runtime_error(message);}
    static bool finite(const QJsonValue &v){return v.isDouble()&&std::isfinite(v.toDouble());}
    static QJsonObject port(const QString &name,const QString &type){
        return {{"name",name},{"type",type},{"label","Particles"}};
    }
public:
    explicit ParticleRecipe(QString source):effect(std::move(source)) {
        // Parse the trusted template's numeric metadata, not a user's shader.
        // The single source of truth supplies bounds/defaults to both UI lanes.
        const QRegularExpression re(
            R"RE(^uniform (float|int) ([a-z_][a-z_0-9]*); // @label "([^"]+)" @min ([-+0-9.eE]+) @max ([-+0-9.eE]+) @step ([-+0-9.eE]+) @default ([-+0-9.eE]+) @group "([^"]+)"$)RE",
            QRegularExpression::MultilineOption);
        QSet<QString> keys;
        auto it=re.globalMatch(effect);
        while(it.hasNext()){
            auto m=it.next();
            QString group=m.captured(8);
            if(group=="Output")group="Renderer";
            int index=labels().indexOf(group);
            require(index>=0,"Unknown particle parameter stage");
            Param p{m.captured(2),m.captured(1),m.captured(3),stages().at(index),
                m.captured(4).toDouble(),m.captured(5).toDouble(),m.captured(6).toDouble(),
                m.captured(7).toDouble(),int(m.capturedStart(0)),int(m.capturedLength(0))};
            require(!keys.contains(p.key)&&std::isfinite(p.minimum)&&std::isfinite(p.maximum)&&
                std::isfinite(p.initial)&&p.minimum<=p.initial&&p.initial<=p.maximum&&p.step>0,
                "Invalid particle template metadata");
            keys.insert(p.key);params.append(p);
        }
        require(params.size()==52&&keys.contains("particle_count")&&keys.contains("effect_mix"),
            "Particle template parameter contract changed");
    }

    QJsonObject catalog()const{
        QJsonArray nodes;
        auto types=stages(), names=labels(), stream=streams();
        for(int i=0;i<types.size();i++){
            QJsonArray inputs,outputs,controls;
            if(i>0)inputs.append(port("stream",stream.at(i-1)));
            if(i<types.size()-1)outputs.append(port("stream",stream.at(i)));
            for(const auto &p:params)if(p.stage==types.at(i))controls.append(QJsonObject{
                {"name",p.key},{"label",p.label},{"type",p.type},{"min",p.minimum},
                {"max",p.maximum},{"step",p.step},{"default",p.initial}});
            nodes.append(QJsonObject{{"id",types.at(i)},{"name",names.at(i)},
                {"inputs",inputs},{"outputs",outputs},{"controls",controls}});
        }
        return {{"categories",QJsonArray{QJsonObject{{"name","Particle stages"},{"nodes",nodes}}}}};
    }
    QJsonObject starter()const{
        QJsonArray nodes,edges;
        auto types=stages();
        for(int i=0;i<types.size();i++){
            QJsonObject values;
            for(const auto&p:params)if(p.stage==types.at(i))values[p.key]=p.initial;
            nodes.append(QJsonObject{{"id","node_"+QString::number(i+1)},{"type",types.at(i)},
                {"position",QJsonObject{{"x",i*350.0},{"y",0}}},{"values",values}});
            if(i>0)edges.append(QJsonObject{
                {"from",QJsonObject{{"nodeId","node_"+QString::number(i)},{"port","stream"}}},
                {"to",QJsonObject{{"nodeId","node_"+QString::number(i+1)},{"port","stream"}}}});
        }
        return {{"domain","hypershader-particles"},{"version",1},{"name","Particle Fountain"},{"nodes",nodes},{"edges",edges}};
    }

    // A complete recipe is required for save, preview and build. No ignored
    // disconnected stages, cycles, duplicate stages or hidden extra controls.
    QHash<QString,double> validate(const QJsonObject &doc)const{
        require(doc["domain"]=="hypershader-particles"&&doc["version"]==1,"Not a v1 particle recipe");
        require(doc["name"].isString()&&doc["name"].toString().size()<=512,"Invalid particle recipe name");
        auto nodes=doc["nodes"].toArray(),edges=doc["edges"].toArray();
        require(nodes.size()==4&&edges.size()==3,"Connect one emitter, forces, lifetime and renderer");
        QHash<QString,QString> ids;
        QSet<QString> seen;
        QHash<QString,double> values;
        const QRegularExpression idFormat("^node_[1-9][0-9]{0,8}$");
        for(const auto &v:nodes){
            auto n=v.toObject();QString type=n["type"].toString(),id=n["id"].toString();
            require(stages().contains(type)&&!ids.contains(type)&&!seen.contains(id)&&idFormat.match(id).hasMatch(),
                "Duplicate or invalid particle stage");
            ids[type]=id;seen.insert(id);
            auto pos=n["position"].toObject();
            require(finite(pos["x"])&&finite(pos["y"])&&std::abs(pos["x"].toDouble())<=1e9&&std::abs(pos["y"].toDouble())<=1e9,
                "Invalid particle node position");
            require(n["values"].isObject(),"Invalid particle controls");
            auto edits=n["values"].toObject();
            for(auto e=edits.begin();e!=edits.end();++e){
                bool found=false;
                for(const auto&p:params)if(p.stage==type&&p.key==e.key()){
                    const double x=e.value().toDouble();
                    require(finite(e.value())&&x>=p.minimum&&x<=p.maximum&&
                        (p.type!="int"||std::floor(x)==x),"Particle control outside supported range");
                    found=true;break;
                }
                require(found,"Unknown particle control");
            }
            for(const auto&p:params)if(p.stage==type)
                values[p.key]=edits.contains(p.key)?edits[p.key].toDouble():p.initial;
        }
        const auto types=stages();QSet<int> links;
        for(const auto &v:edges){
            auto e=v.toObject(),a=e["from"].toObject(),b=e["to"].toObject();
            require(a["port"]=="stream"&&b["port"]=="stream","Invalid particle port");
            int link=-1;
            for(int i=0;i<types.size()-1;i++)if(a["nodeId"]==ids[types.at(i)]&&b["nodeId"]==ids[types.at(i+1)])link=i;
            require(link>=0&&!links.contains(link),"Particle graph must be an ordered connected chain");
            links.insert(link);
        }
        return values;
    }

    // Keep the native document authoritative; models can change numeric
    // values only, never topology, paths, node positions or shader text.
    QJsonObject patch(const QJsonObject &doc,const QJsonObject &edits)const{
        validate(doc);
        require(!edits.isEmpty()&&edits.size()<=params.size(),"Empty or oversized particle patch");
        for(auto it=edits.begin();it!=edits.end();++it){
            bool found=false;
            for(const auto &p:params)if(p.key==it.key()){
                found=true;const auto x=it.value().toDouble();
                require(finite(it.value())&&x>=p.minimum&&x<=p.maximum&&
                    (p.type!="int"||std::floor(x)==x),"Particle patch value outside supported range");
                break;
            }
            require(found,"Unknown particle patch control");
        }
        auto result=doc;auto nodes=result["nodes"].toArray();
        for(int i=0;i<nodes.size();++i){
            auto node=nodes[i].toObject(),values=node["values"].toObject();
            for(const auto &p:params)if(p.stage==node["type"].toString()&&edits.contains(p.key))
                values[p.key]=edits[p.key];
            node["values"]=values;nodes[i]=node;
        }
        result["nodes"]=nodes;validate(result);return result;
    }
    QString composePrompt(const QJsonObject &doc,const QString &description)const{
        auto values=validate(doc);
        require(!description.trimmed().isEmpty()&&description.toUtf8().size()<=4096,"Enter a particle description (up to 4096 bytes)");
        QJsonArray schema;
        for(const auto&p:params)schema.append(QJsonObject{
            {"key",p.key},{"label",p.label},{"type",p.type},{"min",p.minimum},{"max",p.maximum},{"current",values[p.key]}});
        auto prompt=QString("Compose a hypershader particle recipe patch. Return ONLY a JSON object mapping changed control keys to numeric values. "
            "Do not return markdown, shader code, node topology, file paths or unrelated fields. Omitted controls stay unchanged. "
            "Respect integer types and finite bounds. Coordinates are normalized UV; colors are 0-1. "
            "Emitter shapes: disk 0, point 1, ring 2, box 3, line 4. Collision: none 0, rectangle 1, floor 2. "
            "Audio emission: off 0, level 1, beat 2, bass 3. Audio and sprite inputs must already be configured by the user. "
            "Native capacity is 64 particles. Controls: ")+QString::fromUtf8(QJsonDocument(schema).toJson(QJsonDocument::Compact))+
            "\nDesired look: "+description;
        require(prompt.toUtf8().size()<=32768,"Particle prompt exceeds Soma peer limit");return prompt;
    }
    QString reviewPatch(const QJsonObject &doc,const QJsonObject &edits)const{
        const auto before=validate(doc),after=validate(patch(doc,edits));QStringList rows;
        for(const auto&p:params)if(edits.contains(p.key))
            rows.append(p.label+": "+QString::number(before[p.key],'g',8)+" → "+QString::number(after[p.key],'g',8));
        return rows.join("\n");
    }

    QString compile(const QJsonObject &doc)const{
        auto values=validate(doc);QString out=effect;
        // Authored recipes are immutable snapshots, like ordinary generated
        // shader graphs. Old param_* overrides must not replace graph edits.
        // The shipped preset retains all numeric live controls. Clear remains live.
        // Remove trusted declarations in reverse order, then replace only
        // whole identifier tokens with bounded parenthesized numeric literals.
        // No function-like macros or arbitrary user strings reach the parser.
        for(int i=params.size()-1;i>=0;--i){
            const auto&p=params.at(i);out.remove(p.offset,p.length);
        }
        QString receipt="// @hs_particle_recipe v1\n";
        for(const auto&p:params){
            const QString number=p.type=="int"?QString::number(int(values[p.key])):
                QString::number(values[p.key],'f',9);
            out.replace(QRegularExpression("\\b"+p.key+"\\b"),"("+number+")");
            receipt+="// @particle_value "+p.key+" "+number+"\n";
        }
        return receipt+out;
    }
};
