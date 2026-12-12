#include "native_graph_panel.hpp"
#include "native_graph_preview.hpp"
#include "../../tools/native-graph/graph_canvas.hpp"
#include <QPushButton>
#include <QTimer>
#include <QProcessEnvironment>
#include <QShowEvent>
#include <QVBoxLayout>
#include <QToolButton>
#include <QMenu>
#include <functional>

namespace {
class GraphPanel final : public QWidget {
    Q_OBJECT
    std::function<void(const QString &, const QString &)> generated;
    std::shared_ptr<NodeDelegateModelRegistry> catalog;
    std::unique_ptr<Graph> graph;
    std::unique_ptr<DataFlowGraphicsScene> sceneModel;
    CrystalView *view = nullptr;
    CrystalPainter *painter = nullptr;
    QVBoxLayout *layout;
    QWidget *toolbar;
    QLabel *status;
    QLineEdit *title;
    QPushButton *retry = nullptr;
    QProcess *process = nullptr;
    QTimer deadline;
    QByteArray output, errors;
    bool loaded = false;
    NativeGraphPreview *preview = nullptr;
    quint64 previewEpoch = 0;
    using Result = std::function<void(const QByteArray &)>;
    Result completion;

    void finish(const QString &error) {
        if (!process) return;
        deadline.stop();
        auto *p = process;
        process = nullptr;
        p->disconnect(this);
        if (p->state() != QProcess::NotRunning) p->kill();
        p->deleteLater();
        auto done = std::move(completion);
        toolbar->setEnabled(bool(graph));
        title->setEnabled(bool(graph));
        if (view) view->setEnabled(true);
        if (!error.isEmpty()) { status->setText(error); retry->setVisible(!loaded); return; }
        try { done(output); }
        catch (const std::exception &e) { status->setText(QString::fromUtf8(e.what())); }
        retry->setVisible(!loaded);
    }

    void run(const QString &op, QByteArray raw, Result done) {
        if (process) return;
        if (raw.size() > 2000000) { status->setText("Graph document exceeds size limit"); return; }
        // Only trusted, compiled-in repository sources are executable. Graph
        // data is JSON, not interpolated into source or a shell command.
        QJsonArray sources;
        for (const auto *name : {"engine/graph.js","nodes/colormap-kernels.js","engine/codegen.js",
                                 "nodes/catalog.js","nodes/catalog_extended.js","native_bridge.js"}) {
            QFile f(QString(":/hypershader/native-graph/") + name);
            if (!f.open(QIODevice::ReadOnly)) { status->setText("Bundled compiler resource missing"); retry->setVisible(!loaded); return; }
            sources.append(QString::fromUtf8(f.readAll()));
        }
        auto node = QStandardPaths::findExecutable("node");
        if (node.isEmpty()) { status->setText("Graph requires Node.js 20+ on the OBS PATH. Install Node.js, restart OBS if PATH changed, then click Retry."); retry->show(); return; }
        const QByteArray request = bytes({{"sources",sources},{"op",op},{"raw",QString::fromUtf8(raw)}});
        auto *p = new QProcess(this);
        retry->hide();
        process = p; completion = std::move(done); output.clear(); errors.clear();
        auto env=QProcessEnvironment::systemEnvironment();
        env.remove("NODE_OPTIONS"); env.remove("NODE_PATH"); p->setProcessEnvironment(env);
        toolbar->setEnabled(false); title->setEnabled(false); if(view)view->setEnabled(false);
        status->setText("Graph compiler: " + op + "…");
        connect(p,&QProcess::started,this,[p,request]{p->write(request);p->closeWriteChannel();});
        connect(p,&QProcess::readyReadStandardOutput,this,[this,p]{
            if(process!=p)return;output+=p->readAllStandardOutput();
            if(output.size()>2000000)finish("Compiler output exceeds size limit");
        });
        connect(p,&QProcess::readyReadStandardError,this,[this,p]{
            if(process!=p)return;errors+=p->readAllStandardError();
            if(errors.size()>16000)finish("Compiler diagnostics exceed size limit");
        });
        connect(p,&QProcess::errorOccurred,this,[this,p](QProcess::ProcessError){
            if(process==p)finish("Graph compiler: "+p->errorString());
        });
        connect(p,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,p](int code,QProcess::ExitStatus state){
            if(process!=p)return;
            output+=p->readAllStandardOutput();errors+=p->readAllStandardError();
            if(output.size()>2000000||errors.size()>16000){finish("Compiler output exceeds size limit");return;}
            if(code||state!=QProcess::NormalExit)finish("Graph compiler: "+QString::fromUtf8(errors).left(1000));
            else finish({});
        });
        deadline.start(6000);
        p->start(node,{"-e",QStringLiteral(
            "const fs=require('node:fs'),vm=require('node:vm');"
            "try{const j=JSON.parse(fs.readFileSync(0,'utf8'));"
            "const c=vm.createContext({window:{},console:{warn(){},error(){},log(){}}});"
            "for(const s of j.sources)vm.runInContext(s,c,{timeout:2000});"
            "if(!['catalog','validate','compile'].includes(j.op))throw Error('Invalid operation');"
            "process.stdout.write(c.window.nativeGraph[j.op](j.raw));"
            "}catch(e){process.stderr.write(String(e.message));process.exitCode=1;}")});
    }

