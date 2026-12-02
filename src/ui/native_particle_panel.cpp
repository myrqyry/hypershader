#include "native_particle_panel.hpp"
#include "../../tools/native-graph/particle_recipe.hpp"
#include "../../tools/native-graph/graph_canvas.hpp"
#include "native_graph_preview.hpp"
#include <QMenu>
#include <QToolButton>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
class ParticlePanel final : public QWidget {
    Q_OBJECT
    std::function<void(const QString &, const QString &)> generated;
    std::unique_ptr<ParticleRecipe> recipe;
    std::shared_ptr<NodeDelegateModelRegistry> catalog;
    std::unique_ptr<Graph> graph;
    std::unique_ptr<DataFlowGraphicsScene> sceneModel;
    CrystalView *view=nullptr;
    CrystalPainter *painter=nullptr;
    NativeGraphPreview *preview=nullptr;
    QVBoxLayout *layout;
    QLineEdit *title;
    QWidget *toolbar;
    QLabel *status;
    QString previewSprite;
    QJsonObject document(){
        auto doc=graph->exportGraph();
        doc["domain"]="hypershader-particles";
        return doc;
    }
    template<typename F> void attempt(F &&f){
        try{f();}catch(const std::exception&e){status->setText(QString::fromUtf8(e.what()));}
    }
    void replaceDocument(const QJsonObject &doc) {
        recipe->validate(doc);
        Graph test(catalog);test.importGraph(doc);
        preview->stop();graph->importGraph(doc);
        sceneModel->undoStack().clear();title->setText(graph->name);
        view->zoomFitAll();status->setText("Particle recipe loaded");
    }
    void initialize(){
        if(graph)return;
        QFile file(":/hypershader/native-graph/particle_fountain.effect");
        if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Missing particle template");
        recipe=std::make_unique<ParticleRecipe>(QString::fromUtf8(file.readAll()));
        catalog=registry(recipe->catalog());
        graph=std::make_unique<Graph>(catalog);
        sceneModel=std::make_unique<DataFlowGraphicsScene>(*graph);
        auto light=std::make_unique<CrystalPainter>();painter=light.get();
        sceneModel->setNodePainter(std::move(light));
        view=new CrystalView(sceneModel.get(),painter,graph.get());
        view->setObjectName("hsParticleGraphCanvas");
        view->setMinimumSize(0,0);layout->insertWidget(2,view,1);
        replaceDocument(recipe->starter());
        toolbar->setEnabled(true);title->setEnabled(true);
        status->setText("Connect Emitter → Forces → Lifetime → Renderer. Preview or build a filter snapshot.");
    }
public:
    ParticlePanel(QWidget *parent,std::function<void(const QString&,const QString&)> callback):
        QWidget(parent),generated(std::move(callback)) {
        setObjectName("hsNativeParticlePanel");
        layout=new QVBoxLayout(this);layout->setContentsMargins(4,4,4,4);layout->setSpacing(4);
        title=new QLineEdit(this);title->setObjectName("hsParticleGraphName");title->setMaxLength(512);
        title->setPlaceholderText("Particle recipe name");layout->addWidget(title);
        connect(title,&QLineEdit::textEdited,this,[this](const QString&s){if(graph)graph->name=s;});
        toolbar=new QWidget(this);auto *actions=new QHBoxLayout(toolbar);actions->setContentsMargins(0,0,0,0);actions->setSpacing(4);
        layout->addWidget(toolbar);
        auto *button=new QToolButton(toolbar);button->setText("Recipe");button->setPopupMode(QToolButton::InstantPopup);
        auto *menu=new QMenu(button);button->setMenu(menu);actions->addWidget(button);
        connect(menu->addAction("Open recipe…"),&QAction::triggered,this,[this]{
            const auto path=QFileDialog::getOpenFileName(this,"Open particle recipe",{},"Particle recipe (*.hsparticles)");
            if(!path.isEmpty()&&QMessageBox::question(this,"Replace recipe","Replace current particle recipe? Save it first if needed.")==QMessageBox::Yes)
                importConfirmedParticleFile(path);
        });
        connect(menu->addAction("Save recipe…"),&QAction::triggered,this,[this]{attempt([&]{
            auto doc=document();recipe->validate(doc);
            auto path=QFileDialog::getSaveFileName(this,"Save particle recipe",{},"Particle recipe (*.hsparticles)");
            if(!path.isEmpty()){if(!path.endsWith(".hsparticles",Qt::CaseInsensitive))path+=".hsparticles";write(path,bytes(doc));status->setText("Particle recipe saved");}
        });});
        connect(menu->addAction("Export filter…"),&QAction::triggered,this,[this]{attempt([&]{
            auto code=recipe->compile(document());
            auto path=QFileDialog::getSaveFileName(this,"Export particle filter",{},"OBS effect (*.effect)");
            if(!path.isEmpty()){if(!path.endsWith(".effect",Qt::CaseInsensitive))path+=".effect";write(path,code.toUtf8());status->setText("Particle filter exported");}
        });});
        connect(menu->addAction("Reset recipe"),&QAction::triggered,this,[this]{
            if(QMessageBox::question(this,"Reset recipe","Replace the current graph with the default fountain?")==QMessageBox::Yes)
                attempt([&]{replaceDocument(recipe->starter());});
        });
        connect(menu->addAction("Undo"),&QAction::triggered,this,[this]{sceneModel->undoStack().undo();});
        connect(menu->addAction("Redo"),&QAction::triggered,this,[this]{sceneModel->undoStack().redo();});
        connect(menu->addAction("Preview sprite image…"),&QAction::triggered,this,[this]{
            auto path=QFileDialog::getOpenFileName(this,"Select private preview sprite",{},"Images (*.png *.jpg *.jpeg *.bmp *.tga)");
            if(!path.isEmpty())setPreviewSpriteFile(path);
        });
        connect(menu->addAction("Clear preview sprite"),&QAction::triggered,this,[this]{setPreviewSpriteFile({});});
        connect(menu->addAction("Stop preview"),&QAction::triggered,this,[this]{preview->stop();});
        auto *fit=new QPushButton("Fit",toolbar);actions->addWidget(fit);
        connect(fit,&QPushButton::clicked,this,[this]{view->zoomFitAll();});
        auto *render=new QPushButton("Preview",toolbar);render->setObjectName("hsParticlePreview");actions->addWidget(render);
        connect(render,&QPushButton::clicked,this,[this]{attempt([&]{
            preview->submit(recipe->compile(document()),true,previewSprite);
            status->setText(previewSprite.isEmpty()?"Private canvas · procedural sprite fallback":"Private canvas · sprite: "+QFileInfo(previewSprite).fileName());
        });});
        auto *build=new QPushButton("Build + validate",toolbar);build->setObjectName("hsParticleBuild");actions->addWidget(build,1);
        connect(build,&QPushButton::clicked,this,[this]{attempt([&]{
            auto code=recipe->compile(document());
            preview->stop();generated(code,graph->name);
        });});
        status=new QLabel("Particle authoring initializes when opened.",this);status->setObjectName("hsParticleStatus");status->setWordWrap(true);
        layout->addWidget(status);
        auto *previewStatus=new QLabel("Preview off",this);previewStatus->setObjectName("hsParticlePreviewStatus");previewStatus->setWordWrap(true);
        layout->addWidget(previewStatus);preview=new NativeGraphPreview(previewStatus,this);layout->addWidget(preview);
        toolbar->setEnabled(false);title->setEnabled(false);
    }
    // Shared with the explicitly confirmed Open action; no dialog or IO in the draw callback.
    // Texture selection is preview-only. It never changes a scene input
    // or silently embeds a machine-specific file path in a recipe.
    Q_INVOKABLE bool setPreviewSpriteFile(const QString &path){
        if(!path.isEmpty()){
            QFileInfo info(path);
            if(!info.isFile()||!info.isReadable()||info.size()>64*1024*1024){
                status->setText("Preview sprite is unavailable or exceeds 64 MiB");return false;
            }
        }
        preview->stop();previewSprite=path;
        status->setText(path.isEmpty()?"Preview sprite cleared":"Preview sprite selected; set Sprite mode to 1 and click Preview");
        return true;
    }
    Q_INVOKABLE bool importConfirmedParticleFile(const QString &path){
        if(!graph||path.isEmpty())return false;
        try{replaceDocument(object(read(path)));return true;}
        catch(const std::exception&e){status->setText(QString::fromUtf8(e.what()));return false;}
    }
    ~ParticlePanel() override{
        if(preview){preview->stop();delete preview;}
        delete view;sceneModel.reset();graph.reset();
    }
    void showEvent(QShowEvent*e) override{QWidget::showEvent(e);attempt([&]{initialize();});}
    void hideEvent(QHideEvent*e) override{if(preview)preview->stop();QWidget::hideEvent(e);}
    void changeEvent(QEvent*e) override{
        QWidget::changeEvent(e);
        if(graph&&(e->type()==QEvent::PaletteChange||e->type()==QEvent::ApplicationPaletteChange)){
            for(auto id:graph->allNodeIds())graph->delegateModel<ShaderNode>(id)->adaptPalette(palette());
            if(view)view->viewport()->update();
        }
    }
};
}
QWidget *createNativeParticlePanel(QWidget *parent,std::function<void(const QString &,const QString &)> generated){
    return new ParticlePanel(parent,std::move(generated));
}
#include "native_particle_panel.moc"
