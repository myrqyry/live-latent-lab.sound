#include "plugin-settings-page.hpp"
#include "../framework/preferences.hpp"
#include "../framework/rvc_library_preferences.hpp"
#include <obs-module.h>
#include <util/bmem.h>
#include <util/config-file.h>
#include <QSettings>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QScrollArea>
#include <QDesktopServices>
#include <QUrl>
#include <QFileInfo>
#include <QSignalBlocker>
#include <QCheckBox>
#include <QToolButton>
#include <QComboBox>
#include <QStackedWidget>

namespace {
std::unique_ptr<plugin_settings::Section> section;
QString configPath(){
    char*p=obs_module_config_path("preferences.ini");
    if(!p)return {};
    auto path=QString::fromUtf8(p);bfree(p);return path;
}
QString pref(const char*key){
    return QString::fromStdString(sound_preferences::directory(std::string(key)=="runtimes"));
}
void link(QVBoxLayout*layout,QWidget*parent,const QString&title,const QString&url){
    auto*label=new QLabel(parent);label->setTextFormat(Qt::RichText);
    label->setText("<a href=\""+url.toHtmlEscaped()+"\">"+title.toHtmlEscaped()+"</a>");
    label->setTextInteractionFlags(Qt::TextBrowserInteraction);
    label->setWordWrap(true);label->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum);
    QObject::connect(label,&QLabel::linkActivated,label,[url](const QString&){QDesktopServices::openUrl(QUrl(url));});
    layout->addWidget(label);
}
const QString docs="https://github.com/myrqyry/live-latent-lab.sound/blob/main/docs/";
QWidget* makePage(QWidget*parent){
    auto*page=new QWidget(parent);
    auto*root=new QVBoxLayout(page);root->setContentsMargins(0,0,0,0);
    auto*scroll=new QScrollArea(page);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);root->addWidget(scroll);
    auto*body=new QWidget(scroll);auto*layout=new QVBoxLayout(body);layout->setContentsMargins(6,6,6,6);scroll->setWidget(body);
    auto group=[&](const QString &title){auto *box=new QGroupBox(title,body);box->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);auto *content=new QVBoxLayout(box);layout->addWidget(box);return content;};
    auto*paths=group("Model and runtime folders");
    auto*hint=new QLabel("Choose or enter starting folders for model and runtime file pickers. Reset restores the plugin default. Existing sources and explicit family overrides keep their own settings.",body);
    hint->setWordWrap(true);paths->addWidget(hint);
    auto*form=new QFormLayout;form->setContentsMargins(0,0,0,0);form->setRowWrapPolicy(QFormLayout::WrapLongRows);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);paths->addLayout(form);
    auto picker=[&](const char*key,const QString&title){
        auto*row=new QWidget(body);auto*h=new QHBoxLayout(row);h->setContentsMargins(0,0,0,0);
        auto*edit=new QLineEdit(pref(key),row);edit->setObjectName(key);edit->setPlaceholderText("Default folder unavailable");
        auto*browse=new QPushButton("Browse…",row);auto*reset=new QPushButton("Reset",row);reset->setObjectName(QString("reset-")+key);
        h->addWidget(edit,1);h->addWidget(browse);h->addWidget(reset);form->addRow(title,row);
        QObject::connect(browse,&QPushButton::clicked,row,[page,edit]{auto dir=QFileDialog::getExistingDirectory(page,"Choose folder",edit->text());if(!dir.isEmpty())edit->setText(dir);});
        QObject::connect(reset,&QPushButton::clicked,edit,[edit,runtime=std::string(key)=="runtimes"]{
            edit->setText(QString::fromStdString(sound_preferences::default_directory(runtime)));
        });
        QObject::connect(edit,&QLineEdit::textChanged,page,[page]{if(section)section->markDirty(page);});
    };
    picker("models","Model library");picker("runtimes","Runtime library");
    if(!sound_preferences::runtime_fields().empty()){
        auto* runtimeGroup=group("Shared runtime dependencies");
        auto* description=new QLabel("Configure each installed engine once. Empty paths preserve automatic discovery and legacy instance values. The next source update uses the shared path; existing running workers are not restarted by Settings.",body);
        description->setWordWrap(true);runtimeGroup->addWidget(description);
        auto* expand=new QToolButton(body);expand->setText("Configure engines");expand->setCheckable(true);
        expand->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);expand->setArrowType(Qt::RightArrow);runtimeGroup->addWidget(expand);
        auto* panel=new QWidget(body);auto* panelLayout=new QVBoxLayout(panel);panelLayout->setContentsMargins(0,0,0,0);
        auto* backends=new QComboBox(panel);auto* stack=new QStackedWidget(panel);
        panelLayout->addWidget(backends);panelLayout->addWidget(stack);runtimeGroup->addWidget(panel);panel->hide();
        QObject::connect(expand,&QToolButton::toggled,panel,[panel,expand](bool open){panel->setVisible(open);expand->setArrowType(open?Qt::DownArrow:Qt::RightArrow);});
        QObject::connect(backends,qOverload<int>(&QComboBox::currentIndexChanged),stack,&QStackedWidget::setCurrentIndex);
        std::map<QString,QFormLayout*> forms;
        const auto configured=sound_preferences::RuntimeOverrides::read();
        for(const auto& field:sound_preferences::runtime_fields()){
            auto name=QString::fromUtf8(field.backend);
            auto it=forms.find(name);
            if(it==forms.end()){
                auto* backendPage=new QWidget(stack);auto* backendForm=new QFormLayout(backendPage);
                backendForm->setContentsMargins(0,0,0,0);backendForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
                backendForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
                stack->addWidget(backendPage);backends->addItem(name);it=forms.emplace(name,backendForm).first;
            }
            auto* row=new QWidget(panel);auto* h=new QHBoxLayout(row);h->setContentsMargins(0,0,0,0);
            auto found=configured.paths.find(field.key);
            auto value=found==configured.paths.end()?QString{}:QString::fromStdString(found->second);
            auto* edit=new QLineEdit(value,row);edit->setObjectName(QString("runtime-")+field.key);
            edit->setPlaceholderText("Automatic / existing instance");
            auto* browse=new QPushButton("Browse…",row);auto* reset=new QPushButton("Reset",row);
            reset->setObjectName(QString("reset-runtime-")+field.key);
            h->addWidget(edit,1);h->addWidget(browse);h->addWidget(reset);
            it->second->addRow(QString::fromUtf8(field.title),row);
            QObject::connect(edit,&QLineEdit::textChanged,page,[page]{if(section)section->markDirty(page);});
            QObject::connect(reset,&QPushButton::clicked,edit,&QLineEdit::clear);
            QObject::connect(browse,&QPushButton::clicked,row,[page,edit,dir=field.directory]{
                auto start=edit->text();if(start.isEmpty())start=QString::fromStdString(sound_preferences::directory(true));
                auto path=dir?QFileDialog::getExistingDirectory(page,"Choose runtime directory",start):QFileDialog::getOpenFileName(page,"Choose runtime file",start);
                if(!path.isEmpty())edit->setText(path);
            });
        }
    }
    auto*note=new QLabel("Changes apply to newly opened file pickers. Use OBS Apply or OK to save.",body);note->setWordWrap(true);note->setObjectName("sound-preferences-status");paths->addWidget(note);
