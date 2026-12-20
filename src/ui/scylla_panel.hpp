#pragma once
#include <obs.h>
#include "scylla_design_editor.hpp"
#include <curl/curl.h>
#include <QWidget>
#include <QComboBox>
#include <QSpinBox>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QUuid>
#include <QFrame>
#include <obs-module.h>
#include <util/bmem.h>
#include <QHBoxLayout>
#include <QListWidget>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QProcess>
#include <QTemporaryFile>
#include <QStandardPaths>
#include <QSignalBlocker>
#include <atomic>
#include <thread>
#include <memory>
#include <cstdlib>
#include <cstring>

// All widget/source access stays on the Qt thread. One bounded worker
// request at a time; no source mutation or automatic playback on completion.
class ScyllaPanel final : public QWidget {
    struct Reply {
        QByteArray bytes;
        long status=0;
        CURLcode code=CURLE_FAILED_INIT;
        std::atomic<bool> done{false},cancel{false};
        QString route;
    };
    enum class Op { Discover, Audition, Save, Variations, Rate, Review, CollectionReview, CollectionEdit, CollectionRender, Export };
    std::shared_ptr<Reply> pending_;
    std::thread thread_;
    Op operation_=Op::Discover;
    QTimer* timer_;
    QComboBox *locale_,*parents_,*mode_,*source_,*auditionStyle_,*generation_;
    QSpinBox *count_,*seed_,*radius_;
    QPlainTextEdit* text_;
    QLineEdit *profile_,*filename_,*collection_,*renameId_,*exportName_;
    QListWidget *candidates_,*feedback_,*collectionList_;
    QLabel *status_,*metrics_;
    QPushButton *discover_,*audition_,*save_,*apply_,*stop_,*refresh_,*vary_,*like_,*reject_,*clear_,*review_,*removeRating_,*openCollection_,*addCollection_,*removeCollection_,*renameCollection_,*renderCollection_,*editWeights_,*export_;
    QJsonArray rows_,feedbackRows_,collectionRows_;
    QString batchLocale_,batchText_,savedPath_,savedId_,savedRoute_,batchRoute_;
    QJsonObject savedDesign_;
    QString ratingProfile_,collectionPath_,collectionRoute_;
    QProcess* player_;
    std::unique_ptr<QTemporaryFile> wav_;
    static size_t receive(char* p,size_t size,size_t count,void* data){
        auto* r=static_cast<Reply*>(data);
        constexpr size_t limit=5*1024*1024;
        if(size&&count>limit/size)return 0;
        const size_t n=size*count;
        if(n>limit-size_t(r->bytes.size()))return 0;
        r->bytes.append(p,qsizetype(n));return n;
    }
    static int progress(void* data,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
        return static_cast<Reply*>(data)->cancel.load()?1:0;
    }
    static bool suitable(obs_source_t* s){
        const char* id=s?obs_source_get_unversioned_id(s):nullptr;
        return id&&!strcmp(id,"lll.sound.tts_source")&&!obs_source_removed(s);
    }
    static QString managedRoute(obs_data_t* settings){
        const auto assets=QString::fromUtf8(obs_data_get_string(settings,"reader_assets"));
        if(assets.isEmpty())return {};
        return assets+QChar(0)+QString::fromUtf8(obs_data_get_string(settings,"scylla_generation"))+
            QChar(0)+QString::fromUtf8(obs_data_get_string(settings,"scylla_design_directory"))+
            QChar(0)+QString::fromUtf8(obs_data_get_string(settings,"scylla_preview_directory"));
    }
    QJsonObject currentDesign()const{
        const int i=candidates_->currentRow();
        return i>=0&&i<rows_.size()?rows_[i].toObject().value("design").toObject():QJsonObject{};
    }
    QJsonObject selectedCollection()const{
        const int i=collectionList_->currentRow();
        return i>=0&&i<collectionRows_.size()?collectionRows_[i].toObject():QJsonObject{};
    }
    bool writing()const{return operation_==Op::Save||operation_==Op::Rate||operation_==Op::CollectionEdit||operation_==Op::Export;}
    void controls(){
        const bool idle=!pending_;
        const bool selected=!currentDesign().isEmpty();
        generation_->setEnabled(idle);source_->setEnabled(idle);
        discover_->setEnabled(idle);audition_->setEnabled(idle&&selected);
        save_->setEnabled(idle&&selected);candidates_->setEnabled(idle);
        vary_->setEnabled(idle&&selected);
        auditionStyle_->setEnabled(idle&&selected);
        for(auto* b:{like_,reject_,clear_})b->setEnabled(idle&&selected&&auditionStyle_->currentText()=="Neutral");
        profile_->setEnabled(idle);
        review_->setEnabled(idle&&!profile_->text().trimmed().isEmpty());
        feedback_->setEnabled(idle);
        removeRating_->setEnabled(idle&&ratingProfile_==profile_->text().trimmed()&&
            feedback_->currentRow()>=0&&feedback_->currentRow()<feedbackRows_.size());
        collection_->setEnabled(idle);collectionList_->setEnabled(idle);
        const auto path=collection_->text().trimmed();
        const bool loaded=!path.isEmpty()&&path==collectionPath_;
        const auto row=selectedCollection();
        const bool hasRow=loaded&&!row.isEmpty();
        openCollection_->setEnabled(idle&&!path.isEmpty());
        addCollection_->setEnabled(idle&&selected&&(path.isEmpty()||loaded)&&collectionRows_.size()<32);
        removeCollection_->setEnabled(idle&&hasRow);
        editWeights_->setEnabled(idle&&hasRow);
        export_->setEnabled(idle&&loaded&&!collectionRows_.isEmpty()&&!exportName_->text().trimmed().isEmpty());
        renameCollection_->setEnabled(idle&&hasRow&&!renameId_->text().trimmed().isEmpty());
        renderCollection_->setEnabled(idle&&hasRow&&row.value("locales").toArray().contains(QJsonValue(locale_->currentText())));
        stop_->setEnabled(idle||!writing());
        apply_->setEnabled(idle&&selected&&!savedPath_.isEmpty()&&currentDesign()==savedDesign_&&!source_->currentData().toString().isEmpty());
    }
    void refreshSources(){
        const auto chosen=source_->currentData().toString();
        QSignalBlocker blocker(source_);source_->clear();
        source_->addItem("External worker / select TTS source",QString());
        obs_enum_sources([](void* ptr,obs_source_t* s){
            if(suitable(s)&&obs_source_get_uuid(s))
                static_cast<QComboBox*>(ptr)->addItem(QString::fromUtf8(obs_source_get_name(s)),QString::fromUtf8(obs_source_get_uuid(s)));
            return true;
        },source_);
        source_->setCurrentIndex(std::max(0,source_->findData(chosen)));controls();
    }
    void stopAudio(){
        if(player_->state()!=QProcess::NotRunning){
            player_->kill();player_->waitForFinished(300);
        }
        wav_.reset();
    }
    void stop(){
        if(pending_&&writing())return;
        if(pending_)pending_->cancel=true;
        stopAudio();status_->setText("Stopped; an in-flight worker render may finish silently.");
    }
    void request(Op op,const char* route,QJsonObject payload){
        if(pending_)return;
        const auto gen=generation_->currentData().toString();
        std::shared_ptr<obs_source_t> target;
        QString signature;QString assets,designs,preview;
        if(!source_->currentData().toString().isEmpty()){
            auto* selected=obs_get_source_by_uuid(source_->currentData().toString().toUtf8().constData());
            if(!suitable(selected)){if(selected)obs_source_release(selected);status_->setText("Selected source unavailable");return;}
            target={selected,obs_source_release};
            auto* settings=obs_source_get_settings(selected);
            signature=managedRoute(settings);
            assets=QString::fromUtf8(obs_data_get_string(settings,"reader_assets"));
            designs=QString::fromUtf8(obs_data_get_string(settings,"scylla_design_directory"));
            preview=QString::fromUtf8(obs_data_get_string(settings,"scylla_preview_directory"));
            const bool match=!strcmp(obs_data_get_string(settings,"backend"),"scylla")&&
                gen==QString::fromUtf8(obs_data_get_string(settings,"scylla_generation"));
            obs_data_release(settings);
            if(!signature.isEmpty()&&!match){status_->setText("Choose Scylla and the same model generation in the selected source first.");return;}
            if(signature.isEmpty())target.reset();
        }
        const bool addsCandidate=op==Op::CollectionEdit&&payload.value("action").toString()=="add";
        const bool usesCandidate=addsCandidate||op==Op::Audition||op==Op::Save||op==Op::Variations||op==Op::Rate;
        if(usesCandidate&&!rows_.isEmpty()&&signature!=batchRoute_){
            status_->setText("Model route changed · discover compatible candidates again.");return;
        }
        const auto collection=payload.value("collection").toString();
        if((op==Op::CollectionEdit||op==Op::CollectionRender||op==Op::Export)&&!collection.isEmpty()&&
           (collection!=collectionPath_||signature!=collectionRoute_)){
            status_->setText("Reopen the collection on the selected worker before editing or rendering it.");return;
        }
        const char* dir=std::getenv("XDG_RUNTIME_DIR");
        if(!target&&(!dir||!*dir)){status_->setText("Local worker runtime directory unavailable");return;}
        stopAudio();
        operation_=op;pending_=std::make_shared<Reply>();
        auto r=pending_;r->route=signature;auto bytes=QJsonDocument(payload).toJson(QJsonDocument::Compact);
        std::string socket=target?std::string{}:std::string(dir)+(gen=="v4"?"/lll-sound-scylla-v4/speech.sock":"/lll-sound-scylla/speech.sock");
        std::string url=std::string("http://localhost")+route;
        controls();status_->setText(op==Op::Discover?"Rendering discovery candidates…":op==Op::Variations?"Rendering nearby variations…":op==Op::Audition?"Rendering audition…":op==Op::Rate?"Saving new preference snapshot…":op==Op::Review?"Reading preference profile…":op==Op::CollectionReview?"Reading collection…":op==Op::CollectionRender?"Rendering saved voice…":op==Op::CollectionEdit?"Saving collection snapshot…":op==Op::Export?"Exporting static model bundle…":"Saving design…");
        thread_=std::thread([r,bytes,socket,url,target,gen,assets,designs,preview]() mutable {
            int64_t lease=0;
            if(target){
                calldata_t call{};calldata_set_string(&call,"generation",gen.toUtf8().constData());
                calldata_set_string(&call,"assets",assets.toUtf8().constData());
                calldata_set_string(&call,"designs",designs.toUtf8().constData());
                calldata_set_string(&call,"preview",preview.toUtf8().constData());
                if(proc_handler_call(obs_source_get_proc_handler(target.get()),"sound_scylla_route_v1",&call)){
                    lease=calldata_int(&call,"lease");
                    if(auto* path=calldata_string(&call,"socket"))socket=path;
                    if(lease)blog(LOG_INFO,"[Sound/Scylla] SOUND_SCYLLA_DOCK_ROUTE pid=%lld",(long long)calldata_int(&call,"pid"));
                }
                calldata_free(&call);
            }
            // Managed failure never falls back to an external socket.
            if(!socket.empty()&&!r->cancel.load())if(auto* c=curl_easy_init()){
                auto* h=curl_slist_append(nullptr,"Content-Type: application/json");
                curl_easy_setopt(c,CURLOPT_HTTPHEADER,h);curl_easy_setopt(c,CURLOPT_URL,url.c_str());
                curl_easy_setopt(c,CURLOPT_UNIX_SOCKET_PATH,socket.c_str());curl_easy_setopt(c,CURLOPT_PROXY,"");
                curl_easy_setopt(c,CURLOPT_POST,1L);curl_easy_setopt(c,CURLOPT_POSTFIELDS,bytes.constData());
                curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE,long(bytes.size()));
                curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT_MS,1500L);curl_easy_setopt(c,CURLOPT_TIMEOUT_MS,90000L);
                curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
                curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(c,CURLOPT_WRITEDATA,r.get());
                curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progress);
                curl_easy_setopt(c,CURLOPT_XFERINFODATA,r.get());
                r->code=curl_easy_perform(c);curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&r->status);
                curl_slist_free_all(h);curl_easy_cleanup(c);
            }
            if(lease){
                calldata_t call{};calldata_set_int(&call,"lease",lease);
                proc_handler_call(obs_source_get_proc_handler(target.get()),"sound_scylla_release_v1",&call);
                calldata_free(&call);
            }
            r->done.store(true,std::memory_order_release);
        });
    }
    void showMetrics(){
        const int i=candidates_->currentRow();
        if(i<0||i>=rows_.size()){metrics_->clear();controls();return;}
        auto m=rows_[i].toObject().value("metrics").toObject();
        auto pitch=m.value("pitch_hz");
        metrics_->setText(QString("Pitch ~%1 · centroid %2 Hz\n%3 s · voiced %4%\nNeutral style · Descriptive estimates, not quality scores")
            .arg(pitch.isDouble()?QString::number(pitch.toDouble(),'f',1)+" Hz":"unavailable")
            .arg(m.value("centroid_hz").toDouble(),0,'f',1).arg(m.value("duration_s").toDouble(),0,'f',2)
            .arg(100*m.value("voiced_fraction").toDouble(),0,'f',0));
        controls();
    }
    void poll(){
        if(!pending_||!pending_->done.load(std::memory_order_acquire))return;
        thread_.join();auto r=std::move(pending_);
        if(r->cancel){controls();return;}
        if(r->code!=CURLE_OK||r->status!=200){
            status_->setText(r->status==409?"File already exists; choose a new filename.":QString("Local worker request failed (%1). Check worker and options.").arg(r->status));controls();return;
        }
        if(operation_==Op::Audition){
            if(r->bytes.size()<44||!r->bytes.startsWith("RIFF")||r->bytes.mid(8,4)!="WAVE"){
                status_->setText("Invalid audition WAV");controls();return;
            }
            QString executable;
            for(const auto& name:{"paplay","pw-play","aplay"}){
                executable=QStandardPaths::findExecutable(name);if(!executable.isEmpty())break;
            }
            if(executable.isEmpty()){status_->setText("No local WAV player installed");controls();return;}
            wav_=std::make_unique<QTemporaryFile>();
            if(!wav_->open()||wav_->write(r->bytes)!=r->bytes.size()||!wav_->flush()){
                wav_.reset();status_->setText("Cannot create temporary audition");controls();return;
            }
            wav_->close();player_->start(executable,{wav_->fileName()});
            status_->setText("Playing desktop audition (desktop audio capture may include it)");controls();return;
        }
        const auto doc=QJsonDocument::fromJson(r->bytes);
        if(!doc.isObject()){status_->setText("Invalid worker response");controls();return;}
        const auto obj=doc.object();
        if(operation_==Op::Discover||operation_==Op::Variations||operation_==Op::CollectionRender){
            auto next=obj.value("candidates").toArray();
            if(next.isEmpty()||next.size()>6){status_->setText("Invalid discovery response");controls();return;}
            rows_=next;batchRoute_=r->route;batchLocale_=obj.value("language").toString();batchText_=obj.value("text").toString();
            candidates_->clear();savedPath_.clear();savedId_.clear();savedDesign_={};
            for(const auto& v:rows_){
                auto b=v.toObject().value("design").toObject();
                QStringList weights;
                auto ps=b.value("parents").toArray(),ws=b.value("weights").toArray();
                for(int i=0;i<ps.size()&&i<ws.size();++i)
                    weights<<ps[i].toString()+" "+QString::number(100*ws[i].toDouble(),'f',0)+"%";
                if(ps.isEmpty()&&b.contains("a")&&b.contains("b")){
                    const double w=b.value("weight").toDouble();
                    weights<<b.value("a").toString()+" "+QString::number(100*(1-w),'f',0)+"%"
                           <<b.value("b").toString()+" "+QString::number(100*w,'f',0)+"%";
                }
                candidates_->addItem(b.value("name").toString()+"\n"+weights.join(" / "));
            }
            candidates_->setCurrentRow(0);
            if(operation_==Op::CollectionRender){
                savedPath_=obj.value("recipe").toString();savedRoute_=r->route;savedDesign_=currentDesign();
                savedId_=savedDesign_.value("name").toString();
                status_->setText("Saved voice rendered · select Audition or Apply");
            }else status_->setText("Contrast-first order · neutral style · same passage and seed");
        }else if(operation_==Op::Export){
            const auto path=obj.value("bundle").toString();
            if(path.isEmpty()||obj.value("voices").toInt()<15){
                status_->setText("Invalid export response");controls();return;
            }
            status_->setText(QString("Exported %1 voices · %2").arg(obj.value("voices").toInt()).arg(path));
        }else if(operation_==Op::CollectionReview||operation_==Op::CollectionEdit){
            const auto path=obj.value("collection").toString();
            const auto entries=obj.value("entries").toArray();
            if(path.isEmpty()||!obj.value("entries").isArray()||entries.size()>32||
                entries.size()!=obj.value("count").toInt(-1)){
                status_->setText("Invalid collection response");controls();return;
            }
            collection_->setText(path);
            collectionPath_=path;collectionRoute_=r->route;collectionRows_=entries;collectionList_->clear();
            for(const auto& entry:entries){
                const auto e=entry.toObject();
                QStringList langs;
                for(const auto& lang:e.value("locales").toArray())langs<<lang.toString();
                collectionList_->addItem(e.value("design").toObject().value("name").toString()+" · "+langs.join(", "));
            }
            if(!entries.isEmpty())collectionList_->setCurrentRow(0);
            status_->setText(QString(operation_==Op::CollectionEdit?"Collection saved · %1 designs":"Collection opened · %1 designs").arg(entries.size()));
        }else if(operation_==Op::Rate||operation_==Op::Review){
            const auto path=obj.value("profile").toString();
            const auto entries=obj.value("entries").toArray();
            if(path.isEmpty()||!obj.value("entries").isArray()||entries.size()>256||
                entries.size()!=obj.value("count").toInt(-1)){
                status_->setText("Invalid preference response");controls();return;
            }
            profile_->setText(path);
            ratingProfile_=path;feedbackRows_=entries;
            feedback_->clear();
            for(const auto& entry:feedbackRows_){
                const auto e=entry.toObject();
                const auto b=e.value("design").toObject();
                feedback_->addItem(b.value("name").toString()+" · "+e.value("locale").toString()+
                    (e.value("value").toInt()==1?" · Liked":" · Rejected"));
            }
            if(operation_==Op::Rate){
                const int rating=obj.value("rating").toInt();
                status_->setText(QString("%1 · %2 ratings · saved new profile")
                    .arg(rating==1?"Liked":rating==-1?"Rejected":"Rating cleared").arg(entries.size()));
            }else status_->setText(QString("Profile reviewed · %1 ratings").arg(entries.size()));
        }else{
            savedPath_=obj.value("recipe").toString();savedRoute_=r->route;savedId_=obj.value("design").toString();
            savedDesign_=currentDesign();
            status_->setText("Saved "+savedPath_);
        }
        controls();
    }
    void editCollection(QString action){
        const auto name="voices-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".json";
        QJsonObject payload{{"collection",collection_->text().trimmed()},{"name",name},{"action",action}};
        if(action=="add")payload["design"]=currentDesign();
        else{
            payload["id"]=selectedCollection().value("design").toObject().value("name");
            if(action=="rename")payload["new_id"]=renameId_->text().trimmed();
        }
        request(Op::CollectionEdit,"/v1/scylla/collection/edit",payload);
    }
    void submitRating(QJsonObject design,QString locale,int value){
        const auto name="feedback-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".json";
        request(Op::Rate,"/v1/scylla/rate",{{"design",design},{"language",locale},
            {"value",value},{"profile",profile_->text().trimmed()},{"name",name}});
    }
    void rate(int value){
        if(pending_||currentDesign().isEmpty()||auditionStyle_->currentText()!="Neutral")return;
        // Each explicit vote creates a portable immutable snapshot.
        // A unique filename avoids overwriting an existing user profile.
        submitRating(currentDesign(),batchLocale_,value);
    }
    void apply(){
        if(!apply_->isEnabled())return;
        auto* s=obs_get_source_by_uuid(source_->currentData().toString().toUtf8().constData());
        if(!suitable(s)){if(s)obs_source_release(s);refreshSources();status_->setText("Selected source unavailable");return;}
        // Only explicit Apply changes the target's backend/design/locale.
        // Preserve text, expression, speed, relay and all other settings.
        auto* current=obs_source_get_settings(s);
        const auto generation=generation_->currentData().toString();
        const bool mismatch=!strcmp(obs_data_get_string(current,"backend"),"scylla")&&
            QString::fromUtf8(obs_data_get_string(current,"scylla_generation"))!=generation;
        const bool route_mismatch=managedRoute(current)!=savedRoute_;
        obs_data_release(current);
        if(route_mismatch){obs_source_release(s);status_->setText("Saved design belongs to a different model route; save it using the selected source first.");return;}
        if(mismatch){obs_source_release(s);status_->setText("Choose the same model generation in the source properties first.");return;}
        auto* d=obs_data_create();
        obs_data_set_string(d,"scylla_generation",generation.toUtf8().constData());
        obs_data_set_string(d,"backend","scylla");obs_data_set_string(d,"scylla_mode","recipe");
        obs_data_set_string(d,"scylla_recipe",savedPath_.toUtf8().constData());
        obs_data_set_string(d,"scylla_design",savedId_.toUtf8().constData());
        obs_data_set_string(d,"scylla_language",batchLocale_.toUtf8().constData());
        obs_source_update(s,d);obs_data_release(d);obs_source_release(s);
        status_->setText("Applied saved design; source text and expression unchanged.");
    }
