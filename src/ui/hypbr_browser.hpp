#pragma once
#include "hypbr_material.hpp"
#include <QDialog>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QFileDialog>
#include <QPixmap>
#include <QTimer>
#include <QCloseEvent>
#include <atomic>
#include <thread>

class HSHypbrBrowser : public QDialog {
public:
    explicit HSHypbrBrowser(const QString&root,QWidget*parent=nullptr,const QString&multiCache=QString())
        :QDialog(parent),cache(multiCache){
        setWindowTitle(cache.isEmpty()?"HypBR materials":"HypBR · three material rows");
        setMinimumWidth(290);
        auto*layout=new QVBoxLayout(this);
        auto*intro=new QLabel(cache.isEmpty()?"Choose a baked material bundle. Only the selected bundle is verified and loaded.":
            "Assign verified bundles to semantic slots A, B and C. All three must use the same 512 or 1024 px map size. Reusing a material is allowed.");
        intro->setWordWrap(true);layout->addWidget(intro);
        picker=new QComboBox(this);picker->setObjectName("hsHypbrCatalog");
        picker->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        picker->setMinimumContentsLength(16);
        picker->addItem("Select a bundled material…",QString());
        if(!root.isEmpty()){
            QDir dir(root);
            for(const auto&entry:dir.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::Name)){
                if(picker->count()>64)break;
                const QFileInfo manifest(QDir(entry.absoluteFilePath()).filePath("material.json"));
                if(!manifest.isFile()||manifest.isSymLink())continue;
                QString name=entry.fileName();name.replace('_',' ');
                picker->addItem(name,manifest.absoluteFilePath());
            }
        }
        layout->addWidget(picker);
        if(!cache.isEmpty()){
            rowPicker=new QComboBox(this);rowPicker->setObjectName("hsHypbrRow");
            rowPicker->addItems({"A · unassigned","B · unassigned","C · unassigned"});
            layout->addWidget(rowPicker);
        }
        browse=new QPushButton("Open local material.json…",this);browse->setObjectName("hsHypbrOpenManifest");layout->addWidget(browse);
        preview=new QLabel(this);preview->setObjectName("hsHypbrPreview");preview->setAlignment(Qt::AlignCenter);preview->setMinimumHeight(196);layout->addWidget(preview);
        status=new QLabel("Select a material or open a local bundle.",this);status->setObjectName("hsHypbrStatus");
        status->setWordWrap(true);status->setTextFormat(Qt::PlainText);layout->addWidget(status);
        buttons=new QDialogButtonBox(QDialogButtonBox::Apply|QDialogButtonBox::Cancel,this);
        apply=buttons->button(QDialogButtonBox::Apply);apply->setObjectName("hsHypbrApply");apply->setText("Use material");apply->setEnabled(false);
        layout->addWidget(buttons);
        if(rowPicker){
            apply->setText("Assign selected material");
            build=new QPushButton("Build and use atlas",this);
            build->setObjectName("hsHypbrBuild");build->setEnabled(false);
            layout->addWidget(build);
            connect(build,&QPushButton::clicked,this,[this]{compose();});
        }
        timer=new QTimer(this);timer->setInterval(30);
        connect(timer,&QTimer::timeout,this,[this]{finish();});
        connect(picker,qOverload<int>(&QComboBox::activated),this,[this](int i){
            if(i>0)load(picker->itemData(i).toString());
            else if(!working){result={};preview->clear();apply->setEnabled(false);}
        });
        connect(browse,&QPushButton::clicked,this,[this]{
            auto*file=new QFileDialog(this,"Open HypBR manifest");
            file->setAttribute(Qt::WA_DeleteOnClose);
            file->setFileMode(QFileDialog::ExistingFile);
            file->setNameFilter("HypBR manifest (material.json)");
            connect(file,&QFileDialog::fileSelected,this,[this](const QString&path){load(path);});
            file->open();
        });
        connect(apply,&QPushButton::clicked,this,[this]{
            if(working||!result.valid)return;
            if(!rowPicker){accept();return;}
            const int row=rowPicker->currentIndex();
            for(int i=0;i<3;i++)if(i!=row&&materials[i].valid&&materials[i].size!=result.size){
                status->setText("Map size must match the other assigned rows.");return;
            }
            if(result.size!=512&&result.size!=1024){status->setText("Three-material atlases support 512 or 1024 px maps.");return;}
            materials[row]=result;
            rowPicker->setItemText(row,QString("%1 · %2").arg(QChar('A'+row)).arg(result.id));
            for(int i=0;i<3;i++)if(!materials[i].valid){rowPicker->setCurrentIndex(i);break;}
            updateBuild();
        });
        connect(buttons,&QDialogButtonBox::rejected,this,[this]{reject();});
    }
    ~HSHypbrBrowser() override {if(worker.joinable())worker.join();}
    HSHypbrMaterial selected() const {return result;}
