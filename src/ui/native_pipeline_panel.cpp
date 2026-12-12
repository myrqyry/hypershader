#include "native_pipeline_panel.hpp"
#include <QWidget>
#include <QShowEvent>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QLineEdit>
#include <QLabel>
#include <QSpinBox>
#include <QComboBox>
#include <QTreeWidget>
#include <QHeaderView>
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QGraphicsItem>
#include <QPainterPath>
#include <QTabWidget>
#include <QHash>
#include <QSplitter>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QFileDialog>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <memory>
#include <stdexcept>

namespace {
QJsonObject parseObject(const QByteArray &raw) {
    QJsonParseError error;
    auto d=QJsonDocument::fromJson(raw,&error);
    if(error.error!=QJsonParseError::NoError||!d.isObject())
        throw std::runtime_error("Expected a valid JSON object");
    return d.object();
}
QByteArray json(const QJsonObject &o) {return QJsonDocument(o).toJson(QJsonDocument::Compact);}
class PipelinePanel final : public QWidget {
    Q_OBJECT
    using Result=std::function<void(const QByteArray &)>;
    std::function<void(const QString &,const QString &)> generated;
    QPlainTextEdit *editor,*trace;
    QTreeWidget *tree;
    QGraphicsView *canvas;
    QGraphicsScene *diagram,*expressionScene;
    QGraphicsView *expressionView;
    QWidget *expressionPane;
    QLineEdit *expressionValue;
    QComboBox *expressionCopyFrom;
    QLabel *expressionInfo;
    QPushButton *expressionEdit,*expressionCopy,*expressionReset;
    QJsonObject expressionReport;
    QLabel *status,*pathLabel;
    QPushButton *compilerRetry=nullptr;
    QLineEdit *functionName,*arguments;
    QSpinBox *widthBox,*heightBox;
    QComboBox *precision;
    QWidget *controls;
    QString sourcePath;
    std::unique_ptr<QTemporaryDir> compiler;
    QProcess *process=nullptr;
    QTimer deadline;
    QByteArray output,errors;
    Result completion;
    bool transferAllowed=false;

