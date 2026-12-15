#include "framework/preferences.hpp"
#include <obs-module.h>
#include <callback/proc.h>
#include "framework/neural_resonator.hpp"
#include "framework/nam_handoff.hpp"
#include "framework/crepe_client.hpp"
#include "framework/stem-managed-worker.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <atomic>
#include <fstream>
#include <optional>
#ifdef SOUND_RESONATOR_QT
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPainter>
#include <QMouseEvent>
#endif
namespace {
using namespace sound_resonator;
struct Config{
 std::string helper,models,device,shape,mask;
 std::array<float,7> controls{};
 bool operator==(const Config& o)const{return helper==o.helper&&models==o.models&&device==o.device&&shape==o.shape&&mask==o.mask&&controls==o.controls;}
};
struct Prepared{uint64_t revision=0;bool valid=false;Coeffs coeffs{};};
struct State {
 obs_source_t* source=nullptr;
 std::mutex mutex;std::condition_variable wake;
 Config config;uint64_t revision=0,published=0;
 std::string status="Choose converted models";std::thread loader;
 std::atomic<bool> stop{false};sound_crepe::Client client{stop};
 sound_nam::Handoff<Prepared> handoff;
 std::atomic<float> input{1},output{1},mix{1},strike{0};
 std::atomic<uint64_t> ready{0};
 // Audio-owned fixed storage; never destroy an inference session here.
 Bank banks[2];bool wet[2]{};unsigned active=0;uint64_t seen=0;
 unsigned fade=0,fadeTotal=2400;std::optional<Prepared> queued;
};
static_assert(std::atomic<float>::is_always_lock_free);
static_assert(std::atomic<uint64_t>::is_always_lock_free);
Mask readMask(const std::string& path){
 // Explicit simple binary PGM P5, 64x64, maxval 255. No decoder or network.
 if(!std::filesystem::is_regular_file(path)||std::filesystem::file_size(path)>4200)throw std::runtime_error("Choose a local 64 x 64 PGM");
 std::ifstream f(path,std::ios::binary);
 std::string header;std::getline(f,header);if(header!="P5")throw std::runtime_error("Mask must be binary PGM P5");
 std::getline(f,header);if(header!="64 64")throw std::runtime_error("Mask must be 64 by 64");
 std::getline(f,header);if(header!="255")throw std::runtime_error("Mask must be 8-bit PGM");
 std::array<unsigned char,4096> bytes{};if(!f.read(reinterpret_cast<char*>(bytes.data()),bytes.size())||f.peek()!=EOF)throw std::runtime_error("Invalid mask length");
 Mask m{};for(unsigned i=0;i<m.size();++i)m[i]=bytes[i]/255.f;return m;
}
void run(State* s){
 stts::StemManagedWorker child;std::string helper,models,device;uint64_t seen=0;uint32_t seq=0;
 while(!s->stop.load()){
  Config c;uint64_t rev;
  {std::unique_lock<std::mutex> lock(s->mutex);s->wake.wait(lock,[&]{return s->stop.load()||s->revision!=seen;});
   if(s->stop.load())break;c=s->config;rev=seen=s->revision;}
  auto current=[&]{std::lock_guard<std::mutex> lock(s->mutex);return !s->stop.load()&&s->revision==rev;};
  auto prepared=std::make_unique<Prepared>();prepared->revision=rev;
  std::string status="Choose converted models";
  try{
   if(c.models.empty())child.stop();
   else{
    Request req;req.sequence=++seq;req.shape=c.mask.empty()?rasterize(c.shape):readMask(c.mask);req.controls=c.controls;
    if(!child.alive()||helper!=c.helper||models!=c.models||device!=c.device){
     child.stop();helper=c.helper;models=c.models;device=c.device;
     if(!child.start_resonator(helper,models,device)||!child.wait_ready(current,std::chrono::seconds(20)))throw std::runtime_error("Worker unavailable: "+child.error());
    }
    Reply reply;
    if(!current())continue;
    if(!s->client.exchange(child.path(),req,reply))throw std::runtime_error("Prediction rejected or timed out: "+child.error());
    prepared->coeffs=reply.coeffs;prepared->valid=true;status="Ready · 32 x 2 neural resonators";
   }
  }catch(const std::exception& e){status=std::string("Bypassed · ")+e.what();}
  {std::lock_guard<std::mutex> lock(s->mutex);if(s->stop.load()||s->revision!=rev)continue;
   s->status=std::move(status);s->published=rev;s->ready.store(prepared->valid?rev:0);s->handoff.publish(std::move(prepared));}
 }
}
float value(obs_data_t* d,const char* key,float def,float lo,float hi){auto x=obs_data_get_double(d,key);return std::isfinite(x)?float(std::clamp(x,double(lo),double(hi))):def;}
void update(void* ptr,obs_data_t* cfg){
 auto* s=static_cast<State*>(ptr);if(!s)return;
 s->input.store(std::pow(10.f,value(cfg,"input_db",0,-24,24)/20));s->output.store(std::pow(10.f,value(cfg,"output_db",-12,-36,12)/20));s->mix.store(value(cfg,"mix",100,0,100)/100);
 Config c; c.helper=sound_preferences::runtime_value(cfg,"resonator_helper","helper");c.models=obs_data_get_string(cfg,"models");c.device=obs_data_get_string(cfg,"device");c.shape=obs_data_get_string(cfg,"polygon");c.mask=obs_data_get_string(cfg,"mask");
 c.controls={(value(cfg,"x",0,-1,1)+1)*.5f,(1-value(cfg,"y",0,-1,1))*.5f,value(cfg,"density",1,0,2),value(cfg,"stiffness",.5,0,1),value(cfg,"pratio",.5,-.5,1.5),value(cfg,"alpha",.5,-.5,1.5),value(cfg,"beta",.5,-.5,1.5)};
 {std::lock_guard<std::mutex> lock(s->mutex);if(s->revision&&c==s->config)return;s->config=std::move(c);++s->revision;s->status="Predicting resonance…";}
 s->wake.notify_one();
}
void read(void* ptr,calldata_t* d){
 auto* s=static_cast<State*>(ptr);std::lock_guard<std::mutex> lock(s->mutex);
 calldata_set_string(d,"status",s->status.c_str());calldata_set_bool(d,"ready",s->ready.load()!=0);
 calldata_set_int(d,"revision",s->published);calldata_set_int(d,"requested_revision",s->revision);
 calldata_set_string(d,"requested_polygon",s->config.shape.c_str());calldata_set_string(d,"requested_mask",s->config.mask.c_str());
 for(unsigned i=0;i<7;++i)calldata_set_float(d,std::array<const char*,7>{"x","y","density","stiffness","pratio","alpha","beta"}[i],s->config.controls[i]);
}
void actions(void*,calldata_t* d){calldata_set_string(d,"json",R"([{"id":"strike","label":"Strike neural resonator"},{"id":"retry","label":"Retry prediction"}])");}
void action(void* ptr,calldata_t* d){
 auto* s=static_cast<State*>(ptr);auto* id=calldata_string(d,"id");bool accepted=false;
 if(id&&std::string_view(id)=="strike"&&s->ready.load()){s->strike.store(.5f);accepted=true;}
 else if(id&&std::string_view(id)=="retry"){{std::lock_guard<std::mutex> l(s->mutex);++s->revision;s->status="Predicting resonance…";}s->wake.notify_one();accepted=true;}
 calldata_set_bool(d,"accepted",accepted);
}
void strike(void* ptr,calldata_t* d){
 auto* s=static_cast<State*>(ptr);double strength=calldata_float(d,"strength");bool ok=s->ready.load()!=0&&std::isfinite(strength)&&strength>0&&strength<=1;
 if(ok)s->strike.store(float(strength));calldata_set_bool(d,"accepted",ok);
}
bool strike_button(obs_properties_t*,obs_property_t*,void* ptr){if(ptr){auto* s=static_cast<State*>(ptr);if(s->ready.load())s->strike.store(.5f);}return false;}
bool refresh(obs_properties_t* p,obs_property_t*,void* ptr){
 if(!ptr)return false;calldata_t d{};read(ptr,&d);obs_property_set_description(obs_properties_get(p,"status"),calldata_string(&d,"status"));calldata_free(&d);return true;
}
bool retry(obs_properties_t*,obs_property_t*,void* ptr){
 if(!ptr)return false;auto* s=static_cast<State*>(ptr);{std::lock_guard<std::mutex> lock(s->mutex);++s->revision;s->status="Predicting resonance…";}s->wake.notify_one();return false;
}
#ifdef SOUND_RESONATOR_QT
class Canvas:public QWidget{
public:
 std::vector<Point> points;Point hit{0,0};bool picking=false;int drag=-1;
 explicit Canvas(QWidget* parent):QWidget(parent){setMinimumSize(360,360);setObjectName("resonatorPolygonCanvas");}
 QPointF toScreen(Point p)const{return {(p.x+1)*width()/2.,(1-p.y)*height()/2.};}
 Point fromScreen(QPointF p)const{return {std::clamp(2*p.x()/width()-1,-1.,1.),std::clamp(1-2*p.y()/height(),-1.,1.)};}
protected:
 void paintEvent(QPaintEvent*)override{
  QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),palette().base());
  QPolygonF poly;for(auto v:points)poly<<toScreen(v);
  QColor color=palette().highlight().color();p.setPen(QPen(color,2));QColor fill=color;fill.setAlpha(85);p.setBrush(fill);if(poly.size()>=3)p.drawPolygon(poly);else p.drawPolyline(poly);
  p.setBrush(color);for(auto v:poly)p.drawEllipse(v,5,5);
  p.setPen(QPen(palette().text().color(),2));auto h=toScreen(hit);p.setBrush(Qt::NoBrush);p.drawEllipse(h,9,9);p.drawLine(h+QPointF(-13,0),h+QPointF(13,0));p.drawLine(h+QPointF(0,-13),h+QPointF(0,13));
 }
 void mousePressEvent(QMouseEvent* e)override{
  auto pos=e->position();if(picking){hit=fromScreen(pos);update();return;}
  for(size_t i=0;i<points.size();++i)if(QLineF(toScreen(points[i]),pos).length()<12){if(e->button()==Qt::RightButton){points.erase(points.begin()+i);update();return;}drag=int(i);return;}
  if(e->button()==Qt::LeftButton&&points.size()<64){points.push_back(fromScreen(pos));drag=int(points.size()-1);update();}
 }
 void mouseMoveEvent(QMouseEvent* e)override{if(drag>=0&&size_t(drag)<points.size()){points[drag]=fromScreen(e->position());update();}}
 void mouseReleaseEvent(QMouseEvent*)override{drag=-1;}
};
bool edit_shape(obs_properties_t*,obs_property_t*,void* ptr){
 auto* s=static_cast<State*>(ptr);if(!s)return false;auto* cfg=obs_source_get_settings(s->source);
 QDialog dlg;dlg.setObjectName("resonatorPolygonDialog");dlg.setWindowTitle("Neural Resonator · Shape");auto* layout=new QVBoxLayout(&dlg);
 auto* hint=new QLabel("Click to add vertices, drag to move, right-click to remove. Switch to Strike position to move the crosshair.");hint->setWordWrap(true);layout->addWidget(hint);
 auto* canvas=new Canvas(&dlg);try{canvas->points=polygon(obs_data_get_string(cfg,"polygon"));}catch(...){}
 canvas->hit={obs_data_get_double(cfg,"x"),obs_data_get_double(cfg,"y")};layout->addWidget(canvas);
 auto* row=new QHBoxLayout;auto* clear=new QPushButton("Clear vertices");auto* mode=new QPushButton("Strike position");mode->setCheckable(true);
 row->addWidget(clear);row->addWidget(mode);layout->addLayout(row);
 QObject::connect(clear,&QPushButton::clicked,canvas,[canvas]{canvas->points.clear();canvas->update();});
 QObject::connect(mode,&QPushButton::toggled,canvas,[canvas](bool b){canvas->picking=b;});
 auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
 QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
 QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,[&]{
  std::ostringstream str;str.imbue(std::locale::classic());for(auto p:canvas->points){if(str.tellp()>0)str<<";";str<<p.x<<","<<p.y;}
  try{rasterize(str.str());}catch(const std::exception& e){hint->setText(e.what());return;}
  obs_data_set_string(cfg,"polygon",str.str().c_str());obs_data_set_string(cfg,"mask","");obs_data_set_double(cfg,"x",canvas->hit.x);obs_data_set_double(cfg,"y",canvas->hit.y);dlg.accept();
 });
 bool ok=dlg.exec()==QDialog::Accepted;if(ok)obs_source_update(s->source,cfg);obs_data_release(cfg);return ok;
}
#endif
const char* name(void*){return "lll.sound Neural Resonator";}
void defaults(obs_data_t* d){
 obs_data_set_default_string(d,"device","cpu");obs_data_set_default_string(d,"polygon","-.7,-.7;.7,-.7;.7,.7;-.7,.7");
 for(auto k:{"stiffness","pratio","alpha","beta"})obs_data_set_default_double(d,k,.5);
 obs_data_set_default_double(d,"density",1);obs_data_set_default_double(d,"mix",100);obs_data_set_default_double(d,"output_db",-12);
 char* path=obs_module_file("neural-resonator/sound-neural-resonator");if(path){if(access(path,X_OK)==0)obs_data_set_default_string(d,"helper",path);bfree(path);}
}
obs_properties_t* props(void* ptr){
 auto* p=obs_properties_create();
 obs_properties_add_text(p,"info","Shape/material edits predict asynchronously; the previous bank remains audible until a crossfade. Resonance frequencies follow the host sample rate (as upstream).",OBS_TEXT_INFO);
 obs_properties_add_path(p,"helper","Native worker override (development)",OBS_PATH_FILE,nullptr,sound_preferences::directory(true).c_str());
    sound_preferences::hide_managed_runtime(p,"resonator_helper","helper");
 obs_properties_add_path(p,"models","Converted encoder/decoder directory",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("neural_resonator","NeuralResonator").c_str());
 auto* dev=obs_properties_add_list(p,"device","Inference device",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);obs_property_list_add_string(dev,"CPU","cpu");
#ifndef SOUND_RESONATOR_PACKAGED_CPU
 obs_property_list_add_string(dev,"CUDA hybrid","cuda-hybrid");
#endif
 obs_properties_add_text(p,"polygon","Polygon (x,y; x,y; …)",OBS_TEXT_DEFAULT);
#ifdef SOUND_RESONATOR_QT
 obs_properties_add_button2(p,"edit_shape","Edit polygon and strike position…",edit_shape,ptr);
#endif
 obs_properties_add_path(p,"mask","Optional 64 x 64 PGM mask (overrides polygon)",OBS_PATH_FILE,"PGM (*.pgm)",nullptr);
 for(auto k:{"x","y"})obs_properties_add_float_slider(p,k,k[0]=='x'?"Strike X":"Strike Y",-1,1,.01);
 obs_properties_add_float_slider(p,"density","Density",0,2,.01);obs_properties_add_float_slider(p,"stiffness","Stiffness",0,1,.01);
 obs_properties_add_float_slider(p,"pratio","Poisson ratio",-.5,1.5,.01);obs_properties_add_float_slider(p,"alpha","Damping alpha",-.5,1.5,.01);obs_properties_add_float_slider(p,"beta","Damping beta",-.5,1.5,.01);
 obs_properties_add_float_slider(p,"input_db","Input gain (dB)",-24,24,.1);obs_properties_add_float_slider(p,"output_db","Output gain (dB)",-36,12,.1);obs_properties_add_float_slider(p,"mix","Wet mix (%)",0,100,1);
 obs_properties_add_button2(p,"strike","Strike / audition",strike_button,ptr);obs_properties_add_text(p,"status","Choose converted models",OBS_TEXT_INFO);
 obs_properties_add_button2(p,"refresh","Refresh status",refresh,ptr);obs_properties_add_button2(p,"retry","Retry prediction",retry,ptr);
 if(ptr)refresh(p,nullptr,ptr);return p;
}
void* create(obs_data_t* cfg,obs_source_t* src){
 auto s=std::make_unique<State>();s->source=src;
 obs_audio_info ai{};if(!obs_get_audio_info(&ai)||get_audio_channels(ai.speakers)>2)return nullptr;s->fadeTotal=std::max(1u,ai.samples_per_sec/20);
 try{s->loader=std::thread(run,s.get());}catch(...){return nullptr;}
 auto* h=obs_source_get_proc_handler(src);
 proc_handler_add(h,"void mqr_source_actions_v1(out string json)",actions,s.get());
 proc_handler_add(h,"void mqr_source_action_v1(string id, out bool accepted)",action,s.get());
 proc_handler_add(h,"void sound_resonator_strike_v1(in float strength, out bool accepted)",strike,s.get());
 proc_handler_add(h,"void sound_resonator_read_v1(out bool ready, out string status, out int revision, out int requested_revision, out string requested_polygon, out string requested_mask, out float x, out float y, out float density, out float stiffness, out float pratio, out float alpha, out float beta)",read,s.get());
 update(s.get(),cfg);return s.release();
}
void destroy(void* p){std::unique_ptr<State> s(static_cast<State*>(p));if(!s)return;s->stop=true;s->client.cancel();s->wake.notify_one();if(s->loader.joinable())s->loader.join();}
obs_audio_data* audio(void* ptr,obs_audio_data* packet){
 auto* s=static_cast<State*>(ptr);if(!s||!packet||!packet->frames||!packet->data[0])return packet;
 auto* next=s->handoff.consume();if(next&&next->revision!=s->seen){s->seen=next->revision;s->queued=*next;}
 float in=s->input.load(),out=s->output.load(),mix=s->mix.load(),hit=s->strike.exchange(0);
 float* channels[2]={reinterpret_cast<float*>(packet->data[0]),reinterpret_cast<float*>(packet->data[1])};
 for(unsigned i=0;i<packet->frames;++i){
  if(!s->fade&&s->queued){auto dest=1-s->active;s->wet[dest]=s->queued->valid;if(s->queued->valid)s->banks[dest]=Bank(s->queued->coeffs);s->queued.reset();s->fade=s->fadeTotal;}
  unsigned active=s->active,dest=1-active;double blend=s->fade?1-double(s->fade)/s->fadeTotal:0;
  for(unsigned c=0;c<2;++c){if(!channels[c])continue;float dry=channels[c][i];double x=std::isfinite(dry)?std::clamp(double(dry)*in+(i==0?hit:0),-4.,4.):0;
   auto render=[&](unsigned b){return s->wet[b]?dry*(1-mix)+s->banks[b].process(c,x)*out*mix:double(dry);};
   if(mix!=0)channels[c][i]=float(render(active)*(1-blend)+(s->fade?render(dest)*blend:0));else{render(active);if(s->fade)render(dest);}
  }
  if(s->fade&&!--s->fade)s->active=dest;
 }
 return packet;
}
obs_source_info info={.id="lll.sound.neural_resonator",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy,.get_defaults=defaults,.get_properties=props,.update=update,.filter_audio=audio};
}
void register_sound_neural_resonator(){obs_register_source(&info);}