    void importDocument(const QByteArray &data) {
        const auto doc=object(data);
        Graph check(catalog);check.importGraph(doc);
        graph->importGraph(doc);sceneModel->undoStack().clear();title->setText(graph->name);
        view->zoomFitAll();
        status->setText("Graph loaded");
    }

    void initialize(const QByteArray &data) {
        catalog=registry(object(data));
        graph=std::make_unique<Graph>(catalog);
        sceneModel=std::make_unique<DataFlowGraphicsScene>(*graph);
        auto light=std::make_unique<CrystalPainter>();painter=light.get();
        sceneModel->setNodePainter(std::move(light));
        view=new CrystalView(sceneModel.get(),painter,graph.get());
        view->setObjectName("hsNativeGraphCanvas");view->setMinimumSize(0,0);
        layout->insertWidget(2,view,1);
        auto a=graph->addNode("input_color"),b=graph->addNode("output_color");
        graph->setNodeData(a,NodeRole::Position,QPointF(0,0));graph->setNodeData(b,NodeRole::Position,QPointF(330,30));
        graph->addConnection({a,0,b,0});
        title->setText(graph->name);view->zoomFitAll();
        toolbar->setEnabled(true); title->setEnabled(true);
        status->setText("Right-click to add nodes; drag ports to connect.");
    }
    void requestCatalog() {
        if (loaded || process) return;
        run("catalog",{},[this](const QByteArray &b){initialize(b);loaded=true;});
    }

public:
    // Called after the host has obtained explicit consent to replace the graph.
    Q_INVOKABLE bool importConfirmedGraphFile(const QString &path) {
        if(!graph||process||path.isEmpty())return false;
        try{run("validate",read(path),[this](const QByteArray &b){importDocument(b);});return true;}
        catch(const std::exception &e){status->setText(QString::fromUtf8(e.what()));return false;}
    }
    GraphPanel(QWidget *parent,std::function<void(const QString &,const QString &)> callback)
        : QWidget(parent),generated(std::move(callback)) {
        setObjectName("hsNativeGraphPanel");
        layout=new QVBoxLayout(this);layout->setContentsMargins(4,4,4,4);layout->setSpacing(4);
        title=new QLineEdit(this);title->setObjectName("hsNativeGraphName");title->setMaxLength(512);title->setPlaceholderText("Graph name");
        layout->addWidget(title);connect(title,&QLineEdit::textEdited,this,[this](const QString &s){if(graph)graph->name=s;});
        toolbar=new QWidget(this);auto *actions=new QHBoxLayout(toolbar);actions->setContentsMargins(0,0,0,0);actions->setSpacing(4);
        layout->addWidget(toolbar);
        auto *menuButton=new QToolButton(toolbar);menuButton->setText("Graph");menuButton->setPopupMode(QToolButton::InstantPopup);
        auto *menu=new QMenu(menuButton);menuButton->setMenu(menu);actions->addWidget(menuButton);
        auto *open=menu->addAction("Open graph…");
        connect(open,&QAction::triggered,this,[this]{
            auto path=QFileDialog::getOpenFileName(this,"Open graph",{},"Shader graphs (*.hsgraph *.json)");
            if(path.isEmpty())return;
            if(QMessageBox::question(this,"Replace graph","Replace current graph? Save it first if needed.")!=QMessageBox::Yes)return;
            importConfirmedGraphFile(path);
        });
        auto *save=menu->addAction("Save graph…");
        connect(save,&QAction::triggered,this,[this]{
            auto path=QFileDialog::getSaveFileName(this,"Save graph",{},"Shader graph (*.hsgraph)");
            if(!path.isEmpty())run("validate",bytes(graph->exportGraph()),[this,path](const QByteArray &b){write(path,b);status->setText("Graph saved");});
        });
        auto *exp=menu->addAction("Export effect…");
        connect(exp,&QAction::triggered,this,[this]{
            auto path=QFileDialog::getSaveFileName(this,"Export shader",{},"OBS effect (*.effect)");
            if(!path.isEmpty())run("compile",bytes(graph->exportGraph()),[this,path](const QByteArray &b){write(path,b);status->setText("Effect exported; validate in OBS before applying");});
        });
        connect(menu->addAction("Undo"),&QAction::triggered,this,[this]{if(sceneModel)sceneModel->undoStack().undo();});
        connect(menu->addAction("Redo"),&QAction::triggered,this,[this]{if(sceneModel)sceneModel->undoStack().redo();});
        auto *lighting=menu->addAction("Cursor light");lighting->setCheckable(true);lighting->setChecked(true);
        connect(lighting,&QAction::toggled,this,[this](bool on){if(painter){painter->enabled=on;view->viewport()->update();}});
        connect(menu->addAction("Stop preview"),&QAction::triggered,this,[this]{++previewEpoch;preview->stop();});
        auto *previewButton=new QPushButton("Preview",toolbar);previewButton->setObjectName("hsNativeGraphPreview");
        previewButton->setToolTip("Render the current graph in an isolated private OBS source. Click again to refresh edits.");
        actions->addWidget(previewButton);
        connect(previewButton,&QPushButton::clicked,this,[this]{
            auto snapshot=graph->exportGraph();
            bool finalOutput=false;for(auto n:snapshot["nodes"].toArray())finalOutput|=n.toObject()["type"]=="output_color";
            if(!finalOutput){status->setText("Add a Final Output node before previewing.");return;}
            const auto epoch=++previewEpoch;
            run("compile",bytes(snapshot),[this,epoch](const QByteArray &code){
                if(epoch==previewEpoch&&isVisible())preview->submit(QString::fromUtf8(code));
                status->setText("Preview snapshot generated; live sources are unchanged.");
            });
        });
        auto *fit=new QPushButton("Fit",toolbar);actions->addWidget(fit);connect(fit,&QPushButton::clicked,this,[this]{if(view)view->zoomFitAll();});
        auto *build=new QPushButton("Build + validate",toolbar);build->setObjectName("hsNativeGraphBuild");actions->addWidget(build,1);
        connect(build,&QPushButton::clicked,this,[this]{
            auto snapshot=graph->exportGraph();
            bool finalOutput=false;for(auto n:snapshot["nodes"].toArray())finalOutput|=n.toObject()["type"]=="output_color";
            if(!finalOutput){status->setText("Add a Final Output node before building.");return;}
            auto name=graph->name;
            run("compile",bytes(snapshot),[this,name](const QByteArray &code){status->setText("Generated code; review native validation in Builder.");generated(QString::fromUtf8(code),name);});
        });
        status=new QLabel("Graph initializes when this tab is opened.",this);status->setObjectName("hsNativeGraphStatus");status->setWordWrap(true);layout->addWidget(status);
        auto *previewStatus=new QLabel("Preview off · click Preview to render a snapshot",this);
        if (!NativeGraphPreview::supported()) {
            previewButton->setEnabled(false);
            previewButton->setToolTip(NativeGraphPreview::unavailableMessage());
            previewStatus->setText(NativeGraphPreview::unavailableMessage());
        }
        previewStatus->setObjectName("hsGraphPreviewStatus");previewStatus->setWordWrap(true);
        layout->addWidget(previewStatus);
        preview=new NativeGraphPreview(previewStatus,this);layout->addWidget(preview);
        retry=new QPushButton("Retry compiler",this);retry->setObjectName("hsNativeGraphRetry");layout->addWidget(retry);retry->hide();
        connect(retry,&QPushButton::clicked,this,[this]{requestCatalog();});
        connect(&deadline,&QTimer::timeout,this,[this]{finish("Graph compiler timed out");});
        deadline.setSingleShot(true);
        toolbar->setEnabled(false); title->setEnabled(false);
    }
    ~GraphPanel() override {
        deadline.stop();
        if(preview){preview->stop();delete preview;preview=nullptr;}
        if(process){process->disconnect(this);process->kill();}
        // The view references both scene and graph; retire it first.
        delete view;view=nullptr;sceneModel.reset();graph.reset();
    }
    void showEvent(QShowEvent *e) override {QWidget::showEvent(e);requestCatalog();}
    void hideEvent(QHideEvent *e) override {
        ++previewEpoch;
        if(preview)preview->stop();
        QWidget::hideEvent(e);
    }
    void changeEvent(QEvent *e) override {
        QWidget::changeEvent(e);
        if(graph&&(e->type()==QEvent::PaletteChange||e->type()==QEvent::ApplicationPaletteChange)){
            for(auto id:graph->allNodeIds())graph->delegateModel<ShaderNode>(id)->adaptPalette(palette());
            if(view)view->viewport()->update();
        }
    }
};
}
QWidget *createNativeGraphPanel(QWidget *parent,std::function<void(const QString &,const QString &)> generated) {
    return new GraphPanel(parent,std::move(generated));
}

#include "native_graph_panel.moc"
