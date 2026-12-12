#include "native_particle_panel.hpp"
#include "../../tools/native-graph/particle_recipe.hpp"
#include "../../tools/native-graph/graph_canvas.hpp"
#include "native_graph_preview.hpp"
#include "../interop/soma_client.hpp"
#include <QTimer>
#include <QPlainTextEdit>
#include <QGroupBox>
#include <QScrollArea>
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
    QLineEdit *somaPrompt=nullptr;
    QPushButton *somaCompose=nullptr,*somaAccept=nullptr;
    QPlainTextEdit *somaDraft=nullptr;
    QLabel *somaReview=nullptr;
    QTimer *somaTimer=nullptr;
    QString somaTicket;
    QJsonObject somaBaseline;
    int somaPolls=0;

    void releaseSoma(){
        somaTimer->stop();
        if(!somaTicket.isEmpty()){
            hs::somaCall("cancel",somaTicket);hs::somaCall("release",somaTicket);
            somaTicket.clear();
        }
        somaCompose->setText("Compose with Soma");
    }
    void discardSoma(){
        releaseSoma();somaBaseline={};somaDraft->clear();somaReview->clear();somaAccept->setEnabled(false);
    }
    QJsonObject draftPatch()const{
        auto raw=somaDraft->toPlainText().toUtf8();
        if(raw.size()>16384)throw std::runtime_error("Particle draft exceeds 16 KiB");
        auto parsed=QJsonDocument::fromJson(raw);
        if(!parsed.isObject())throw std::runtime_error("Expected a JSON object of numeric controls");
        return parsed.object();
    }
    void reviewSoma(){
        somaAccept->setEnabled(false);
        if(!recipe||somaBaseline.isEmpty()||!somaTicket.isEmpty()||somaDraft->toPlainText().isEmpty())return;
        try{
            if(document()!=somaBaseline)throw std::runtime_error("Recipe changed. Compose again.");
            somaReview->setText(recipe->reviewPatch(somaBaseline,draftPatch()));
            somaAccept->setEnabled(true);
        }catch(const std::exception&e){somaReview->setText(QString::fromUtf8(e.what()));}
    }
    void composeSoma(){
        if(!somaTicket.isEmpty()){discardSoma();status->setText("Soma request cancelled.");return;}
        discardSoma();
        attempt([&]{
            if(!recipe)return;
            auto baseline=document();
            auto prompt=recipe->composePrompt(baseline,somaPrompt->text());
            const auto discovery=hs::somaCall("discover");
            if(!discovery.available||!discovery.enabled)throw std::runtime_error("Soma unavailable or shared inference disabled. No fallback used.");
            const auto result=hs::somaCall("submit",{},prompt);
            if(!result.available||result.state!="pending"||result.ticket.isEmpty())throw std::runtime_error("Soma refused the request (busy or invalid input).");
            somaBaseline=baseline;somaTicket=result.ticket;somaPolls=0;
            somaCompose->setText("Cancel Soma generation");
            status->setText("Composing a particle patch locally…");
            somaTimer->start();
        });
    }
    void pollSoma(){
        if(somaTicket.isEmpty())return;
        if(document()!=somaBaseline){discardSoma();status->setText("Recipe changed; discarded pending Soma draft.");return;}
        const auto result=hs::somaCall("read",somaTicket);
        if(result.available&&result.state=="pending"&&++somaPolls<400)return;
        releaseSoma();
        if(!result.available||result.state!="succeeded"||result.text.toUtf8().size()>16384){
            discardSoma();status->setText("Soma generation failed or timed out. Recipe unchanged.");return;
        }
        somaDraft->setPlainText(result.text);reviewSoma();
        if(!somaAccept->isEnabled()){status->setText("Soma patch rejected. Recipe unchanged.");return;}
        status->setText("Soma draft ready. Review, then update the recipe. Live filter unchanged.");
    }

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
        discardSoma();preview->stop();graph->importGraph(doc);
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
        toolbar->setEnabled(true);title->setEnabled(true);somaCompose->setEnabled(true);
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
        auto *composeGroup=new QGroupBox("Soma · describe a particle look",this);
        composeGroup->setCheckable(true);composeGroup->setChecked(false);
        auto *composeLayout=new QVBoxLayout(composeGroup);
        composeLayout->setContentsMargins(6,6,6,6);
        auto *composeBody=new QWidget(composeGroup);auto *body=new QVBoxLayout(composeBody);
        body->setContentsMargins(0,0,0,0);composeLayout->addWidget(composeBody);
        composeBody->hide();
        somaPrompt=new QLineEdit(composeBody);somaPrompt->setObjectName("hsParticleSomaPrompt");
        somaPrompt->setPlaceholderText("e.g. slow blue embers with upward drift");somaPrompt->setMaxLength(2048);body->addWidget(somaPrompt);
        somaCompose=new QPushButton("Compose with Soma",composeBody);somaCompose->setObjectName("hsParticleSomaCompose");body->addWidget(somaCompose);
        somaDraft=new QPlainTextEdit(composeBody);somaDraft->setObjectName("hsParticleSomaDraft");
        somaDraft->setPlaceholderText("Numeric patch (editable)");somaDraft->setMaximumHeight(110);body->addWidget(somaDraft);
        somaReview=new QLabel(composeBody);somaReview->setObjectName("hsParticleSomaReview");somaReview->setWordWrap(true);
        somaReview->setTextFormat(Qt::PlainText);
        auto *reviewScroll=new QScrollArea(composeBody);reviewScroll->setWidgetResizable(true);
        reviewScroll->setMaximumHeight(100);reviewScroll->setWidget(somaReview);body->addWidget(reviewScroll);
        somaAccept=new QPushButton("Update recipe only",composeBody);somaAccept->setObjectName("hsParticleSomaAccept");body->addWidget(somaAccept);
        somaCompose->setEnabled(false);somaAccept->setEnabled(false);
        somaTimer=new QTimer(this);somaTimer->setInterval(250);
        connect(somaTimer,&QTimer::timeout,this,[this]{pollSoma();});
        connect(composeGroup,&QGroupBox::toggled,this,[this,composeBody](bool show){composeBody->setVisible(show);if(!show)discardSoma();});
        connect(somaCompose,&QPushButton::clicked,this,[this]{composeSoma();});
        connect(somaDraft,&QPlainTextEdit::textChanged,this,[this]{reviewSoma();});
        connect(somaPrompt,&QLineEdit::textEdited,this,[this]{discardSoma();});
        connect(somaAccept,&QPushButton::clicked,this,[this]{attempt([&]{
            if(somaBaseline.isEmpty()||document()!=somaBaseline)throw std::runtime_error("Recipe changed. Compose again.");
            auto next=recipe->patch(somaBaseline,draftPatch());
            replaceDocument(next);
            status->setText("Reviewed patch applied to recipe only. Preview or Build + validate next.");
        });});
        layout->addWidget(composeGroup);
        status=new QLabel("Particle authoring initializes when opened.",this);status->setObjectName("hsParticleStatus");status->setWordWrap(true);
        layout->addWidget(status);
        auto *previewStatus=new QLabel("Preview off",this);
        if (!NativeGraphPreview::supported()) {
            render->setEnabled(false);
            render->setToolTip(NativeGraphPreview::unavailableMessage());
            previewStatus->setText(NativeGraphPreview::unavailableMessage());
        }previewStatus->setObjectName("hsParticlePreviewStatus");previewStatus->setWordWrap(true);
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
        releaseSoma();
        if(preview){preview->stop();delete preview;}
        delete view;sceneModel.reset();graph.reset();
    }
    void showEvent(QShowEvent*e) override{QWidget::showEvent(e);attempt([&]{initialize();});}
    void hideEvent(QHideEvent*e) override{discardSoma();if(preview)preview->stop();QWidget::hideEvent(e);}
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