public:
    explicit ScyllaPanel(QWidget* parent=nullptr):QWidget(parent){
        auto* outer=new QVBoxLayout(this);outer->setContentsMargins(0,0,0,0);
        auto* scroll=new QScrollArea(this);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);outer->addWidget(scroll);
        auto* content=new QWidget;scroll->setWidget(content);
        auto* v=new QVBoxLayout(content);v->setContentsMargins(6,6,6,6);v->setSpacing(5);
        auto* form=new QFormLayout;v->addLayout(form);
        generation_=new QComboBox;generation_->setObjectName("scylla_generation");
        generation_->addItem("V2 (dynamic voices)","v2");generation_->addItem("V4 (measured delivery)","v4");
        form->addRow("Model generation",generation_);
        locale_=new QComboBox;locale_->addItems({"en_us","en_gb","fr","de","es","it","vi"});form->addRow("Locale",locale_);
        parents_=new QComboBox;parents_->addItems({"2","3","4"});parents_->setCurrentIndex(1);form->addRow("Parents",parents_);
        count_=new QSpinBox;count_->setRange(1,6);count_->setValue(4);count_->setObjectName("scylla_count");form->addRow("Candidates",count_);
        seed_=new QSpinBox;seed_->setRange(0,2147483647);seed_->setValue(5);form->addRow("Discovery seed",seed_);
        mode_=new QComboBox;mode_->addItems({"Familiar","Exploratory","Balanced"});mode_->setCurrentIndex(1);form->addRow("Explore",mode_);
        auto* profileRow=new QWidget;auto* profileLayout=new QHBoxLayout(profileRow);profileLayout->setContentsMargins(0,0,0,0);
        profile_=new QLineEdit;profile_->setObjectName("scylla_profile");profile_->setPlaceholderText("Optional profile JSON");profileLayout->addWidget(profile_,1);
        auto* browse=new QPushButton("…");browse->setToolTip("Choose a saved Voice Studio preference profile");profileLayout->addWidget(browse);
        connect(browse,&QPushButton::clicked,this,[this]{
            if(pending_)return;
            char* path=obs_module_config_path("scylla-designs");
            QString dir=QString::fromUtf8(path?path:"");bfree(path);
            const auto chosen=QFileDialog::getOpenFileName(this,"Preference profile",dir,"JSON (*.json)");
            if(!chosen.isEmpty())profile_->setText(chosen);
        });
        form->addRow("Guidance",profileRow);
        text_=new QPlainTextEdit("Hello there. I have something wonderful to tell you.");text_->setFixedHeight(65);v->addWidget(text_);
        auto button=[&](QLayout* l,const char* id,const char* label,auto fn){
            auto* b=new QPushButton(label);b->setObjectName(id);l->addWidget(b);connect(b,&QPushButton::clicked,this,fn);return b;
        };
        discover_=button(v,"scylla_discover","Discover voices",[this]{
            QJsonObject p{{"language",locale_->currentText()},{"text",text_->toPlainText()},{"count",count_->value()},
                          {"parent_count",parents_->currentText().toInt()},{"seed",seed_->value()},
                          {"alpha",mode_->currentIndex()==0?.25:mode_->currentIndex()==1?1.:4.}};
            if(!profile_->text().trimmed().isEmpty())p["profile"]=profile_->text().trimmed();
            request(Op::Discover,"/v1/scylla/discover",p);
        });
        candidates_=new QListWidget;candidates_->setObjectName("scylla_candidates");candidates_->setMinimumHeight(94);v->addWidget(candidates_,1);
        metrics_=new QLabel;metrics_->setObjectName("scylla_metrics");metrics_->setWordWrap(true);v->addWidget(metrics_);
        connect(candidates_,&QListWidget::currentRowChanged,this,[this]{showMetrics();});
        auto* styleRow=new QFormLayout;v->addLayout(styleRow);
        auditionStyle_=new QComboBox;auditionStyle_->setObjectName("scylla_audition_style");
        auditionStyle_->addItems({"Neutral","Soft","Assertive","Warm","Bright","Lower pitch","Higher pitch"});
        auditionStyle_->setToolTip("Audition only. Discovery metrics and preference ratings use neutral style; applying a design preserves the target source expression.");
        styleRow->addRow("Audition expression",auditionStyle_);
        auto* play=new QHBoxLayout;v->addLayout(play);
        audition_=button(play,"scylla_audition","Audition",[this]{
            QJsonObject payload{{"design",currentDesign()},{"language",batchLocale_},{"text",batchText_}};
            // Omit Neutral for compatibility with older local workers.
            if(auditionStyle_->currentText()!="Neutral")payload["style"]=auditionStyle_->currentText();
            request(Op::Audition,"/v1/scylla/audition",payload);
        });
        stop_=button(play,"scylla_stop","Stop",[this]{stop();});
        auto* ratingHint=new QLabel("Voice ratings: neutral expression only");ratingHint->setWordWrap(true);v->addWidget(ratingHint);
        auto* votes=new QHBoxLayout;v->addLayout(votes);
        like_=button(votes,"scylla_like","Like",[this]{rate(1);});
        reject_=button(votes,"scylla_reject","Reject",[this]{rate(-1);});
        clear_=button(votes,"scylla_clear","Clear rating",[this]{rate(0);});
        review_=button(v,"scylla_review","Review saved profile",[this]{
            request(Op::Review,"/v1/scylla/profile",{{"profile",profile_->text().trimmed()}});
        });
        feedback_=new QListWidget;feedback_->setObjectName("scylla_feedback");
        feedback_->setMaximumHeight(100);v->addWidget(feedback_);
        removeRating_=button(v,"scylla_remove_rating","Remove selected saved rating",[this]{
            if(!removeRating_->isEnabled())return;
            const auto e=feedbackRows_[feedback_->currentRow()].toObject();
            submitRating(e.value("design").toObject(),e.value("locale").toString(),0);
        });
        auto* nearby=new QHBoxLayout;v->addLayout(nearby);
        radius_=new QSpinBox;radius_->setObjectName("scylla_radius");radius_->setRange(0,100);radius_->setValue(20);radius_->setSuffix(" %");
        nearby->addWidget(radius_);
        vary_=button(nearby,"scylla_vary","Explore variations",[this]{
            request(Op::Variations,"/v1/scylla/variations",{{"design",currentDesign()},{"language",batchLocale_},
                {"text",batchText_},{"count",count_->value()},{"seed",seed_->value()},{"radius",radius_->value()/100.}});
        });
        filename_=new QLineEdit("favorite.json");filename_->setObjectName("scylla_filename");v->addWidget(filename_);
        save_=button(v,"scylla_save","Save selected design",[this]{request(Op::Save,"/v1/scylla/save",{{"design",currentDesign()},{"name",filename_->text()}});});
        auto* collectionRow=new QHBoxLayout;v->addLayout(collectionRow);
        collection_=new QLineEdit;collection_->setObjectName("scylla_collection");
        collection_->setPlaceholderText("Voice collection JSON (blank = new)");collectionRow->addWidget(collection_,1);
        button(collectionRow,"scylla_collection_browse","…",[this]{
            if(pending_)return;
            char* path=obs_module_config_path("scylla-designs");
            QString dir=QString::fromUtf8(path?path:"");bfree(path);
            const auto chosen=QFileDialog::getOpenFileName(this,"Voice collection",dir,"JSON (*.json)");
            if(!chosen.isEmpty())collection_->setText(chosen);
        });
        openCollection_=button(v,"scylla_collection_open","Open collection",[this]{
            request(Op::CollectionReview,"/v1/scylla/collection",{{"collection",collection_->text().trimmed()}});
        });
        collectionList_=new QListWidget;collectionList_->setObjectName("scylla_collection_list");
        collectionList_->setMaximumHeight(110);v->addWidget(collectionList_);
        auto* collectionActions=new QHBoxLayout;v->addLayout(collectionActions);
        addCollection_=button(collectionActions,"scylla_collection_add","Add candidate",[this]{editCollection("add");});
        removeCollection_=button(collectionActions,"scylla_collection_remove","Remove selected",[this]{editCollection("remove");});
        auto* renameRow=new QHBoxLayout;v->addLayout(renameRow);
        renameId_=new QLineEdit;renameId_->setObjectName("scylla_collection_id");renameId_->setPlaceholderText("New design ID");renameRow->addWidget(renameId_,1);
        renameCollection_=button(renameRow,"scylla_collection_rename","Rename",[this]{editCollection("rename");});
        editWeights_=button(v,"scylla_collection_weights","Edit saved voice weights…",[this]{
            if(!editWeights_->isEnabled())return;
            const auto old=selectedCollection().value("design").toObject();
            ScyllaDesignEditor dialog(old,this);
            if(dialog.exec()!=QDialog::Accepted)return;
            const auto name="voices-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".json";
            request(Op::CollectionEdit,"/v1/scylla/collection/edit",{{"collection",collectionPath_},
                {"name",name},{"action","replace"},{"id",old.value("name")},{"design",dialog.design()}});
        });
        renderCollection_=button(v,"scylla_collection_render","Render selected saved voice",[this]{
            request(Op::CollectionRender,"/v1/scylla/collection/render",{{"collection",collection_->text().trimmed()},
                {"id",selectedCollection().value("design").toObject().value("name")},{"language",locale_->currentText()},{"text",text_->toPlainText()}});
        });
        auto* exportRow=new QHBoxLayout;v->addLayout(exportRow);
        exportName_=new QLineEdit;exportName_->setObjectName("scylla_export_name");
        exportName_->setPlaceholderText("New bundle directory name");exportRow->addWidget(exportName_,1);
        export_=button(exportRow,"scylla_export","Export static bundle",[this]{
            if(!export_->isEnabled())return;
            request(Op::Export,"/v1/scylla/collection/export",{{"collection",collectionPath_},
                {"name",exportName_->text().trimmed()}});
        });
        export_->setToolTip("Exports all trained voices plus this collection to a new local model directory. Uses disk space; does not modify the OBS source.");
        auto* target=new QHBoxLayout;v->addLayout(target);source_=new QComboBox;source_->setObjectName("scylla_target");source_->setToolTip("Select a configured Scylla source to share its managed local runtime. No selection uses the legacy external worker.");target->addWidget(source_,1);
        refresh_=button(target,"scylla_refresh","Refresh",[this]{refreshSources();});
        connect(source_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{controls();});
        apply_=button(v,"scylla_apply","Apply saved design to source",[this]{apply();});
        status_=new QLabel("Ready · local Scylla worker required");status_->setObjectName("scylla_status");status_->setTextFormat(Qt::PlainText);status_->setWordWrap(true);v->addWidget(status_);
        player_=new QProcess(this);
        connect(player_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError){status_->setText("Local audio player failed");});
        connect(player_,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this](int code,QProcess::ExitStatus){wav_.reset();status_->setText(code==0?"Audition finished":"Audition stopped or failed");});
        timer_=new QTimer(this);timer_->setInterval(50);connect(timer_,&QTimer::timeout,this,[this]{poll();});timer_->start();
        connect(feedback_,&QListWidget::currentRowChanged,this,[this]{controls();});
        connect(profile_,&QLineEdit::textChanged,this,[this]{
            ratingProfile_.clear();feedbackRows_=QJsonArray();feedback_->clear();controls();
        });
        connect(collection_,&QLineEdit::textChanged,this,[this]{
            collectionPath_.clear();collectionRoute_.clear();collectionRows_=QJsonArray();collectionList_->clear();controls();
        });
        connect(collectionList_,&QListWidget::currentRowChanged,this,[this]{controls();});
        connect(renameId_,&QLineEdit::textChanged,this,[this]{controls();});
        connect(exportName_,&QLineEdit::textChanged,this,[this]{controls();});
        connect(locale_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{controls();});
        connect(auditionStyle_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{controls();});
        connect(generation_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{
            stopAudio();rows_=QJsonArray();savedPath_.clear();savedId_.clear();savedDesign_={};batchLocale_.clear();batchText_.clear();
            candidates_->clear();profile_->clear();collection_->clear();ratingProfile_.clear();feedbackRows_=QJsonArray();feedback_->clear();
            collectionPath_.clear();collectionRoute_.clear();collectionRows_=QJsonArray();collectionList_->clear();
            status_->setText("Model generation changed · discover or open a compatible collection.");controls();
        });
        refreshSources();controls();
    }
    ~ScyllaPanel()override{
        timer_->stop();
        if(pending_)pending_->cancel=true;
        if(thread_.joinable())thread_.join();
        stopAudio();
    }
};
