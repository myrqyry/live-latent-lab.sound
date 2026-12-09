#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QMouseEvent>
#include <QTimer>
#include <QWidget>
#include <obs.h>
#include <obs-module.h>
#include <callback/proc.h>
#include <thread>
#include <chrono>
#include <cstdio>
#include <string>
#include <memory>
#include <functional>
#include <vector>
#include <algorithm>
#include <cmath>
int main(int argc,char**argv){
 QApplication app(argc,argv);
 if(argc!=6||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t* m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 auto* cfg=obs_data_create();obs_data_set_string(cfg,"helper",argv[3]);obs_data_set_string(cfg,"models",argv[4]);obs_data_set_string(cfg,"mask",argv[5]);
 auto* f=obs_source_create("lll.sound.neural_resonator","Editor test",cfg,nullptr);obs_data_release(cfg);if(!f)return 5;
 auto wait=[&](){for(int i=0;i<500;++i){calldata_t d{};proc_handler_call(obs_source_get_proc_handler(f),"sound_resonator_read_v1",&d);bool ok=calldata_bool(&d,"ready")&&calldata_int(&d,"revision")==calldata_int(&d,"requested_revision");calldata_free(&d);if(ok)return true;std::this_thread::sleep_for(std::chrono::milliseconds(20));}return false;};
 bool ok=wait();auto* props=obs_source_properties(f);auto* button=obs_properties_get(props,"edit_shape");if(!button)return 6;
 bool edited=false;
 QTimer::singleShot(150,[&]{
  for(auto* top:QApplication::topLevelWidgets()){
   if(top->objectName()!="resonatorPolygonDialog")continue;
   auto* dlg=dynamic_cast<QDialog*>(top);if(!dlg){fprintf(stderr,"Editor is not a QDialog\n");return;}QWidget* canvas=nullptr;QDialogButtonBox* buttons=nullptr;std::vector<QPushButton*> push;
   std::function<void(QObject*)> walk=[&](QObject* o){if(o->objectName()=="resonatorPolygonCanvas")canvas=dynamic_cast<QWidget*>(o);if(auto* b=dynamic_cast<QDialogButtonBox*>(o))buttons=b;if(auto* b=dynamic_cast<QPushButton*>(o))push.push_back(b);for(auto* child:o->children())walk(child);};walk(dlg);
   if(!canvas||!buttons){fprintf(stderr,"missing editor children: %p %p\n",(void*)canvas,(void*)buttons);dlg->reject();return;}
   for(auto* b:push)if(b->text()=="Clear vertices")b->click();
   for(auto xy:{QPointF(.2,.2),QPointF(.8,.25),QPointF(.5,.8)}){
    QPointF p(xy.x()*canvas->width(),xy.y()*canvas->height());
    QMouseEvent press(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(canvas,&press);
    QMouseEvent release(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(canvas,&release);
   }
   for(auto* b:push)if(b->text()=="Strike position")b->click();
   QPointF hit(.65*canvas->width(),.55*canvas->height());QMouseEvent press(QEvent::MouseButtonPress,hit,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(canvas,&press);
   edited=true;buttons->button(QDialogButtonBox::Ok)->click();return;
  }
 });
 QTimer::singleShot(3000,[]{for(auto* top:QApplication::topLevelWidgets())if(top->objectName()=="resonatorPolygonDialog")if(auto* dialog=dynamic_cast<QDialog*>(top))dialog->reject();});
 bool accepted=obs_property_button_clicked(button,nullptr);obs_properties_destroy(props);
 cfg=obs_source_get_settings(f);std::string poly=obs_data_get_string(cfg,"polygon"),mask=obs_data_get_string(cfg,"mask");double x=obs_data_get_double(cfg,"x"),y=obs_data_get_double(cfg,"y");obs_data_release(cfg);
 printf("EDITOR_DETAILS initial=%d edited=%d accepted=%d mask=%s\n",ok,edited,accepted,mask.c_str());
 ok=ok&&edited&&accepted&&mask.empty()&&std::count(poly.begin(),poly.end(),';')==2&&std::abs(x-.3)<.02&&std::abs(y+.1)<.02&&wait();
 printf("RESONATOR_EDITOR_PASS=%d polygon=%s strike=%g,%g\n",ok,poly.c_str(),x,y);
 obs_source_release(f);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
