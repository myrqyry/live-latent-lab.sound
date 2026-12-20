// Drive the real Scylla panel against a socket fixture and two OBS source routes.
#include "ui/scylla_panel.hpp"
#include <obs-module.h>
#include <QApplication>
#include <QElapsedTimer>
#include <QTest>
#include <cstdio>
#include <stdexcept>
#include <string>

extern "C" obs_module_t* obs_current_module(){return nullptr;}
namespace {
std::string fixtureSocket;
const char* name(void*){return "Collection route fixture";}
void* create(obs_data_t*,obs_source_t* source){
    auto* handler=obs_source_get_proc_handler(source);
    proc_handler_add(handler,"void sound_scylla_route_v1(out string socket)",
        [](void*,calldata_t*call){calldata_set_string(call,"socket",fixtureSocket.c_str());},source);
    return source;
}
void destroy(void*){}
obs_source_t* source(const char* label,const char* route){
    auto*settings=obs_data_create();
    obs_data_set_string(settings,"reader_assets",route);
    obs_data_set_string(settings,"scylla_generation","v2");
    obs_data_set_string(settings,"backend","scylla");
    auto*s=obs_source_create("lll.sound.tts_source",label,settings,nullptr);
    obs_data_release(settings);return s;
}
void require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
bool wait(QLabel* status,const QString& prefix){
    QElapsedTimer elapsed;elapsed.start();
    while(elapsed.elapsed()<4000){
        if(status->text().startsWith(prefix))return true;
        QTest::qWait(20);
    }
    qWarning("Expected %s, got %s",qPrintable(prefix),qPrintable(status->text()));
    return false;
}
}
int main(int argc,char**argv){
    QApplication app(argc,argv);
    if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_audio_info audio{};
    audio.samples_per_sec=48000;audio.speakers=SPEAKERS_STEREO;
    obs_video_info video{};
    video.graphics_module="libobs-opengl";video.fps_num=30;video.fps_den=1;
    video.base_width=video.output_width=320;video.base_height=video.output_height=240;
    video.output_format=VIDEO_FORMAT_RGBA;video.scale_type=OBS_SCALE_DISABLE;
    if(!obs_reset_audio(&audio)||obs_reset_video(&video)!=OBS_VIDEO_SUCCESS){
        obs_shutdown();
        return 2;
    }
    fixtureSocket=argv[1];
    obs_source_info info{};
    info.id="lll.sound.tts_source";info.type=OBS_SOURCE_TYPE_INPUT;
    info.output_flags=OBS_SOURCE_AUDIO;info.get_name=name;info.create=create;info.destroy=destroy;
    obs_register_source(&info);
    auto*a=source("Route A","/fixture-a"),*b=source("Route B","/fixture-b");
    int result=0;
    try{
        require(a&&b,"sources");
        ScyllaPanel panel;
        auto* target=panel.findChild<QComboBox*>("scylla_target");
        auto* status=panel.findChild<QLabel*>("scylla_status");
        auto* collection=panel.findChild<QLineEdit*>("scylla_collection");
        auto* renameId=panel.findChild<QLineEdit*>("scylla_collection_id");
        auto click=[&](const char* key){
            auto* button=panel.findChild<QPushButton*>(key);
            require(button&&button->isEnabled(),key);
            button->click();
        };
        auto select=[&](obs_source_t* s){
            const auto index=target->findData(QString::fromUtf8(obs_source_get_uuid(s)));
            require(index>0,"route missing");target->setCurrentIndex(index);
        };
        select(a);click("scylla_discover");
        require(wait(status,"Contrast-first"),"discovery on route A");
        select(b);collection->setText("collection.json");click("scylla_collection_open");
        require(wait(status,"Collection opened"),"open on route B");
        renameId->setText("renamed");click("scylla_collection_rename");
        require(wait(status,"Collection saved"),"rename on collection route B with candidates from A");
        click("scylla_collection_add");
        require(status->text().startsWith("Model route changed"),"candidate add must stay on route A");
        select(a);click("scylla_collection_remove");
        require(status->text().startsWith("Reopen the collection"),"stale collection must not mutate on A");
        click("scylla_collection_open");require(wait(status,"Collection opened"),"reopen on A");
        click("scylla_collection_remove");require(wait(status,"Collection saved"),"remove on rebound route");
        std::puts("SCYLLA_COLLECTION_ROUTE_PASS");
    }catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());result=1;}
    if(a)obs_source_release(a);
    if(b)obs_source_release(b);
    obs_shutdown();
    return result;
}
