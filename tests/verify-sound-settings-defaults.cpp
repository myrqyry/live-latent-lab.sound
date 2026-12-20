// Exercise the real settings page registered by the actual staged OBS module.
// The dialog shell supplies the same named controls as native OBS Settings.
#include <obs.h>
#include <obs-module.h>
#include <util/bmem.h>
#include <util/config-file.h>
#include <QApplication>
#include <QDialog>
#include <QListWidget>
#include <QStackedWidget>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QTabWidget>
#include <QLineEdit>
#include <QLabel>
#include <QMessageBox>
#include <QCheckBox>
#include <QFile>
#include <QThread>
#include <obs-properties.h>
#include <QTemporaryDir>
#include <QDir>
#include <QFileInfo>
#include <QVBoxLayout>
#include <cstdio>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"failed: %s\n",#x);return 1;}}while(false)
int main(int argc,char**argv){
 QApplication app(argc,argv);
 const bool speechOnly=argc==4&&QString::fromUtf8(argv[3])=="--local-speech";
 const bool rawDefaults=argc==4&&QString::fromUtf8(argv[3])=="--raw-defaults";
 CHECK(argc==3||speechOnly||rawDefaults);
 QTemporaryDir tmp;CHECK(tmp.isValid());
 const auto alias=tmp.filePath("alias");
 if(rawDefaults)CHECK(QDir().mkpath(alias));
 const auto configRoot=rawDefaults?alias+"/..":tmp.path();
 CHECK(obs_startup("en-US",configRoot.toUtf8().constData(),nullptr));
 QDialog dialog;dialog.setObjectName("OBSBasicSettings");
 auto*layout=new QVBoxLayout(&dialog);
 auto*nav=new QListWidget(&dialog);nav->setObjectName("listWidget");
 auto*stack=new QStackedWidget(&dialog);stack->setObjectName("settingsPages");
 auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel|QDialogButtonBox::Apply,&dialog);
 buttons->setObjectName("buttonBox");
 layout->addWidget(nav);layout->addWidget(stack);layout->addWidget(buttons);
 for(int i=0;i<9;++i){nav->addItem(QString::number(i));stack->addWidget(new QWidget);}
 QObject::connect(nav,&QListWidget::currentRowChanged,stack,&QStackedWidget::setCurrentIndex);
 auto*apply=buttons->button(QDialogButtonBox::Apply);apply->setEnabled(false);
 QObject::connect(buttons,&QDialogButtonBox::clicked,&dialog,[&](QAbstractButton*b){
     const auto role=buttons->buttonRole(b);
     if(role==QDialogButtonBox::ApplyRole||role==QDialogButtonBox::AcceptRole)apply->setEnabled(false);
     if(role==QDialogButtonBox::AcceptRole)dialog.accept();
 });
 obs_module_t*m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS&&obs_init_module(m));
 obs_post_load_modules();
 auto*tabs=dialog.findChild<QTabWidget*>("plugin-settings-tabs-v1");CHECK(tabs&&tabs->count()==1&&tabs->tabText(0)=="lll.sound");
 auto*page=tabs->widget(0);
 auto*models=page->findChild<QLineEdit*>("models"),*runtimes=page->findChild<QLineEdit*>("runtimes");
 CHECK(models&&runtimes);
 char*config=obs_module_get_config_path(m,"preferences.ini");CHECK(config);
 QString pref=QString::fromUtf8(config);bfree(config);
 if(rawDefaults){
   CHECK(models->text().contains("/alias/../")&&runtimes->text().contains("/alias/../"));
   models->setText(QDir::cleanPath(models->text())+"/.");
   runtimes->setText(QDir::cleanPath(runtimes->text())+"/");
   CHECK(apply->isEnabled());
   apply->click();CHECK(!apply->isEnabled());
   config_t* settings=nullptr;
   CHECK(config_open(&settings,pref.toUtf8().constData(),CONFIG_OPEN_EXISTING)==CONFIG_SUCCESS);
   CHECK(QString::fromUtf8(config_get_string(settings,"General","models")).isEmpty());
   CHECK(QString::fromUtf8(config_get_string(settings,"General","runtimes")).isEmpty());
   config_close(settings);

   const auto findWarning=[]()->QMessageBox*{
     for(auto*widget:QApplication::topLevelWidgets())
       if(widget->objectName()=="plugin-settings-save-warning-v1")
         return qobject_cast<QMessageBox*>(widget);
     return nullptr;
   };
   auto* ok=buttons->button(QDialogButtonBox::Ok);
   dialog.show();app.processEvents();
   models->setText(tmp.filePath("missing"));
   apply->click();app.processEvents();
   CHECK(dialog.isVisible()&&apply->isEnabled()&&!findWarning());
   ok->click();app.processEvents();
   CHECK(!dialog.isVisible());
   auto*warning=findWarning();
   CHECK(warning&&warning->isVisible()&&warning->text().contains("existing absolute model folder"));
   CHECK(config_open(&settings,pref.toUtf8().constData(),CONFIG_OPEN_EXISTING)==CONFIG_SUCCESS);
   CHECK(QString::fromUtf8(config_get_string(settings,"General","models")).isEmpty());
   config_close(settings);
   warning->close();app.processEvents();
   obs_shutdown();
   puts("SOUND_SETTINGS_NORMALIZED_DEFAULT_AND_FAILED_OK_PASS=1");
   return 0;
 }
 auto root=QFileInfo(pref).absolutePath();
 auto default_models=root+"/models",default_runtimes=root+"/runtimes";
 CHECK(models->text()==default_models&&runtimes->text()==default_runtimes);
 CHECK(QFileInfo(default_models).isDir()&&QFileInfo(default_runtimes).isDir());
 CHECK(!QFileInfo::exists(pref)&&!apply->isEnabled());
 CHECK(!models->isReadOnly()&&!runtimes->isReadOnly());
 if(speechOnly){
   auto picker=[](const char* source,const char* key){
     auto* props=obs_get_source_properties(source);
     auto* field=props?obs_properties_get(props,key):nullptr;
     const QString dir=field?QString::fromUtf8(obs_property_path_default_path(field)):QString{};
     if(props)obs_properties_destroy(props);
     return dir;
   };
   auto* stt=obs_get_source_defaults("lll.sound.stt_filter");
   auto* tts=obs_get_source_defaults("lll.sound.tts_source");
   CHECK(stt&&tts);
   CHECK(QString::fromUtf8(obs_data_get_string(stt,"backend"))=="whisper"&&
         QString::fromUtf8(obs_data_get_string(stt,"whisper_device"))=="cpu");
   CHECK(QString::fromUtf8(obs_data_get_string(tts,"backend"))=="piper"&&
         QString::fromUtf8(obs_data_get_string(tts,"reader_assets")).isEmpty());
   obs_data_release(stt);obs_data_release(tts);
   CHECK(picker("lll.sound.stt_filter","model_path")==default_models+"/STT/Whisper");
   CHECK(picker("lll.sound.tts_source","reader_assets")==default_models+"/TTS");
   const auto moved=tmp.filePath("local speech models");
   CHECK(QDir().mkpath(moved));models->setText(moved);CHECK(apply->isEnabled());
   apply->click();CHECK(!apply->isEnabled());
   CHECK(picker("lll.sound.stt_filter","model_path")==moved);
   CHECK(picker("lll.sound.tts_source","reader_assets")==moved);
   obs_shutdown();
   puts("SOUND_SETTINGS_LOCAL_SPEECH_PASS=1");
   return 0;
 }
 auto picker=[&](const char*key){
     auto*p=obs_get_source_properties("lll.sound.yamnet_classifier_source");
     QString result=QString::fromUtf8(obs_property_path_default_path(obs_properties_get(p,key)));
     obs_properties_destroy(p);return result;
 };
 CHECK(picker("yamnet_model")==default_models+"/yamnet"&&picker("mediapipe_library")==default_runtimes);
 CHECK(QFileInfo(default_models+"/yamnet").isDir());
 auto custom_models=tmp.filePath("my models, test"),custom_runtimes=tmp.filePath("my runtimes");
 CHECK(QDir().mkpath(custom_models)&&QDir().mkpath(custom_runtimes));
 models->setText(custom_models);runtimes->setText(custom_runtimes);
 CHECK(apply->isEnabled()&&!QFileInfo::exists(pref));
 apply->click();CHECK(!apply->isEnabled());
 CHECK(picker("yamnet_model")==custom_models&&picker("mediapipe_library")==custom_runtimes);
 models->setText(tmp.filePath("missing"));apply->click();
 CHECK(apply->isEnabled()&&picker("yamnet_model")==custom_models);
 auto*reset_models=page->findChild<QPushButton*>("reset-models");
 auto*reset_runtimes=page->findChild<QPushButton*>("reset-runtimes");
 CHECK(reset_models&&reset_runtimes);
 reset_models->click();reset_runtimes->click();
 CHECK(models->text()==default_models&&runtimes->text()==default_runtimes);
 CHECK(picker("yamnet_model")==custom_models);
 apply->click();CHECK(!apply->isEnabled());
 CHECK(picker("yamnet_model")==default_models+"/yamnet"&&picker("mediapipe_library")==default_runtimes);
 CHECK(QFileInfo(default_models+"/yamnet").isDir());
 config_t*c=nullptr;CHECK(config_open(&c,pref.toUtf8().constData(),CONFIG_OPEN_EXISTING)==CONFIG_SUCCESS);
 CHECK(QString::fromUtf8(config_get_string(c,"General","models")).isEmpty());
 CHECK(QString::fromUtf8(config_get_string(c,"General","runtimes")).isEmpty());config_close(c);
 // Common runtime dependency registry: one MediaPipe path for YAMNet/STT.
 auto* media=page->findChild<QLineEdit*>("runtime-mediapipe");
 auto* resetMedia=page->findChild<QPushButton*>("reset-runtime-mediapipe");
 CHECK(media&&resetMedia);
 auto runtimeFile=tmp.filePath("local runtime.so");
 {QFile f(runtimeFile);CHECK(f.open(QIODevice::WriteOnly));CHECK(f.write("fixture")==7);}
 media->setText(tmp.filePath("not installed"));apply->click();CHECK(apply->isEnabled());
 media->setText(runtimeFile);apply->click();CHECK(!apply->isEnabled());
 auto hidden=[&](const char* id,const char* key,const char* backend=nullptr){
   auto* props=obs_get_source_properties(id);if(!props)return false;
   if(backend){auto* defs=obs_get_source_defaults(id);obs_data_set_string(defs,"backend",backend);obs_properties_apply_settings(props,defs);obs_data_release(defs);}
   auto* prop=obs_properties_get(props,key);bool yes=prop&&!obs_property_visible(prop);
   obs_properties_destroy(props);return yes;
 };
 CHECK(hidden("lll.sound.yamnet_classifier_source","mediapipe_library"));
 if(auto* defs=obs_get_source_defaults("lll.sound.stt_filter")){
   obs_data_release(defs);CHECK(hidden("lll.sound.stt_filter","parakeet_library","parakeet"));
 }
 // Every compiled managed runtime field must be present in the Settings
 // panel and hide its matching native selector, including backend switching.
 struct RuntimeProbe{const char* global;const char* id;const char* local;const char* backend;bool directory;};
 const RuntimeProbe probes[]={
   {"moshi_worker","lll.sound.stt_filter","moshi_worker","moshi_native",false},
   {"moshi_runtime","lll.sound.stt_filter","moshi_runtime","moshi_native",true},
   {"nemotron_library","lll.sound.stt_filter","nemotron_library","nemotron",false},
   {"ddsp_runtime","lll.sound.ddsp_filter","runtime",nullptr,false},
   {"rvc_helper","lll.sound.stts_rvc_filter","helper",nullptr,false},
   {"rvc_library","lll.sound.stts_rvc_filter","library",nullptr,false},
   {"rave_helper","lll.sound.rave_filter","helper",nullptr,false},
   {"rave_context_helper","lll.sound.rave_filter","context_helper",nullptr,false},
   {"stem_python","lll.sound.stem_live_buffered_filter","worker_python",nullptr,false},
   {"stem_safetensors","lll.sound.stem_live_melband_filter","worker_safetensors",nullptr,true},
   {"crepe_helper","lll.sound.crepe_pitch","helper",nullptr,false},
   {"resonator_helper","lll.sound.neural_resonator","helper",nullptr,false},
   {"anira_helper","lll.sound.neural_inference","helper",nullptr,false},
   {"dac_helper","lll.sound.dac_filter","helper",nullptr,false},
   {"dac44_helper","lll.sound.dac44_filter","helper",nullptr,false}
 };
 int checked=0;
 for(const auto& item:probes){
   auto* defs=obs_get_source_defaults(item.id);
   if(!defs)continue;
   obs_data_release(defs);
   auto* field=page->findChild<QLineEdit*>(QString("runtime-")+item.global);
   if(QString(item.global)=="rave_context_helper"&&!field)continue;
   CHECK(field);
   field->setText(item.directory?tmp.path():runtimeFile);
   ++checked;
 }
 if(checked){
   apply->click();CHECK(!apply->isEnabled());
   for(const auto& item:probes)if(page->findChild<QLineEdit*>(QString("runtime-")+item.global))
     CHECK(hidden(item.id,item.local,item.backend));
   if(page->findChild<QLineEdit*>("runtime-stem_python"))
     CHECK(hidden("lll.sound.stem_live_melband_filter","worker_python"));
 }
 printf("SOUND_SHARED_RUNTIME_EXTRA_FIELDS=%d\n",checked);
 // The settings contract preserves explicit scene values but routes native
 // config reads through the shared file. Remove the fixture before loading
 // to verify the real worker reports runtime_missing, not runtime_unset.
 CHECK(QFile::remove(runtimeFile));
 obs_audio_info sharedAudio{};sharedAudio.samples_per_sec=48000;sharedAudio.speakers=SPEAKERS_STEREO;
 CHECK(obs_reset_audio(&sharedAudio));
 auto model=tmp.filePath("fixture.tflite");
 {QFile f(model);CHECK(f.open(QIODevice::WriteOnly));CHECK(f.write("fixture")==7);}
 for(int i=0;i<2;++i){
   auto*d=obs_data_create();obs_data_set_string(d,"yamnet_model",model.toUtf8().constData());
   auto* source=obs_source_create_private("lll.sound.yamnet_classifier_source","shared classifier",d);
   obs_data_release(d);CHECK(source);
   bool resolved=false;
   for(int n=0;n<100&&!resolved;++n){
     calldata_t call{};proc_handler_call(obs_source_get_proc_handler(source),"sound_yamnet_runtime_v1",&call);
     resolved=QString::fromUtf8(calldata_string(&call,"reason"))=="runtime_missing";calldata_free(&call);
     if(!resolved)QThread::msleep(20);
   }
   CHECK(resolved);
   auto* saved=obs_source_get_settings(source);CHECK(QString::fromUtf8(obs_data_get_string(saved,"mediapipe_library")).isEmpty());
   obs_data_release(saved);obs_source_release(source);
 }
 resetMedia->click();apply->click();CHECK(!apply->isEnabled());
 CHECK(!hidden("lll.sound.yamnet_classifier_source","mediapipe_library"));
 puts("SOUND_SHARED_RUNTIME_PASS=1");
 // Optional expanded build: central RVC setup must affect existing instances
 // without overwriting their selected voices or legacy saved library paths.
 constexpr const char* rvc="lll.sound.stts_rvc_streaming_filter";
 if(auto* defaults=obs_get_source_defaults(rvc)){
   obs_data_release(defaults);
   auto* managed=page->findChild<QCheckBox*>("rvc-managed-setup");
   auto* raw=page->findChild<QLineEdit*>("rvc-library_raw");
   auto* prepared=page->findChild<QLineEdit*>("rvc-library_prepared");
   CHECK(managed&&raw&&prepared);
   obs_audio_info audio{};audio.samples_per_sec=48000;audio.speakers=SPEAKERS_STEREO;
   CHECK(obs_reset_audio(&audio));
   auto* d=obs_data_create();
   obs_data_set_string(d,"library_raw","/legacy-checkpoints");
   obs_data_set_int(d,"pitch",3);
   auto* first=obs_source_create_private(rvc,"first",d);
   auto* second=obs_source_create_private(rvc,"second",d);
   obs_data_release(d);CHECK(first&&second);
   auto shared=tmp.filePath("central voices"),packs=tmp.filePath("central packages");
   CHECK(QDir().mkpath(shared)&&QDir().mkpath(packs));
   {QFile f(shared+"/one.pth");CHECK(f.open(QIODevice::WriteOnly));CHECK(f.write("metadata only")==13);}
   managed->setChecked(true);raw->setText(shared);prepared->setText(packs);
   CHECK(apply->isEnabled());
   apply->click();CHECK(!apply->isEnabled());
   for(auto* source:{first,second}){
     auto* p=obs_source_properties(source);CHECK(p);
     auto* group=obs_properties_get(p,"voice_library");CHECK(group);
     auto* g=obs_property_group_content(group);
     auto* field=obs_properties_get(g,"library_raw");CHECK(!field||!obs_property_visible(field));
     auto* scan=obs_properties_get(g,"library_scan");CHECK(scan);
     obs_property_button_clicked(scan,source);
     obs_properties_destroy(p);
     bool found=false;
     for(int i=0;i<100&&!found;++i){
       QThread::msleep(20);p=obs_source_properties(source);
       g=obs_property_group_content(obs_properties_get(p,"voice_library"));
       auto* list=obs_properties_get(g,"library_checkpoint");
       for(size_t n=0;n<obs_property_list_item_count(list);++n)
         found|=QString::fromUtf8(obs_property_list_item_string(list,n))==shared+"/one.pth";
       obs_properties_destroy(p);
     }
     CHECK(found);
     auto* saved=obs_source_get_settings(source);
     CHECK(QString::fromUtf8(obs_data_get_string(saved,"library_raw"))=="/legacy-checkpoints");
     CHECK(QString::fromUtf8(obs_data_get_string(saved,"model")).isEmpty());
     CHECK(obs_data_get_int(saved,"pitch")==3);obs_data_release(saved);
   }
   raw->setText("relative/path");apply->click();CHECK(apply->isEnabled());
   config_t* committed=nullptr;
   CHECK(config_open(&committed,pref.toUtf8().constData(),CONFIG_OPEN_EXISTING)==CONFIG_SUCCESS);
   CHECK(QString::fromUtf8(config_get_string(committed,"RVCStreamingLibrary","library_raw"))==shared);
   config_close(committed);
   raw->setText(shared);managed->setChecked(false);apply->click();CHECK(!apply->isEnabled());
   auto* legacy=obs_source_properties(first);
   auto* group=obs_property_group_content(obs_properties_get(legacy,"voice_library"));
   CHECK(obs_property_visible(obs_properties_get(group,"library_raw")));
   obs_properties_destroy(legacy);
   obs_source_release(first);obs_source_release(second);
   puts("SOUND_RVC_SHARED_SETUP_PASS=1");
 }
 obs_shutdown();
 puts("SOUND_SETTINGS_DEFAULTS_PASS=1");
}