#ifdef SOUND_WITH_YAMNET
    auto*classification=group("Audio classification");
    link(classification,body,"YAMNet · verified setup",docs+"yamnet-setup.md");
    link(classification,body,"YAMNet float32 model (Google)","https://storage.googleapis.com/mediapipe-models/audio_classifier/yamnet/float32/1/yamnet.tflite");
    link(classification,body,"MediaPipe 1.2.3 runtime (PyPI)","https://pypi.org/project/mediapipe/1.2.3/");
#endif
#ifdef SOUND_WITH_STT
    auto*speechRecognition=group("Speech recognition");
    link(speechRecognition,body,"Speech recognition · Whisper / Parakeet / Nemotron setup",docs+"expanded-build.md");
    link(speechRecognition,body,"VibeASR / BitNet · local CPU recognition",docs+"vibeasr.md");
    link(speechRecognition,body,"VibeASR GGUF models (Hugging Face)","https://huggingface.co/microsoft/VibeVoice-ASR-BitNet/tree/66e78021ab8f5f06133d1ab421ba4d348bda97c9");
    link(speechRecognition,body,"Zipformer model (Hugging Face)","https://huggingface.co/csukuangfj/sherpa-onnx-streaming-zipformer-en-20M-2023-02-17/tree/d42f2d9f7ca24806fb667456a18a9f1b60f70d16");
#endif
#ifdef SOUND_WITH_TTS
    auto*speechSynthesis=group("Speech synthesis");
    link(speechSynthesis,body,"Speech synthesis · worker setup",docs+"expanded-build.md");
    link(speechSynthesis,body,"sanoTTS · local voice setup",docs+"sanotts.md");
    link(speechSynthesis,body,"sanoTTS voices (Hugging Face)","https://huggingface.co/ampixa/sanoTTS/tree/7c78916f93f05b7c2252dd540a5354d0d96fcfa5");
    link(speechSynthesis,body,"Native Kokoro · model/runtime setup",docs+"native-kokoro.md");
    link(speechSynthesis,body,"Native Chatterbox Turbo · model/runtime setup",docs+"native-turbo.md");
#endif
#ifdef SOUND_WITH_STEM_LIVE
    auto*stems=group("Stem separation");
    link(stems,body,"HTDemucs / RoFormer · local worker and model setup",docs+"stem-worker-setup.md");