protected:
    void reject() override {
        // Keep the owned validation job bounded and allow cancellation
        // without waiting in the GUI event handler.
        if(working){discard=true;status->setText("Discarding validation result…");return;}
        QDialog::reject();
    }
    void closeEvent(QCloseEvent*e) override {
        if(working){reject();e->ignore();return;}QDialog::closeEvent(e);
    }
private:
    QComboBox*picker;QPushButton*browse,*apply;QLabel*preview,*status;
    QDialogButtonBox*buttons;QTimer*timer;
    std::thread worker;std::atomic_bool done{false};
    HSHypbrMaterial pending,result;bool working=false,discard=false,packing=false;
    QString cache;
    QComboBox*rowPicker=nullptr;QPushButton*build=nullptr;
    std::array<HSHypbrMaterial,3> materials;
    void updateBuild(){
        if(build)build->setEnabled(!working&&materials[0].valid&&materials[1].valid&&materials[2].valid);
    }
    void setBusy(bool busy){
        working=busy;picker->setEnabled(!busy);browse->setEnabled(!busy);
        if(rowPicker)rowPicker->setEnabled(!busy);
        updateBuild();
    }
    void compose(){
        if(working||!build||!build->isEnabled())return;
        setBusy(true);apply->setEnabled(false);packing=true;discard=false;
        status->setText("Packing three verified rows into one local texture…");
        done.store(false,std::memory_order_relaxed);
        try{
            worker=std::thread([this]{
                try{pending=hsBuildHypbrMulti(materials,cache);}
                catch(...){pending={};pending.error="Atlas composition failed.";}
                done.store(true,std::memory_order_release);
            });
        }catch(...){packing=false;setBusy(false);apply->setEnabled(result.valid);status->setText("Could not start atlas composition.");return;}
        timer->start();
    }
    void load(const QString&path){
        if(working||path.isEmpty())return;
        result={};preview->clear();apply->setEnabled(false);setBusy(true);packing=false;
        status->setText("Checking manifest, source hashes and packed atlas…");
        discard=false;done.store(false,std::memory_order_relaxed);
        try{
            worker=std::thread([this,path]{
                try{pending=hsLoadHypbr(path,!cache.isEmpty());}
                catch(...){pending={};pending.error="Material validation failed.";}
                done.store(true,std::memory_order_release);
            });
        }catch(...){setBusy(false);status->setText("Could not start material validation.");return;}
        timer->start();
    }
    void finish(){
        if(!working||!done.load(std::memory_order_acquire))return;
        timer->stop();worker.join();setBusy(false);
        if(discard){QDialog::reject();return;}
        if(packing){
            packing=false;
            if(pending.valid){result=std::move(pending);accept();return;}
            status->setText(pending.error);apply->setEnabled(result.valid);return;
        }
        result=std::move(pending);
        if(!result.valid){status->setText(result.error);return;}
        preview->setPixmap(QPixmap::fromImage(result.preview));
        status->setText(QString("%1 · %2 × %2 px\n%3 × %4 m · Verified atlas and repeat gutters")
            .arg(result.id).arg(result.size).arg(result.widthM,0,'g',4).arg(result.heightM,0,'g',4));
        apply->setEnabled(true);
    }
};