    void clearExpression(){
        expressionReport={};expressionScene->clear();expressionValue->clear();expressionCopyFrom->clear();
        expressionInfo->setText("Enter a helper name above, then Load expression.");
        expressionEdit->setEnabled(false);expressionCopy->setEnabled(false);expressionReset->setEnabled(false);
    }
    void clearResults(){tree->clear();diagram->clear();trace->clear();clearExpression();}
    void prepareCompiler(){
        if(compiler)return;
        auto dir=std::make_unique<QTemporaryDir>();
        if(!dir->isValid())throw std::runtime_error("Cannot create private compiler directory");
        for(const auto *name:{"native_cli.cjs","engine/pass_authoring.cjs","engine/pass_modules.cjs",
                              "engine/pass_analysis.cjs","engine/pass_expression_graph.cjs","engine/pass_optimization.cjs","engine/pass_cache.cjs","engine/pass_differentiation.cjs","engine/pass_derivative_emission.cjs","engine/pass_diagnostics.cjs","engine/pass_migration.cjs"}){
            QFile resource(QString(":/hypershader/native-graph/")+name);
            if(!resource.open(QIODevice::ReadOnly))throw std::runtime_error("Bundled pipeline compiler resource missing");
            const auto dest=dir->filePath(name);
            if(!QDir().mkpath(QFileInfo(dest).absolutePath()))throw std::runtime_error("Cannot create compiler directory");
            QSaveFile file(dest);const auto data=resource.readAll();
            if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())
                throw std::runtime_error("Cannot stage bundled compiler");
        }
        compiler=std::move(dir);
    }
    void finish(const QString &error){
        if(!process)return;
        deadline.stop();auto *p=process;process=nullptr;p->disconnect(this);
        if(p->state()!=QProcess::NotRunning)p->kill();
        p->deleteLater();
        controls->setEnabled(true);expressionPane->setEnabled(true);editor->setReadOnly(false);
        auto done=std::move(completion);
        if(!error.isEmpty()){status->setText(error);return;}
        try{done(output);}
        catch(const std::exception&e){status->setText("Compiler: "+QString::fromUtf8(e.what()));}
    }
    bool checkCompiler() {
        const bool available=!QStandardPaths::findExecutable("node").isEmpty();
        compilerRetry->setVisible(!available);
        expressionPane->setEnabled(available);
        if(!available)status->setText("Pipeline compilation requires Node.js 20+ on the OBS PATH. Install Node.js, restart OBS if PATH changed, then click Retry. Your document is preserved.");
        return available;
    }
    void run(const QString &op,const QByteArray &input,Result done,const QString &cacheRoot={}){
        if(process)return;
        if(input.size()>2000000){status->setText("Compiler: document exceeds size limit");return;}
        if(!checkCompiler())return;
        try{prepareCompiler();}
        catch(const std::exception&e){status->setText("Compiler: "+QString::fromUtf8(e.what()));return;}
        const auto node=QStandardPaths::findExecutable("node");
        if(node.isEmpty()){checkCompiler();return;}
        QStringList args{compiler->filePath("native_cli.cjs"),op};
        if(!sourcePath.isEmpty()&&op!="pipeline-decompile")args<< "--root"<<QFileInfo(sourcePath).absolutePath();
        if(!cacheRoot.isEmpty())args<<"--cache"<<cacheRoot;
        auto *p=new QProcess(this);process=p;output.clear();errors.clear();completion=std::move(done);
        auto env=QProcessEnvironment::systemEnvironment();env.remove("NODE_OPTIONS");env.remove("NODE_PATH");p->setProcessEnvironment(env);
        controls->setEnabled(false);expressionPane->setEnabled(false);editor->setReadOnly(true);status->setText("Compiler: "+op+"…");
        connect(p,&QProcess::started,this,[p,input]{p->write(input);p->closeWriteChannel();});
        connect(p,&QProcess::readyReadStandardOutput,this,[this,p]{
            if(process!=p)return;output+=p->readAllStandardOutput();if(output.size()>2000000)finish("Compiler: output exceeds limit");
        });
        connect(p,&QProcess::readyReadStandardError,this,[this,p]{
            if(process!=p)return;errors+=p->readAllStandardError();if(errors.size()>16000)finish("Compiler: diagnostics exceed limit");
        });
        connect(p,&QProcess::errorOccurred,this,[this,p](QProcess::ProcessError){if(process==p)finish("Compiler: "+p->errorString());});
        connect(p,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,p](int code,QProcess::ExitStatus exit){
            if(process!=p)return;output+=p->readAllStandardOutput();errors+=p->readAllStandardError();
            if(output.size()>2000000||errors.size()>16000){finish("Compiler: output exceeds limit");return;}
            if(code||exit!=QProcess::NormalExit)finish("Compiler: "+QString::fromUtf8(errors).left(1600));
            else finish({});
        });
        deadline.start(6000);p->start(node,args);
    }
    QJsonObject source()const{return parseObject(editor->toPlainText().toUtf8());}
    template<class F> void action(F f){try{f();}catch(const std::exception&e){status->setText("Compiler: "+QString::fromUtf8(e.what()));}}
    void setPath(const QString&p){sourcePath=p;pathLabel->setText(p.isEmpty()?"Unsaved pipeline · no import root":p);pathLabel->setToolTip(p);}
    void drawDiagram(const QJsonObject &graph){
        diagram->clear();
        const auto nodes=graph["nodes"].toArray(),edges=graph["edges"].toArray();
        const auto pal=palette();
        const QColor currentColor=pal.color(QPalette::Highlight),previousColor=pal.color(QPalette::Link);
        const QColor nodeColor=pal.color(QPalette::AlternateBase),textColor=pal.color(QPalette::Text);
        QHash<QString,QRectF> boxes;
        for(int i=0;i<nodes.size();++i){
            const auto n=nodes.at(i).toObject();const auto id=n["id"].toString();
            QRectF rect(200,20+i*92,210,60);boxes.insert(id,rect);
            auto *item=diagram->addRect(rect,QPen(pal.color(QPalette::Mid),1.5),QBrush(nodeColor));
            item->setData(0,"node");item->setData(1,id);item->setFlag(QGraphicsItem::ItemIsSelectable);
            item->setZValue(1);
            auto *label=new QGraphicsSimpleTextItem(id,item);label->setBrush(textColor);label->setPos(rect.x()+12,rect.y()+8);
            QString details=n["kind"]=="draw"?"Final output":n["format"].toString()+" · "+(n["bake"].toBool()?"baked":"live");
            auto *detail=new QGraphicsSimpleTextItem(details,item);detail->setBrush(pal.color(QPalette::Text));detail->setPos(rect.x()+12,rect.y()+31);
        }
        int left=0,right=0;
        for(const auto v:edges){
            const auto e=v.toObject();const auto from=e["from"].toString(),to=e["to"].toString();
            if(!boxes.contains(from)||!boxes.contains(to))continue;
            const bool prev=e["frame"]=="previous";
            const auto a=boxes.value(from),b=boxes.value(to);
            const double ax=prev?a.right():a.left(),bx=prev?b.right():b.left();
            const double ay=a.center().y()+(from==to?15:0),by=b.center().y()-(from==to?15:0);
            const int lane=prev?right++:left++;
            const double x=prev?ax+24+14*lane:ax-24-14*lane;
            const QPen pen(prev?previousColor:currentColor,1.6,prev?Qt::DashLine:Qt::SolidLine);
            QPainterPath path;path.moveTo(ax,ay);path.lineTo(x,ay);path.lineTo(x,by);path.lineTo(bx,by);
            // An arrowhead terminates at the consumer, including feedback.
            const double sign=prev?1:-1;
            path.moveTo(bx+sign*7,by-4);path.lineTo(bx,by);path.lineTo(bx+sign*7,by+4);
            auto *edge=diagram->addPath(path,pen);
            edge->setData(0,"edge");edge->setData(1,prev?"previous":"current");
            edge->setToolTip(from+" → "+to+" ("+e["frame"].toString()+")");
        }
        diagram->setSceneRect(diagram->itemsBoundingRect().adjusted(-15,-15,15,15));
        canvas->centerOn(diagram->sceneRect().center());
    }
    QString selectedExpressionNode() const {
        const auto selected=expressionScene->selectedItems();
        return selected.isEmpty()?QString():selected.front()->data(1).toString();
    }
    void updateExpressionSelection(){
        const auto id=selectedExpressionNode();
        expressionCopyFrom->clear();expressionValue->clear();
        expressionEdit->setEnabled(false);expressionCopy->setEnabled(false);
        if(id.isEmpty())return;
        const auto nodes=expressionReport["nodes"].toArray();
        QJsonObject chosen;
        for(const auto v:nodes){const auto n=v.toObject();if(n["id"].toString()==id){chosen=n;break;}}
        if(chosen.isEmpty())return;
        expressionValue->setText(chosen["text"].toString());
        expressionEdit->setEnabled(chosen["editable"].toBool());
        for(const auto v:nodes){
            const auto n=v.toObject();const auto other=n["id"].toString();
            if(other==id||id.startsWith(other+".")||n["type"]!=chosen["type"])continue;
            expressionCopyFrom->addItem(n["text"].toString()+" · "+other,other);
        }
        expressionCopy->setEnabled(expressionCopyFrom->count()>0);
    }
    void showExpression(const QJsonObject &report){
        clearExpression();expressionReport=report;
        const auto nodes=report["nodes"].toArray(),edges=report["edges"].toArray();
        const auto pal=palette();
        QHash<QString,QRectF> boxes;
        QHash<int,int> rows;int maxDepth=0;
        for(const auto v:nodes)maxDepth=qMax(maxDepth,int(v.toObject()["id"].toString().count('.')));
        for(const auto v:nodes){
            const auto n=v.toObject();const auto id=n["id"].toString();
            const int depth=id.count('.');
            QRectF rect(20+(maxDepth-depth)*190,20+rows[depth]++*75,160,52);
            boxes.insert(id,rect);
            auto *item=expressionScene->addRect(rect,QPen(pal.color(QPalette::Mid),1.5),QBrush(pal.color(QPalette::AlternateBase)));
            item->setData(0,"expression-node");item->setData(1,id);item->setFlag(QGraphicsItem::ItemIsSelectable);item->setZValue(1);
            auto *label=new QGraphicsSimpleTextItem(n["text"].toString(),item);
            label->setBrush(pal.color(QPalette::Text));label->setPos(rect.x()+10,rect.y()+5);
            auto *detail=new QGraphicsSimpleTextItem(n["kind"].toString()+" · "+n["type"].toString(),item);
            detail->setBrush(pal.color(QPalette::Text));detail->setPos(rect.x()+10,rect.y()+28);
            item->setToolTip(id+" · "+n["type"].toString()+" · column "+QString::number(n["column"].toInt()));
        }
        for(const auto v:edges){
            const auto e=v.toObject();const auto from=e["from"].toString(),to=e["to"].toString();
            if(!boxes.contains(from)||!boxes.contains(to))continue;
            const auto a=boxes.value(from),b=boxes.value(to);
            const QPointF p(a.right(),a.center().y()),q(b.left(),b.top()+12+e["input"].toInt()*13);
            QPainterPath path;path.moveTo(p);const double mid=(p.x()+q.x())*.5;
            path.cubicTo(mid,p.y(),mid,q.y(),q.x(),q.y());
            auto *edge=expressionScene->addPath(path,QPen(pal.color(QPalette::Highlight),1.6));
            edge->setData(0,"expression-edge");edge->setToolTip(from+" → "+to+" input "+QString::number(e["input"].toInt()));
        }
        expressionScene->setSceneRect(expressionScene->itemsBoundingRect().adjusted(-10,-10,10,10));
        expressionView->centerOn(expressionScene->sceneRect().center());
        expressionInfo->setText(report["function"].toString()+" · "+report["returnType"].toString()+" · "+report["sourceFile"].toString());
        expressionReset->setEnabled(true);
        trace->setPlainText(report["expression"].toString());
    }
    void submitExpressionEdit(const QJsonObject &edit){
        if(expressionReport.isEmpty())throw std::runtime_error("Load an expression graph first");
        const auto req=QJsonObject{{"source",source()},{"function",expressionReport["function"]},{"revision",expressionReport["revision"]},{"edit",edit}};
        run("pipeline-expression-edit",json(req),[this,edit](const QByteArray&b){
            auto result=parseObject(b);
            const auto draft=result.take("source").toObject();
            if(draft.isEmpty())throw std::runtime_error("Missing edited pipeline");
            // The source draft owns all changes. Do not write imported files.
            editor->setPlainText(QString::fromUtf8(QJsonDocument(draft).toJson(QJsonDocument::Indented)));
            showExpression(result);
            status->setText(edit["reset"].toBool()?"Expression reset · source library unchanged":"Expression edited · draft only, validate before use");
        });
    }
    void showReport(const QByteArray &raw){
        const auto report=parseObject(raw),graph=report["graph"].toObject();
        tree->clear();
        const auto edges=graph["edges"].toArray();
        const auto resources=report["resources"].toArray();
        for(const auto node:graph["nodes"].toArray()){
            const auto n=node.toObject();const auto id=n["id"].toString();
            QStringList reads;
            for(const auto edge:edges){const auto e=edge.toObject();if(e["to"].toString()==id)reads<<e["from"].toString()+" ("+e["frame"].toString()+")";}
            QString extent,format,cache;
            for(const auto resource:resources){const auto r=resource.toObject();if(r["id"].toString()==id){
                extent=QString("%1 × %2").arg(r["width"].toInt()).arg(r["height"].toInt());format=r["format"].toString();
                cache=r["bake"].toBool()?"Baked":"Live";
            }}
            auto *item=new QTreeWidgetItem(tree,{id,extent,format,cache,reads.join(", ")});
            item->setToolTip(4,reads.join("\n"));
        }
        drawDiagram(graph);
        trace->setPlainText(QString::fromUtf8(QJsonDocument(report).toJson(QJsonDocument::Indented)));
        const double mib=report["logicalBytes"].toDouble()/1048576.0;
        const auto opt=report["optimization"].toObject();
        const auto detail=opt.isEmpty()?QString():QString(" · %1 exact constant folds").arg(opt["folds"].toInt());
        status->setText(QString("Inspected · %1 MiB logical payload · %2 · %3 potential math risks")
            .arg(mib,0,'f',2).arg(report["withinBudget"].toBool()?"within budget":"over budget").arg(report["warnings"].toArray().size())+detail);
    }