#endif
#ifdef SOUND_WITH_DIFFUSION
    auto*diffusion=group("Audio generation");
    link(diffusion,body,"Stable Audio 3 / SAME-S · model and runtime setup",docs+"audio-diffusion.md");
#endif
#ifdef SOUND_WITH_DDSP
    auto*ddsp=group("Differentiable DSP");
    link(ddsp,body,"DDSP · model pack and LiteRT setup",docs+"ddsp.md");
    link(ddsp,body,"DDSP model pack (Google)","https://storage.googleapis.com/ddsp-vst/releases/DDSP-VST-Models.zip");
#endif
#ifdef SOUND_WITH_RVC
    auto*rvc=group("Voice conversion");
    link(rvc,body,"RVC · local checkpoints and runtime setup",docs+"native-rvc.md");
    link(rvc,body,"RVC GGUF models (Hugging Face)","https://huggingface.co/audio-cpp/audio.cpp-gguf/tree/46877f63ff8a2e4704b4925176a40e9b3e9d456e/RVC-GGUF");
#endif
#ifdef SOUND_WITH_RVC_STREAMING
    auto* voice=group("Streaming RVC — shared setup");
    auto* managed=new QCheckBox("Manage library and preparation paths for all instances",body);
    managed->setObjectName("rvc-managed-setup");
    const auto shared=rvc_stream::ManagedLibrarySetup::read();
    managed->setChecked(shared.enabled);voice->addWidget(managed);
    auto* explanation=new QLabel("Applies to the next scan or preparation action in every filter. Existing active voices and per-source audio controls are unchanged. Disable to retain legacy per-source setup.",body);
    explanation->setWordWrap(true);voice->addWidget(explanation);
    auto* expand=new QToolButton(body);expand->setText("Library and runtime paths");expand->setCheckable(true);
    expand->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);expand->setArrowType(Qt::RightArrow);voice->addWidget(expand);
    auto* fields=new QWidget(body);auto* pathForm=new QFormLayout(fields);
    pathForm->setRowWrapPolicy(QFormLayout::WrapLongRows);pathForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    voice->addWidget(fields);fields->hide();
    QObject::connect(expand,&QToolButton::toggled,fields,[fields,expand](bool open){fields->setVisible(open);expand->setArrowType(open?Qt::DownArrow:Qt::RightArrow);});
    QObject::connect(managed,&QCheckBox::toggled,page,[page](bool){if(section)section->markDirty(page);});
    struct Field {const char* key;const char* title;bool directory;};
    const Field definitions[]={
        {"library_raw","Checkpoint library",true},{"library_prepared","Prepared voice library",true},
        {"library_qualification_root","Qualification reports",true},{"library_qualification_modules","Optional CUDA Python modules",true},
        {"library_rmvpe_worker","RMVPE helper",false},{"library_fcpe_worker","FCPE helper",false},
        {"import_python","Preparation Python",false},{"import_shared","Common ONNX models",true},
        {"import_template_32","32 kHz template",true},{"import_template_40","40 kHz template",true},
        {"import_template_48","48 kHz template",true},{"import_fcpe","FCPE model",false},
        {"import_retrieval_worker","Retrieval helper",false}
    };
    auto* defaults=obs_get_source_defaults("lll.sound.stts_rvc_streaming_filter");
    for(const auto& field:definitions){
        auto* row=new QWidget(fields);auto* h=new QHBoxLayout(row);h->setContentsMargins(0,0,0,0);
        auto it=shared.paths.find(field.key);
        auto value=it==shared.paths.end()?(defaults?obs_data_get_string(defaults,field.key):""):it->second;
        auto* edit=new QLineEdit(QString::fromStdString(value),row);
        edit->setObjectName(QString("rvc-")+field.key);
        auto* browse=new QPushButton("Browse…",row);h->addWidget(edit,1);h->addWidget(browse);
        pathForm->addRow(field.title,row);
        QObject::connect(edit,&QLineEdit::textChanged,page,[page]{if(section)section->markDirty(page);});
        QObject::connect(browse,&QPushButton::clicked,row,[page,edit,dir=field.directory]{
            auto start=edit->text();if(start.isEmpty())start=QString::fromStdString(sound_preferences::directory(!dir));
            auto path=dir?QFileDialog::getExistingDirectory(page,"Choose folder",start):QFileDialog::getOpenFileName(page,"Choose file",start);
            if(!path.isEmpty())edit->setText(path);
        });
    }
    if(defaults)obs_data_release(defaults);
