#include "ui/scylla_panel.hpp"
#include <obs-module.h>
#include <QApplication>
#include <QTest>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <functional>
#include <cstdio>
#include <signal.h>
#include <cerrno>
static obs_module_t* loadedModule=nullptr;
extern "C" obs_module_t* obs_current_module(){return loadedModule;}
static bool waitFor(std::function<bool()> fn,int ms){
    QElapsedTimer t;t.start();
    while(t.elapsed()<ms){if(fn())return true;QTest::qWait(25);}
    return fn();
}
static QString setting(obs_source_t* s,const char* key){
    auto* d=obs_source_get_settings(s);auto v=QString::fromUtf8(obs_data_get_string(d,key));obs_data_release(d);return v;
}
int main(int argc,char** argv){
    QApplication app(argc,argv);
    if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 3;
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
    v.base_width=v.output_width=320;v.base_height=v.output_height=240;v.output_format=VIDEO_FORMAT_RGBA;
    v.colorspace=VIDEO_CS_DEFAULT;v.range=VIDEO_RANGE_DEFAULT;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
    obs_module_t* m=nullptr;
    if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
    loadedModule=m;
    const char* managed=std::getenv("SOUND_TEST_MANAGED_READER_ASSETS");
    const char* selectedGen=std::getenv("SOUND_SCYLLA_TEST_V4")?"v4":"v2";
    auto config=[&](obs_data_t* cfg){
        if(managed){
            obs_data_set_string(cfg,"reader_assets",managed);
            obs_data_set_string(cfg,"scylla_generation",selectedGen);
            obs_data_set_string(cfg,"scylla_design_directory",std::getenv("SOUND_TEST_SCYLLA_DESIGNS"));
            obs_data_set_string(cfg,"scylla_preview_directory",std::getenv("SOUND_TEST_SCYLLA_SCRATCH"));
        }
    };
    auto readerPid=[](obs_source_t* src){
        calldata_t call{};proc_handler_call(obs_source_get_proc_handler(src),"sound_tts_reader_status_v1",&call);
        auto pid=calldata_int(&call,"pid");calldata_free(&call);return pid;
    };
    int64_t managedPid=0;
    auto* d=obs_data_create();config(d);obs_data_set_string(d,"backend","scylla");obs_data_set_string(d,"text","Keep this text.");
    obs_data_set_string(d,"scylla_style","Warm");
    auto* a=obs_source_create("lll.sound.tts_source","Explorer target",d,nullptr);obs_data_release(d);
    d=obs_data_create();config(d);obs_data_set_string(d,"backend","scylla");obs_data_set_string(d,"text","Other source.");
    auto* b=obs_source_create("lll.sound.tts_source","Other target",d,nullptr);obs_data_release(d);
    if(!a||!b)return 5;
    bool ok=false;
    {
        ScyllaPanel panel;panel.resize(350,700);panel.show();
        auto* discover=panel.findChild<QPushButton*>("scylla_discover");
        auto* list=panel.findChild<QListWidget*>("scylla_candidates");
        auto* count=panel.findChild<QSpinBox*>("scylla_count");
        auto* metrics=panel.findChild<QLabel*>("scylla_metrics");
        auto* status=panel.findChild<QLabel*>("scylla_status");
        auto* save=panel.findChild<QPushButton*>("scylla_save");
        auto* file=panel.findChild<QLineEdit*>("scylla_filename");
        auto* target=panel.findChild<QComboBox*>("scylla_target");
        auto* apply=panel.findChild<QPushButton*>("scylla_apply");
        auto* audition=panel.findChild<QPushButton*>("scylla_audition");
        auto* stop=panel.findChild<QPushButton*>("scylla_stop");
        if(!discover||!list||!count||!metrics||!status||!save||!file||!target||!apply||!audition||!stop)return 6;
        if(managed){
            auto* generation=panel.findChild<QComboBox*>("scylla_generation");
            generation->setCurrentIndex(generation->findData(selectedGen));
            target->setCurrentIndex(target->findData(QString::fromUtf8(obs_source_get_uuid(a))));
            bool shared=waitFor([&]{return readerPid(a)>0&&readerPid(a)==readerPid(b);},10000);
            managedPid=readerPid(a);
            count->setValue(1);discover->click();
            const bool async=!discover->isEnabled();
            bool rendered=waitFor([&]{return discover->isEnabled()&&list->count()==1;},60000);
            audition->click();bool played=waitFor([&]{return status->text()=="Audition finished";},30000);
            QFile wav(QString::fromLocal8Bit(argv[3])+"/audition.wav");
            played=played&&wav.open(QIODevice::ReadOnly)&&wav.size()>44&&wav.read(4)=="RIFF";
            file->setText("managed-favorite.json");save->click();
            bool saved=waitFor([&]{return status->text().startsWith("Saved ");},5000);
            apply->click();
            const bool applied=setting(a,"scylla_mode")=="recipe"&&setting(a,"text")=="Keep this text."&&
                setting(a,"scylla_style")=="Warm"&&setting(b,"scylla_mode")=="trained";
            const bool same=readerPid(a)==managedPid&&readerPid(b)==managedPid;
            generation->setCurrentIndex(generation->findData(strcmp(selectedGen,"v4")==0?"v2":"v4"));
            discover->click();
            const bool mismatch=status->text().contains("same model generation")&&list->count()==0;
            printf("SCYLLA_DOCK_MANAGED pid=%lld shared=%d async=%d rendered=%d playback=%d saved=%d applied=%d same=%d mismatch=%d\n",
                (long long)managedPid,shared,async,rendered,played,saved,applied,same,mismatch);
            ok=shared&&async&&rendered&&played&&saved&&applied&&same&&mismatch;
        }else if(std::getenv("SOUND_SCYLLA_TEST_V4")){
            auto* generation=panel.findChild<QComboBox*>("scylla_generation");
            if(!generation)return 12;
            generation->setCurrentIndex(generation->findData("v4"));
            count->setValue(1);discover->click();
            bool pass=!generation->isEnabled()&&waitFor([&]{return discover->isEnabled()&&list->count()==1;},45000);
            audition->click();pass=pass&&waitFor([&]{return status->text()=="Audition finished";},20000);
            QFile wav(QString::fromLocal8Bit(argv[3])+"/audition.wav");
            pass=pass&&wav.open(QIODevice::ReadOnly)&&wav.size()>44&&wav.read(4)=="RIFF";
            file->setText("v4-favorite.json");save->click();
            pass=pass&&waitFor([&]{return status->text().startsWith("Saved ");},5000);
            target->setCurrentIndex(target->findData(QString::fromUtf8(obs_source_get_uuid(a))));
            apply->click();
            pass=pass&&status->text().contains("same model generation")&&setting(a,"scylla_mode")=="trained";
            auto* settings=obs_source_get_settings(a);obs_data_set_string(settings,"scylla_generation","v4");
            obs_source_update(a,settings);obs_data_release(settings);
            apply->click();
            pass=pass&&setting(a,"scylla_mode")=="recipe"&&setting(a,"scylla_generation")=="v4"&&
                setting(a,"scylla_style")=="Warm"&&setting(b,"scylla_mode")=="trained";
            generation->setCurrentIndex(generation->findData("v2"));
            pass=pass&&list->count()==0&&!apply->isEnabled()&&!audition->isEnabled();
            printf("SCYLLA_DOCK_V4_GENERATION=%d\n",pass);
            ok=pass;
        }else{
        count->setValue(3);discover->click();
        bool asynchronous=!discover->isEnabled()&&list->count()==0;
        bool rendered=waitFor([&]{return discover->isEnabled()&&list->count()==3;},45000);
        bool measured=metrics->text().contains("centroid")&&metrics->text().contains("not quality scores");
        bool isolated=setting(a,"scylla_mode")=="trained"&&setting(b,"scylla_mode")=="trained";
        // Test playback boundary with an isolated player shim that copies the
        // actual WAV for validation. No surprise audible output.
        audition->click();
        bool playback=waitFor([&]{return status->text()=="Audition finished";},20000);
        QFile pcm(QString::fromLocal8Bit(argv[3])+"/audition.wav");
        playback=playback&&pcm.open(QIODevice::ReadOnly)&&pcm.size()>44&&pcm.read(4)=="RIFF";
        // Expressive audition must use the same real player boundary, keep
        // neutral metrics/ratings separate, and never mutate a source.
        auto* style=panel.findChild<QComboBox*>("scylla_audition_style");
        auto* vote=panel.findChild<QPushButton*>("scylla_like");
        if(!style||!vote){printf("SCYLLA_DOCK_STYLE_MISSING\n");return 11;}
        pcm.seek(0);const auto neutralWav=pcm.readAll();pcm.close();
        const auto neutralMetrics=metrics->text();
        style->setCurrentText("Lower pitch");
        bool expressive=!vote->isEnabled()&&style->currentText()=="Lower pitch";
        audition->click();
        expressive=expressive&&waitFor([&]{return status->text()=="Audition finished";},20000);
        expressive=expressive&&pcm.open(QIODevice::ReadOnly)&&pcm.readAll()!=neutralWav;
        pcm.close();
        expressive=expressive&&metrics->text()==neutralMetrics&&setting(a,"scylla_style")=="Warm"&&setting(a,"scylla_mode")=="trained";
        style->setCurrentText("Neutral");
        expressive=expressive&&vote->isEnabled();
        audition->click();
        expressive=expressive&&waitFor([&]{return status->text()=="Audition finished";},20000);
        expressive=expressive&&pcm.open(QIODevice::ReadOnly)&&pcm.readAll()==neutralWav;
        pcm.close();
        printf("SCYLLA_DOCK_EXPRESSIVE_AUDITION=%d\n",expressive);
        file->setText("dock-favorite.json");save->click();
        bool saved=waitFor([&]{return status->text().startsWith("Saved ");},5000);
        target->setCurrentIndex(target->findData(QString::fromUtf8(obs_source_get_uuid(a))));
        bool ready=apply->isEnabled();apply->click();
        bool applied=setting(a,"scylla_mode")=="recipe"&&setting(a,"scylla_recipe").endsWith("dock-favorite.json")&&
            !setting(a,"scylla_design").isEmpty()&&setting(a,"scylla_language")=="en_us"&&
            setting(a,"scylla_style")=="Warm"&&setting(a,"text")=="Keep this text."&&setting(b,"scylla_mode")=="trained";
        save->click();
        bool exclusive=waitFor([&]{return status->text().contains("already exists");},5000);
        auto* like=panel.findChild<QPushButton*>("scylla_like");
        auto* reject=panel.findChild<QPushButton*>("scylla_reject");
        auto* clear=panel.findChild<QPushButton*>("scylla_clear");
        auto* profile=panel.findChild<QLineEdit*>("scylla_profile");
        auto* vary=panel.findChild<QPushButton*>("scylla_vary");
        if(!like||!reject||!clear||!profile||!vary)return 7;
        like->click();
        bool rated=waitFor([&]{return status->text().startsWith("Liked");},10000);
        const auto firstProfile=profile->text();
        rated=rated&&QFileInfo::exists(firstProfile);
        reject->click();
        rated=rated&&waitFor([&]{return status->text().startsWith("Rejected");},10000)&&profile->text()!=firstProfile&&QFileInfo::exists(firstProfile);
        clear->click();
        rated=rated&&waitFor([&]{return status->text().contains("0 ratings");},10000);
        auto* review=panel.findChild<QPushButton*>("scylla_review");
        auto* history=panel.findChild<QListWidget*>("scylla_feedback");
        auto* removeRating=panel.findChild<QPushButton*>("scylla_remove_rating");
        if(!review||!history||!removeRating)return 8;
        profile->setText(firstProfile);
        review->click();
        bool reviewed=waitFor([&]{return status->text().startsWith("Profile reviewed")&&history->count()==1;},10000);
        reviewed=reviewed&&history->item(0)->text().contains("Liked");
        history->setCurrentRow(0);
        // Switching paths invalidates historical selections; no stale deletion.
        profile->clear();
        reviewed=reviewed&&!removeRating->isEnabled()&&history->count()==0;
        profile->setText(firstProfile);review->click();
        reviewed=reviewed&&waitFor([&]{return history->count()==1;},10000);
        history->setCurrentRow(0);removeRating->click();
        reviewed=reviewed&&waitFor([&]{return status->text().contains("0 ratings")&&history->count()==0;},10000)
            &&profile->text()!=firstProfile&&QFileInfo::exists(firstProfile);
        printf("SCYLLA_DOCK_PROFILE_REVIEW=%d\n",reviewed);
        vary->click();
        bool nearby=waitFor([&]{return discover->isEnabled()&&list->count()==3&&list->item(0)->text().contains("-v");},45000);
        printf("SCYLLA_DOCK_FEEDBACK=%d VARIATIONS=%d\n",rated,nearby);
        auto* collection=panel.findChild<QLineEdit*>("scylla_collection");
        auto* open=panel.findChild<QPushButton*>("scylla_collection_open");
        auto* book=panel.findChild<QListWidget*>("scylla_collection_list");
        auto* add=panel.findChild<QPushButton*>("scylla_collection_add");
        auto* remove=panel.findChild<QPushButton*>("scylla_collection_remove");
        auto* rename=panel.findChild<QPushButton*>("scylla_collection_rename");
        auto* newId=panel.findChild<QLineEdit*>("scylla_collection_id");
        auto* renderSaved=panel.findChild<QPushButton*>("scylla_collection_render");
        if(!collection||!open||!book||!add||!remove||!rename||!newId||!renderSaved)return 9;
        add->click();
        bool collectionOk=waitFor([&]{return status->text().startsWith("Collection saved")&&book->count()==1;},10000);
        const auto firstBook=collection->text();
        list->setCurrentRow(1);add->click();
        collectionOk=collectionOk&&waitFor([&]{return book->count()==2;},10000)&&QFileInfo::exists(firstBook);
        collection->setText(firstBook);
        collectionOk=collectionOk&&book->count()==0&&!remove->isEnabled()&&!add->isEnabled();
        open->click();
        collectionOk=collectionOk&&waitFor([&]{return book->count()==1;},10000);
        book->setCurrentRow(0);newId->setText("native-favorite");rename->click();
        collectionOk=collectionOk&&waitFor([&]{return book->count()==1&&book->item(0)->text().startsWith("native-favorite");},10000);
        // Legacy recipes retain their exact scalar values on an unchanged edit.
        QJsonObject legacy{{"name","legacy"},{"a","scylla"},{"b","gwen"},{"weight",.37},{"prosody",.82}};
        ScyllaDesignEditor unchanged(legacy,&panel);
        unchanged.accept();
        bool editorContract=unchanged.result()==QDialog::Accepted&&unchanged.design()==legacy;
        ScyllaDesignEditor independent(legacy,&panel);
        independent.findChild<QComboBox*>("scylla_edit_count")->setCurrentText("4");
        independent.findChild<QCheckBox*>("scylla_edit_override_1")->setChecked(true);
        for(int i=0;i<4;++i)
            independent.findChild<QLineEdit*>(QString("scylla_edit_weight_1_%1").arg(i))->setText(i==3?"1":"0");
        independent.accept();
        editorContract=editorContract&&independent.result()==QDialog::Accepted&&
            independent.design().value("parents").toArray().size()==4&&
            independent.design().value("identity").toArray()==QJsonArray{0.,0.,0.,1.}&&
            !independent.design().contains("vocoder");
        printf("SCYLLA_DOCK_EDITOR_CONTRACT=%d\n",editorContract);
        collectionOk=collectionOk&&editorContract;
        auto* editWeights=panel.findChild<QPushButton*>("scylla_collection_weights");
        if(!editWeights)return 10;
        const auto originalWeightBook=collection->text();
        bool editorChecked=false;
        QTimer::singleShot(0,&panel,[&]{
            auto* editor=dynamic_cast<ScyllaDesignEditor*>(QApplication::activeModalWidget());
            // No Q_OBJECT is needed; use the QDialog base in the actual lookup.
            if(!editor)return;
            auto* first=editor->findChild<QLineEdit*>("scylla_edit_weight_0_0");
            auto* second=editor->findChild<QLineEdit*>("scylla_edit_weight_0_1");
            auto* third=editor->findChild<QLineEdit*>("scylla_edit_weight_0_2");
            if(!first||!second||!third){editor->reject();return;}
            first->setText("0");second->setText("0");third->setText("0");
            editor->accept();
            bool refused=editor->result()!=QDialog::Accepted;
            first->setText("2");second->setText("3");third->setText("5");
            editor->accept();
            editorChecked=refused&&editor->result()==QDialog::Accepted;
        });
        editWeights->click();
        bool weightEdit=editorChecked&&waitFor([&]{return status->text().startsWith("Collection saved")&&collection->text()!=originalWeightBook;},10000)&&QFileInfo::exists(originalWeightBook);
        QFile recipe(collection->text());
        if(recipe.open(QIODevice::ReadOnly)){
            auto w=QJsonDocument::fromJson(recipe.readAll()).object().value("blends").toArray()[0].toObject().value("weights").toArray();
            weightEdit=weightEdit&&w==QJsonArray{.2,.3,.5};
        }else weightEdit=false;
        printf("SCYLLA_DOCK_WEIGHT_EDIT=%d\n",weightEdit);
        collectionOk=collectionOk&&weightEdit;
        book->setCurrentRow(0);renderSaved->click();
        collectionOk=collectionOk&&waitFor([&]{return list->count()==1&&status->text().startsWith("Saved voice rendered");},20000);
        collectionOk=collectionOk&&apply->isEnabled()&&list->item(0)->text().startsWith("native-favorite");
        audition->click();collectionOk=collectionOk&&waitFor([&]{return status->text()=="Audition finished";},20000);
        apply->click();
        collectionOk=collectionOk&&setting(a,"scylla_design")=="native-favorite"&&setting(a,"text")=="Keep this text."&&setting(b,"scylla_mode")=="trained";
        auto* exportName=panel.findChild<QLineEdit*>("scylla_export_name");
        auto* exportButton=panel.findChild<QPushButton*>("scylla_export");
        if(!exportName||!exportButton)return 11;
        exportName->setText("dock-export");
        bool exported=exportButton->isEnabled();
        exportButton->click();
        exported=exported&&waitFor([&]{return status->text().startsWith("Exported 15 voices");},60000);
        const auto exportDir=QFileInfo(collection->text()).absolutePath()+"/exports/dock-export";
        exported=exported&&QFileInfo::exists(exportDir+"/manifest.json")&&QFileInfo::exists(exportDir+"/voice_blends.json")&&
            setting(a,"scylla_design")=="native-favorite";
        exportButton->click();
        exported=exported&&waitFor([&]{return status->text().contains("already exists");},10000);
        printf("SCYLLA_DOCK_EXPORT=%d\n",exported);
        collectionOk=collectionOk&&exported;
        const auto renamedBook=collection->text();
        remove->click();
        collectionOk=collectionOk&&waitFor([&]{return book->count()==0&&status->text().startsWith("Collection saved");},10000)
            &&QFileInfo::exists(renamedBook)&&setting(a,"scylla_design")=="native-favorite";
        printf("SCYLLA_DOCK_COLLECTION=%d\n",collectionOk);
        discover->click();
        collectionOk=collectionOk&&waitFor([&]{return discover->isEnabled()&&list->count()==3;},45000);
        // Stop stale render without changing the current candidate list.
        discover->click();stop->click();
        bool cancelled=waitFor([&]{return discover->isEnabled();},10000)&&list->count()==3&&status->text().startsWith("Stopped");
        printf("SCYLLA_DOCK async=%d rendered=%d metrics=%d isolated=%d playback=%d saved=%d ready=%d applied=%d exclusive=%d cancelled=%d status=%s\n",
            asynchronous,rendered,measured,isolated,playback,saved,ready,applied,exclusive,cancelled,status->text().toUtf8().constData());
        ok=asynchronous&&rendered&&measured&&isolated&&playback&&expressive&&saved&&ready&&applied&&exclusive&&cancelled&&rated&&nearby&&reviewed&&collectionOk;
        }
    }
    obs_source_release(a);obs_source_release(b);obs_wait_for_destroy_queue();
    if(managed){
        const bool reaped=managedPid>0&&kill(pid_t(managedPid),0)==-1&&errno==ESRCH;
        printf("SCYLLA_DOCK_MANAGED_REAPED=%d\n",reaped);ok &= reaped;
    }
    obs_shutdown();
    printf("SCYLLA_DOCK_PASS=%d\n",ok);
    return ok?0:1;
}