public:
    Q_INVOKABLE bool loadConfirmedPipelineFile(const QString &path){
        if(process||path.isEmpty())return false;
        QFile f(path);if(!f.open(QIODevice::ReadOnly)||f.size()>2000000){status->setText("Compiler: cannot read pipeline");return false;}
        const auto raw=f.readAll();
        try{auto doc=parseObject(raw);if(doc["kind"]!="pipeline")throw std::runtime_error("Not a pipeline document");}
        catch(const std::exception&e){status->setText("Compiler: "+QString::fromUtf8(e.what()));return false;}
        editor->setPlainText(QString::fromUtf8(raw));setPath(QFileInfo(path).absoluteFilePath());status->setText("Pipeline loaded · inspect or build");return true;
    }
    PipelinePanel(QWidget *parent,std::function<void(const QString &,const QString &)> callback):QWidget(parent),generated(std::move(callback)){
        setObjectName("hsPipelinePanel");
        auto *layout=new QVBoxLayout(this);layout->setContentsMargins(4,4,4,4);layout->setSpacing(4);
        controls=new QWidget(this);auto *controlLayout=new QVBoxLayout(controls);controlLayout->setContentsMargins(0,0,0,0);
        auto *buttons=new QHBoxLayout;controlLayout->addLayout(buttons);
        auto button=[&](const QString &label,const char*id,QHBoxLayout *row){auto*b=new QPushButton(label,controls);b->setObjectName(id);row->addWidget(b);return b;};
        auto *open=button("Open","hsPipelineOpen",buttons),*save=button("Save","hsPipelineSave",buttons);
        // Keep authoring controls readable at OBS sidebar widths.
        auto *buildRow=new QHBoxLayout;controlLayout->addLayout(buildRow);
        auto *convert=button("Convert .effect","hsPipelineConvert",buildRow);
        auto *build=button("Build + validate","hsPipelineBuild",buildRow);
        auto *cache=new QCheckBox("Reuse generated code (local cache)",controls);cache->setObjectName("hsPipelineCache");
        cache->setToolTip("Cache generated effect text only. Native OBS validation still runs every time.");
        controlLayout->addWidget(cache);

        auto *options=new QHBoxLayout;controlLayout->addLayout(options);
        widthBox=new QSpinBox(controls);heightBox=new QSpinBox(controls);
        for(auto *b:{widthBox,heightBox}){b->setRange(1,16384);options->addWidget(b);}
        widthBox->setValue(1920);heightBox->setValue(1080);
        widthBox->setToolTip("Inspection output width");heightBox->setToolTip("Inspection output height");
        precision=new QComboBox(controls);precision->addItem("RGBA8",4);precision->addItem("RGBA16F",8);options->addWidget(precision);
        auto *inspect=button("Inspect","hsPipelineInspect",options);
        auto *variantRow=new QHBoxLayout;controlLayout->addLayout(variantRow);
        auto *divisor=new QComboBox(controls);divisor->setObjectName("hsPipelineDivisor");
        for(int d:{1,2,4,8})divisor->addItem(QString("1/%1").arg(d),d);
        divisor->setCurrentIndex(2);
        auto *variantLabel=new QLabel("Selected live pass",controls);variantRow->addWidget(variantLabel);
        variantRow->addWidget(divisor);
        auto *variant=button("Create variant","hsPipelineVariant",variantRow);
        variant->setToolTip("Change only the selected live pass divisor in the editable draft; inspect again before building.");

        auto *evalRow=new QHBoxLayout;controlLayout->addLayout(evalRow);
        functionName=new QLineEdit(controls);functionName->setObjectName("hsPipelineFunction");functionName->setPlaceholderText("lib_function");functionName->setMaxLength(64);
        arguments=new QLineEdit(controls);arguments->setObjectName("hsPipelineArguments");arguments->setPlaceholderText("JSON arguments: [0.5]");arguments->setMaxLength(8192);
        evalRow->addWidget(functionName);evalRow->addWidget(arguments);
        auto *evaluate=button("Evaluate","hsPipelineEvaluate",evalRow);
        auto *gradientRow=new QHBoxLayout;controlLayout->addLayout(gradientRow);
        auto *parameter=new QLineEdit(controls);parameter->setObjectName("hsPipelineParameter");
        parameter->setPlaceholderText("Differentiate by parameter");parameter->setMaxLength(24);gradientRow->addWidget(parameter);
        auto *differentiate=button("Differentiate","hsPipelineDifferentiate",gradientRow);
        differentiate->setToolTip("Compute the Jacobian of the chosen helper with respect to a named float parameter, using the arguments above.");

        layout->addWidget(controls);
        pathLabel=new QLabel(this);pathLabel->setWordWrap(true);layout->addWidget(pathLabel);setPath({});
        auto *split=new QSplitter(Qt::Vertical,this);
        editor=new QPlainTextEdit(split);editor->setObjectName("hsPipelineSource");editor->setPlaceholderText("Version 1 pipeline JSON");editor->setLineWrapMode(QPlainTextEdit::NoWrap);
        tree=new QTreeWidget(split);tree->setObjectName("hsPipelineGraph");tree->setHeaderLabels({"Pass","Size","Format","Policy","Reads"});tree->setRootIsDecorated(false);tree->header()->setStretchLastSection(true);
        trace=new QPlainTextEdit(split);trace->setObjectName("hsPipelineTrace");trace->setReadOnly(true);trace->setPlaceholderText("Typed IR, dependency graph, numerical trace and diagnostics");trace->setLineWrapMode(QPlainTextEdit::NoWrap);
        auto *resourceTabs=new QTabWidget(split);
        resourceTabs->addTab(tree,"Passes");
        canvas=new QGraphicsView(resourceTabs);canvas->setObjectName("hsPipelineCanvas");
        diagram=new QGraphicsScene(canvas);canvas->setScene(diagram);
        canvas->setRenderHint(QPainter::Antialiasing);canvas->setDragMode(QGraphicsView::ScrollHandDrag);
        canvas->setToolTip("Solid edges: current frame. Dashed edges: previous frame. Select a pass to create a quality variant.");
        resourceTabs->addTab(canvas,"Connections");
        expressionPane=new QWidget(resourceTabs);
        auto *expressionLayout=new QVBoxLayout(expressionPane);expressionLayout->setContentsMargins(2,2,2,2);
        auto *exprTop=new QHBoxLayout;expressionLayout->addLayout(exprTop);
        auto *loadExpression=new QPushButton("Load expression",expressionPane);loadExpression->setObjectName("hsExpressionLoad");exprTop->addWidget(loadExpression);
        expressionReset=new QPushButton("Reset override",expressionPane);expressionReset->setObjectName("hsExpressionReset");exprTop->addWidget(expressionReset);
        expressionInfo=new QLabel(expressionPane);expressionInfo->setWordWrap(true);expressionLayout->addWidget(expressionInfo);
        expressionView=new QGraphicsView(expressionPane);expressionView->setObjectName("hsExpressionCanvas");
        expressionScene=new QGraphicsScene(expressionView);expressionView->setScene(expressionScene);
        expressionView->setRenderHint(QPainter::Antialiasing);expressionView->setDragMode(QGraphicsView::ScrollHandDrag);
        expressionLayout->addWidget(expressionView,1);
        auto *editRow=new QHBoxLayout;expressionLayout->addLayout(editRow);
        expressionValue=new QLineEdit(expressionPane);expressionValue->setObjectName("hsExpressionValue");expressionValue->setMaxLength(64);
        expressionValue->setPlaceholderText("Selected node token");editRow->addWidget(expressionValue);
        expressionEdit=new QPushButton("Change node",expressionPane);expressionEdit->setObjectName("hsExpressionEdit");editRow->addWidget(expressionEdit);
        auto *copyRow=new QHBoxLayout;expressionLayout->addLayout(copyRow);
        expressionCopyFrom=new QComboBox(expressionPane);expressionCopyFrom->setObjectName("hsExpressionCopyFrom");copyRow->addWidget(expressionCopyFrom,1);
        expressionCopy=new QPushButton("Copy into node",expressionPane);expressionCopy->setObjectName("hsExpressionCopy");copyRow->addWidget(expressionCopy);
        expressionCopy->setToolTip("Replace the selected subtree with a copy of a compatible node. No shared mutation or cycles.");
        resourceTabs->addTab(expressionPane,"Expressions");
        clearExpression();
        connect(expressionScene,&QGraphicsScene::selectionChanged,this,[this]{updateExpressionSelection();});
        connect(functionName,&QLineEdit::textChanged,this,[this]{clearExpression();});
        connect(loadExpression,&QPushButton::clicked,this,[this]{action([&]{
            clearExpression();
            run("pipeline-expression-graph",json({{"source",source()},{"function",functionName->text()}}),[this](const QByteArray &b){
                showExpression(parseObject(b));status->setText("Expression graph · select a node");
            });
        });});
        connect(expressionEdit,&QPushButton::clicked,this,[this]{action([&]{
            submitExpressionEdit({{"node",selectedExpressionNode()},{"value",expressionValue->text()}});
        });});
        connect(expressionCopy,&QPushButton::clicked,this,[this]{action([&]{
            submitExpressionEdit({{"node",selectedExpressionNode()},{"copyFrom",expressionCopyFrom->currentData().toString()}});
        });});
        connect(expressionReset,&QPushButton::clicked,this,[this]{action([&]{submitExpressionEdit({{"reset",true}});});});

        connect(diagram,&QGraphicsScene::selectionChanged,this,[this]{
            const auto selected=diagram->selectedItems();if(selected.isEmpty())return;
            const auto id=selected.front()->data(1).toString();
            for(int i=0;i<tree->topLevelItemCount();++i){auto *item=tree->topLevelItem(i);if(item->text(0)==id){tree->setCurrentItem(item);break;}}
        });
        split->addWidget(editor);split->addWidget(resourceTabs);split->addWidget(trace);split->setStretchFactor(0,3);split->setStretchFactor(1,1);split->setStretchFactor(2,2);layout->addWidget(split,1);
        status=new QLabel("Edit a pipeline or open an existing document",this);status->setObjectName("hsPipelineStatus");status->setWordWrap(true);layout->addWidget(status);
        compilerRetry=new QPushButton("Retry compiler",this);compilerRetry->setObjectName("hsPipelineRetry");
        layout->addWidget(compilerRetry);compilerRetry->hide();
        connect(compilerRetry,&QPushButton::clicked,this,[this]{if(checkCompiler())status->setText("Compiler found · inspect or build");});

        editor->setPlainText(QStringLiteral(R"({
  "version": 1, "kind": "pipeline",
  "passes": [
    {"id":"field","size":{"divisor":2},"format":"rgba16f","bake":false,"reads":[],
     "body":"return image.Sample(textureSampler,v.uv);"}
  ],
  "draw": {"reads":[{"pass":"field","frame":"current"}],
           "body":"return hs_pass_field.Sample(textureSampler,v.uv);"}
})"));
        connect(editor,&QPlainTextEdit::textChanged,this,[this]{clearResults();status->setText("Source changed · inspect or build");});
        connect(open,&QPushButton::clicked,this,[this]{
            auto p=QFileDialog::getOpenFileName(this,"Open pipeline",{},"Pipeline JSON (*.json)");
            if(!p.isEmpty()&&QMessageBox::question(this,"Replace source","Replace the current pipeline? Save edits first.")==QMessageBox::Yes)loadConfirmedPipelineFile(p);
        });
        connect(save,&QPushButton::clicked,this,[this]{action([&]{
            auto doc=source();auto p=sourcePath;
            if(p.isEmpty())p=QFileDialog::getSaveFileName(this,"Save pipeline",{},"Pipeline JSON (*.json)");
            if(p.isEmpty())return;
            QSaveFile f(p);auto b=editor->toPlainText().toUtf8();if(!f.open(QIODevice::WriteOnly)||f.write(b)!=b.size()||!f.commit())throw std::runtime_error("Cannot save pipeline");
            setPath(QFileInfo(p).absoluteFilePath());status->setText("Pipeline saved");
        });});
        connect(convert,&QPushButton::clicked,this,[this]{action([&]{
            auto p=QFileDialog::getOpenFileName(this,"Convert supported native effect",{},"OBS effect (*.effect)");
            if(p.isEmpty()||QMessageBox::question(this,"Replace source","Convert into a new unsaved pipeline? Existing effect will not change.")!=QMessageBox::Yes)return;
            QFile f(p);if(!f.open(QIODevice::ReadOnly)||f.size()>2000000)throw std::runtime_error("Cannot read effect");
            run("pipeline-decompile",f.readAll(),[this](const QByteArray &b){editor->setPlainText(QString::fromUtf8(b));setPath({});status->setText("Converted · validate before use");});
        });});
        connect(inspect,&QPushButton::clicked,this,[this]{action([&]{
            clearResults();
            run("pipeline-inspect",json({{"source",source()},{"width",widthBox->value()},{"height",heightBox->value()},{"sourceBytesPerPixel",precision->currentData().toInt()}}),[this](const QByteArray &b){showReport(b);});
        });});
        connect(variant,&QPushButton::clicked,this,[this,divisor]{action([&]{
            auto *selected=tree->currentItem();
            if(!selected)throw std::runtime_error("Inspect first and select a live pass");
            const auto id=selected->text(0);
            const QJsonObject overrides{{id,QJsonObject{{"size",QJsonObject{{"divisor",divisor->currentData().toInt()}}}}}};
            run("pipeline-variant",json({{"source",source()},{"overrides",overrides}}),[this](const QByteArray &b){
                const auto doc=parseObject(b);
                // Qt's own formatting keeps source readable and valid.
                editor->setPlainText(QString::fromUtf8(QJsonDocument(doc).toJson(QJsonDocument::Indented)));
                status->setText("Variant created · inspect new memory budget before building");
            });
        });});
        connect(evaluate,&QPushButton::clicked,this,[this]{action([&]{
            const auto a=QJsonDocument::fromJson(arguments->text().toUtf8());if(!a.isArray())throw std::runtime_error("Arguments must be a JSON array");
            run("pipeline-evaluate",json({{"source",source()},{"function",functionName->text()},{"args",a.array()}}),[this](const QByteArray &b){
                const auto r=parseObject(b);trace->setPlainText(QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Indented)));
                status->setText(r["finite"].toBool()?"Evaluated · finite CPU result":"Evaluated · nonfinite operation detected");
            });
        });});
        connect(differentiate,&QPushButton::clicked,this,[this,parameter]{action([&]{
            trace->clear();
            const auto a=QJsonDocument::fromJson(arguments->text().toUtf8());if(!a.isArray())throw std::runtime_error("Arguments must be a JSON array");
            run("pipeline-differentiate",json({{"source",source()},{"function",functionName->text()},{"args",a.array()},{"parameter",parameter->text()}}),[this](const QByteArray &b){
                const auto r=parseObject(b);trace->setPlainText(QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Indented)));
                status->setText("Differentiated · CPU analytic Jacobian");
            });
        });});
        connect(build,&QPushButton::clicked,this,[this,cache]{
            transferAllowed=true;
            const auto deliver=[this](const QString &code,const QString &detail){
                status->setText("Generated"+detail+" · review native validation in Builder");
                if(transferAllowed&&isVisible())generated(code,sourcePath.isEmpty()?"Pipeline":QFileInfo(sourcePath).completeBaseName());
            };
            QString cacheRoot;
            if(cache->isChecked()){
                const auto base=QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
                if(!base.isEmpty()&&QDir().mkpath(base)){
                    QDir dir(base);
                    const auto path=dir.filePath("hypershader-pipeline");
                    // Set permissions only on a newly created dedicated directory.
                    if(dir.mkdir("hypershader-pipeline")){
                        if(QFile::setPermissions(path,QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner))
                            cacheRoot=path;
                    }else if(QFileInfo(path).isDir()&&!QFileInfo(path).isSymLink())cacheRoot=path;
                }
            }
            if(cacheRoot.isEmpty()){
                const auto detail=cache->isChecked()?QString(" · cache bypass"):QString();
                run("pipeline-compile",editor->toPlainText().toUtf8(),[deliver,detail](const QByteArray &b){deliver(QString::fromUtf8(b),detail);});
            }else{
                run("pipeline-bundle",editor->toPlainText().toUtf8(),[deliver](const QByteArray &b){
                    const auto bundle=parseObject(b),receipt=bundle["cache"].toObject();
                    const auto code=bundle["effect"].toString();
                    if(code.isEmpty())throw std::runtime_error("Generated bundle is missing effect text");
                    deliver(code," · cache "+receipt["status"].toString());
                },cacheRoot);
            }
        });
        deadline.setSingleShot(true);connect(&deadline,&QTimer::timeout,this,[this]{finish("Compiler: timed out");});
    }
    ~PipelinePanel()override{deadline.stop();if(process){process->disconnect(this);process->kill();process->waitForFinished(1000);}}
    void showEvent(QShowEvent *e)override{QWidget::showEvent(e);if(!process)checkCompiler();}
    void hideEvent(QHideEvent *e)override{transferAllowed=false;QWidget::hideEvent(e);}
};
}
QWidget *createNativePipelinePanel(QWidget *parent,std::function<void(const QString &,const QString &)> generated){
    return new PipelinePanel(parent,std::move(generated));
}
#include "native_pipeline_panel.moc"