#endif
    auto*resources=group("Documentation and licensing");
    link(resources,body,"Model and runtime licensing / distribution",docs+"distribution.md");
    layout->addStretch();return page;
}
bool savePage(QWidget*page){
    auto*status=page->findChild<QLabel*>("sound-preferences-status");
    status->setText("Could not save lll.sound preferences.");
    const auto path=configPath();
    if(path.isEmpty()||!QDir().mkpath(QFileInfo(path).absolutePath()))return false;
    QString values[2],defaults[2];
    const char*keys[]={"models","runtimes"};
    for(int i=0;i<2;++i){
        auto* edit=page->findChild<QLineEdit*>(keys[i]);
        const auto defaultPath=QString::fromStdString(sound_preferences::default_directory(i==1));
        defaults[i]=defaultPath.isEmpty()?QString{}:QDir::cleanPath(defaultPath);
        auto value=edit->text();
        if(value.isEmpty())value=defaults[i];
        if(value.isEmpty()||!QDir::isAbsolutePath(value)||!QFileInfo(value).isDir()){
            status->setText(QString("Choose an existing absolute %1 folder.").arg(i==0?"model":"runtime"));
            return false;
        }
        values[i]=QDir::cleanPath(value);
    }
    std::map<std::string,std::string> runtimePaths;
    const auto oldRuntime=sound_preferences::RuntimeOverrides::read();
    for(const auto& field:sound_preferences::runtime_fields()){
        auto* edit=page->findChild<QLineEdit*>(QString("runtime-")+field.key);
        auto value=edit->text();
        auto bytes=value.toUtf8().toStdString();
        const auto old=oldRuntime.paths.find(field.key);
        const bool unchanged=old!=oldRuntime.paths.end()&&old->second==bytes;
        if(!value.isEmpty()&&!unchanged&&(!QDir::isAbsolutePath(value)||value.contains('\r')||value.contains('\n')||
                (field.directory?!QFileInfo(value).isDir():!QFileInfo(value).isFile()))){
            status->setText(QString("Choose an existing absolute path for %1.").arg(QString::fromUtf8(field.title)));return false;
        }
        runtimePaths[field.key]=bytes;
    }
#ifdef SOUND_WITH_RVC_STREAMING
    auto* managed=page->findChild<QCheckBox*>("rvc-managed-setup");
    std::map<std::string,std::string> sharedPaths;
    if(managed&&managed->isChecked())for(auto key:rvc_stream::managed_keys){
        auto* edit=page->findChild<QLineEdit*>(QString("rvc-")+key);
        auto value=edit->text().toUtf8().toStdString();
        if(!rvc_stream::valid_library_value(key,value)){
            status->setText("Streaming RVC paths must be absolute or empty.");return false;
        }
        sharedPaths[key]=value;
    }
#endif
    config_t* settings=nullptr;
    if(config_open(&settings,path.toUtf8().constData(),CONFIG_OPEN_ALWAYS)!=CONFIG_SUCCESS)return false;
    for(int i=0;i<2;++i){
        // Store automatic mode, not an installation-specific absolute default.
        auto value=values[i]==defaults[i]?QString{}:values[i];
        config_set_string(settings,"General",keys[i],value.toUtf8().constData());
    }
    for(const auto& pair:runtimePaths)
        config_set_string(settings,"RuntimeOverrides",pair.first.c_str(),pair.second.c_str());
#ifdef SOUND_WITH_RVC_STREAMING
    if(managed){
        config_set_bool(settings,rvc_stream::library_section,"managed",managed->isChecked());
        for(const auto& pair:sharedPaths)
            config_set_string(settings,rvc_stream::library_section,pair.first.c_str(),pair.second.c_str());
    }
#endif
    bool ok=config_save_safe(settings,"tmp","bak")==CONFIG_SUCCESS;
    config_close(settings);
    if(ok)for(int i=0;i<2;++i){
        auto* edit=page->findChild<QLineEdit*>(keys[i]);
        const QSignalBlocker blocker(edit);
        edit->setText(values[i]);
    }
    status->setText(ok?"lll.sound preferences saved.":"Could not save lll.sound preferences.");
    return ok;
}
}
namespace sound_preferences {
std::string legacy_directory(bool runtime){
    const auto path=configPath();
    if(path.isEmpty())return {};
    const auto dir=QSettings(path,QSettings::IniFormat).value(runtime?"runtimes":"models").toString();
    return !dir.isEmpty()&&QDir::isAbsolutePath(dir)&&QFileInfo(dir).isDir()?
        QDir::cleanPath(dir).toUtf8().toStdString():std::string{};
}
}
void register_sound_settings(){
    if(section||!qobject_cast<QApplication*>(QCoreApplication::instance()))return;
    section=std::make_unique<plugin_settings::Section>("lll.sound","lll.sound",makePage,savePage,
        [](QWidget*page){return page->findChild<QLabel*>("sound-preferences-status")->text();});
    section->scan();
    blog(LOG_INFO,"[Sound] Native plugin settings bridge registered");
}
void unregister_sound_settings(){section.reset();}
