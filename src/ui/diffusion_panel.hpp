#pragma once
#include <obs.h>
#include <QWidget>
#include <QComboBox>
#include <QGroupBox>
#include <QFormLayout>
#include "../framework/sa3_prompt_envelope.hpp"
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <cmath>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTimer>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QHideEvent>
#include <QScrollArea>
#include <QFileDialog>
#include <QFileInfo>
#include <QPainter>
#include <QMouseEvent>
#include <functional>
#include "../framework/preferences.hpp"
#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

// Pointer edits only draft coordinates; never starts inference.
class PromptCanvasPad final : public QWidget {
    QPointF start_{0,0},end_{1,1};
    bool ending_=false;
    QRectF area()const{return QRectF(rect()).adjusted(16,16,-16,-16);}
    QPointF display(QPointF p)const{const auto r=area();return {r.left()+r.width()*p.x(),r.top()+r.height()*p.y()};}
    void pick(QPointF p){
        const auto r=area();if(r.width()<=0||r.height()<=0)return;
        const double x=std::clamp((p.x()-r.left())/r.width(),0.,1.);
        const double y=std::clamp((p.y()-r.top())/r.height(),0.,1.);
        if(onEdit)onEdit(x*100,y*100);
    }
public:
    std::function<void(double,double)> onEdit;
    explicit PromptCanvasPad(QWidget* parent=nullptr):QWidget(parent){
        setMinimumHeight(144);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setCursor(Qt::CrossCursor);setAccessibleName("Four prompt morph position");
    }
    void positions(double x0,double y0,double x1,double y1,bool ending){
        start_={x0/100,y0/100};end_={x1/100,y1/100};ending_=ending;update();
    }
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        const auto r=area();const auto pal=palette();
        p.setPen(pal.color(QPalette::Mid));p.setBrush(pal.color(QPalette::Base));p.drawRoundedRect(r,6,6);
        p.setBrush(Qt::NoBrush);QPen grid(pal.color(QPalette::Mid));grid.setStyle(Qt::DotLine);p.setPen(grid);
        for(int i=1;i<4;++i){
            const auto x=r.left()+r.width()*i/4,y=r.top()+r.height()*i/4;
            p.drawLine(QPointF(x,r.top()),QPointF(x,r.bottom()));p.drawLine(QPointF(r.left(),y),QPointF(r.right(),y));
        }
        p.setPen(pal.color(QPalette::Text));
        p.drawText(QRectF(0,0,width(),15),Qt::AlignLeft|Qt::AlignVCenter,"A");p.drawText(QRectF(0,0,width(),15),Qt::AlignRight|Qt::AlignVCenter,"B");
        p.drawText(QRectF(0,height()-15,width(),15),Qt::AlignLeft|Qt::AlignVCenter,"C");p.drawText(QRectF(0,height()-15,width(),15),Qt::AlignRight|Qt::AlignVCenter,"D");
        const auto a=display(start_),b=display(end_);
        p.setPen(QPen(pal.color(QPalette::Highlight),2));p.drawLine(a,b);
        auto dot=[&](QPointF pt,bool chosen,const char* label){
            p.setPen(QPen(pal.color(QPalette::Highlight),2));p.setBrush(chosen?pal.color(QPalette::Highlight):pal.color(QPalette::Base));p.drawEllipse(pt,chosen?7:5,chosen?7:5);
            p.setPen(pal.color(QPalette::Text));p.drawText(pt+QPointF(8,-8),label);
        };
        if(ending_){dot(a,false,"S");dot(b,true,"E");}else{dot(b,false,"E");dot(a,true,"S");}
    }
    void mousePressEvent(QMouseEvent* e)override{if(e->button()==Qt::LeftButton){pick(e->position());e->accept();}}
    void mouseMoveEvent(QMouseEvent* e)override{if(e->buttons()&Qt::LeftButton){pick(e->position());e->accept();}}
};

class DiffusionPanel final : public QWidget {
    struct Release {void operator()(obs_source_t* p)const{if(p)obs_source_release(p);}};
    using Source=std::unique_ptr<obs_source_t,Release>;
    struct Settings {
        QString prompt;
        double duration=12;int steps=8;bool adaptive=false;
        QString alternate;
        double start=0,end=100,from=0,to=100;
        bool smooth=false;
        bool canvas=false;
        QString c,d;
        double x0=0,y0=0,x1=100,y1=100;
        bool sameTransition(const Settings& b)const{return alternate==b.alternate&&start==b.start&&end==b.end&&from==b.from&&to==b.to&&smooth==b.smooth&&canvas==b.canvas&&c==b.c&&d==b.d&&x0==b.x0&&y0==b.y0&&x1==b.x1&&y1==b.y1;}
        bool operator==(const Settings& b)const{return prompt==b.prompt&&std::abs(duration-b.duration)<.005&&steps==b.steps&&adaptive==b.adaptive&&sameTransition(b);}
    };
    QComboBox* picker_=nullptr;
    QCheckBox* adaptive_=nullptr;
    QPlainTextEdit* prompt_=nullptr,*alternate_=nullptr;
    QDoubleSpinBox *start_=nullptr,*end_=nullptr,*from_=nullptr,*to_=nullptr;
    QCheckBox* smooth_=nullptr,*canvas_=nullptr;
    QPlainTextEdit *c_=nullptr,*d_=nullptr;
    QDoubleSpinBox *x0_=nullptr,*y0_=nullptr,*x1_=nullptr,*y1_=nullptr;
    QComboBox* endpoint_=nullptr;
    PromptCanvasPad* pad_=nullptr;
    QWidget* canvas_fields_=nullptr;
    QGroupBox* transition_=nullptr;
    QDoubleSpinBox* duration_=nullptr;QSpinBox* steps_=nullptr;
    QPushButton *apply_=nullptr,*revert_=nullptr,*generate_=nullptr,*continuous_=nullptr,*finish_=nullptr,*stop_=nullptr,*replay_=nullptr,*models_=nullptr;
    QLabel *message_=nullptr,*telemetry_=nullptr,*notice_=nullptr;
    QProgressBar* progress_=nullptr;
    QTimer* timer_=nullptr;
    QString selected_;
    Settings baseline_;
    bool dirty_=false,loading_=false;
    static bool suitable(obs_source_t* s){
        const auto* id=s?obs_source_get_unversioned_id(s):nullptr;
        return id&&!std::strcmp(id,"lll.sound.audio_diffusion_source")&&!obs_source_removed(s);
    }
    Source source()const{
        Source p(selected_.isEmpty()?nullptr:obs_get_source_by_uuid(selected_.toUtf8().constData()));
        if(!suitable(p.get()))p.reset();
        return p;
    }
    static Settings read(obs_source_t* s){
        auto* d=obs_source_get_settings(s);
        auto duration=obs_data_get_double(d,"duration");
        if(!std::isfinite(duration))duration=12.;
        Settings a{QString::fromUtf8(obs_data_get_string(d,"prompt")),std::clamp(duration,1.,60.),int(std::clamp<long long>(obs_data_get_int(d,"steps"),1,32)),obs_data_get_bool(d,"adaptive_buffer")};
        a.alternate=QString::fromUtf8(obs_data_get_string(d,"alternate_prompt"));
        auto pct=[&](const char* key,double fallback){auto x=obs_data_get_double(d,key);return std::isfinite(x)?std::round(std::clamp(x,0.,100.)*100)/100:fallback;};
        a.start=pct("prompt_transition_start",0);a.end=pct("prompt_transition_end",100);
        a.from=pct("prompt_mix_from",0);a.to=pct("prompt_mix_to",100);
        a.smooth=obs_data_get_bool(d,"prompt_transition_smooth");
        a.canvas=obs_data_get_bool(d,"prompt_canvas_enabled");
        a.c=QString::fromUtf8(obs_data_get_string(d,"prompt_c"));a.d=QString::fromUtf8(obs_data_get_string(d,"prompt_d"));
        a.x0=pct("prompt_canvas_x0",0);a.y0=pct("prompt_canvas_y0",0);
        a.x1=pct("prompt_canvas_x1",100);a.y1=pct("prompt_canvas_y1",100);
        // Preserve fractional duration unless the user actually changes it.
        obs_data_release(d);return a;
    }
    Settings draft()const{
        return {prompt_->toPlainText(),duration_->value(),steps_->value(),adaptive_->isChecked(),
            alternate_->toPlainText(),start_->value(),end_->value(),from_->value(),to_->value(),smooth_->isChecked(),
            canvas_->isChecked(),c_->toPlainText(),d_->toPlainText(),x0_->value(),y0_->value(),x1_->value(),y1_->value()};
    }
    void load(const Settings& a){
        loading_=true;baseline_=a;prompt_->setPlainText(a.prompt);duration_->setValue(a.duration);steps_->setValue(a.steps);adaptive_->setChecked(a.adaptive);
        alternate_->setPlainText(a.alternate);start_->setValue(a.start);end_->setValue(a.end);
        from_->setValue(a.from);to_->setValue(a.to);smooth_->setChecked(a.smooth);
        canvas_->setChecked(a.canvas);c_->setPlainText(a.c);d_->setPlainText(a.d);
        x0_->setValue(a.x0);y0_->setValue(a.y0);x1_->setValue(a.x1);y1_->setValue(a.y1);
        refreshCanvas();dirty_=false;loading_=false;notice_->clear();
    }
    void refreshCanvas(){
        const bool active=canvas_->isChecked();
        canvas_fields_->setVisible(active);
        from_->setEnabled(!active);to_->setEnabled(!active);
        pad_->positions(x0_->value(),y0_->value(),x1_->value(),y1_->value(),endpoint_->currentIndex()==1);
    }
    void changed(){
        if(loading_)return;
        refreshCanvas();
        dirty_=!(draft()==baseline_);
        notice_->setText(dirty_?"Unapplied changes":"");
        refreshStatus();
    }
    void refreshSources(){
        std::vector<std::pair<QString,QString>> items;
        obs_enum_sources([](void* p,obs_source_t* s){
            if(suitable(s)&&obs_source_get_uuid(s))
                static_cast<std::vector<std::pair<QString,QString>>*>(p)->emplace_back(QString::fromUtf8(obs_source_get_name(s)),QString::fromUtf8(obs_source_get_uuid(s)));
            return true;
        },&items);
        std::sort(items.begin(),items.end());
        bool same=picker_->count()==int(items.size()+1);
        for(size_t i=0;same&&i<items.size();++i)same=picker_->itemText(int(i+1))==items[i].first&&picker_->itemData(int(i+1)).toString()==items[i].second;
        if(same)return;
        QSignalBlocker blocker(picker_);
        picker_->clear();picker_->addItem("Select audio diffusion source",QString());
        for(const auto& item:items)picker_->addItem(item.first,item.second);
        const auto index=picker_->findData(selected_);
        if(index<0){selected_.clear();load({});notice_->setText("Source removed");}
        picker_->setCurrentIndex(std::max(0,index));
    }
    void choose(){
        const auto next=picker_->currentData().toString();
        if(next==selected_)return;
        if(dirty_&&source()){
            QSignalBlocker blocker(picker_);picker_->setCurrentIndex(picker_->findData(selected_));
            notice_->setText("Apply or revert changes before switching source");return;
        }
        selected_=next;auto s=source();load(s?read(s.get()):Settings{});refreshStatus();
    }
    void apply(){
        auto s=source();if(!s)return;
        const auto a=draft(),live=read(s.get());
        sound_prompt::Envelope envelope;
        if(a.canvas){
            std::array<sound_prompt::Envelope,3> lanes;
            if(a.prompt.trimmed().isEmpty()||a.alternate.trimmed().isEmpty()||a.c.trimmed().isEmpty()||a.d.trimmed().isEmpty()){
                notice_->setText("All four corner prompts are required");return;
            }
            if(!sound_prompt::build_canvas(0,a.duration,a.start,a.end,a.x0,a.y0,a.x1,a.y1,a.smooth,lanes)){
                notice_->setText("Invalid canvas transition window");return;
            }
        }else if(!a.alternate.isEmpty()&&!sound_prompt::build(0,a.duration,a.start,a.end,a.from,a.to,a.smooth,envelope)){
            notice_->setText("Transition start must precede end");return;
        }
        if((!a.sameTransition(baseline_)&&(!live.sameTransition(baseline_)||(a.canvas&&live.prompt!=baseline_.prompt)))||
           (a.prompt!=baseline_.prompt&&live.prompt!=baseline_.prompt)||
           (std::abs(a.duration-baseline_.duration)>=.005&&std::abs(live.duration-baseline_.duration)>=.005)||
           (a.steps!=baseline_.steps&&live.steps!=baseline_.steps)||
           (a.adaptive!=baseline_.adaptive&&live.adaptive!=baseline_.adaptive)){
            notice_->setText("Source changed elsewhere. Revert to reload.");return;
        }
        auto* d=obs_data_create();
        if(a.prompt!=baseline_.prompt)obs_data_set_string(d,"prompt",a.prompt.toUtf8().constData());
        if(std::abs(a.duration-baseline_.duration)>=.005)obs_data_set_double(d,"duration",a.duration);
        if(a.steps!=baseline_.steps)obs_data_set_int(d,"steps",a.steps);
        if(a.adaptive!=baseline_.adaptive)obs_data_set_bool(d,"adaptive_buffer",a.adaptive);
        if(!a.sameTransition(baseline_)){
            obs_data_set_string(d,"alternate_prompt",a.alternate.toUtf8().constData());
            obs_data_set_double(d,"prompt_transition_start",a.start);obs_data_set_double(d,"prompt_transition_end",a.end);
            obs_data_set_double(d,"prompt_mix_from",a.from);obs_data_set_double(d,"prompt_mix_to",a.to);
            obs_data_set_bool(d,"prompt_transition_smooth",a.smooth);
            obs_data_set_bool(d,"prompt_canvas_enabled",a.canvas);
            obs_data_set_string(d,"prompt_c",a.c.toUtf8().constData());obs_data_set_string(d,"prompt_d",a.d.toUtf8().constData());
            obs_data_set_double(d,"prompt_canvas_x0",a.x0);obs_data_set_double(d,"prompt_canvas_y0",a.y0);
            obs_data_set_double(d,"prompt_canvas_x1",a.x1);obs_data_set_double(d,"prompt_canvas_y1",a.y1);
        }
        obs_source_update(s.get(),d);obs_data_release(d);load(read(s.get()));refreshStatus();
    }
    void command(const char* key){
        auto s=source();if(!s)return;
        const bool emergency=!std::strcmp(key,"stop")||!std::strcmp(key,"finish_segment");
        if(!emergency&&(dirty_||!obs_source_active(s.get())||!obs_source_enabled(s.get())))return;
        auto* props=obs_source_properties(s.get());
        if(props){if(auto* p=obs_properties_get(props,key))obs_property_button_clicked(p,s.get());obs_properties_destroy(props);}
        refreshStatus();
    }
    void refreshStatus(){
        auto s=source();
        bool active=s&&obs_source_active(s.get())&&obs_source_enabled(s.get());
        bool continuous=false,called=false;
        if(s){
            if(!dirty_){const auto current=read(s.get());if(!(current==baseline_))load(current);}
            calldata_t d{};called=proc_handler_call(obs_source_get_proc_handler(s.get()),"sound_diffusion_status_v3",&d);
            if(called){
                continuous=calldata_bool(&d,"continuous");
                auto* msg=calldata_string(&d,"message");
                auto* stage=calldata_string(&d,"stage");
                message_->setText(QString::fromUtf8(msg?msg:"Ready")+QStringLiteral(" · ")+QString::fromUtf8(stage?stage:"idle"));
                progress_->setValue(int(std::clamp<long long>(calldata_int(&d,"progress"),0,100)));
                telemetry_->setText(QString("%1 s played · %2 underruns\nBuffer %3 s · Next %4\nLast generation %5 ms")
                    .arg(calldata_int(&d,"played_ms")/1000.,0,'f',1).arg(calldata_int(&d,"underruns"))
                    .arg(calldata_int(&d,"buffer_ms")/1000.,0,'f',1)
                    .arg(calldata_bool(&d,"next_ready")?QString("%1 s ready").arg(calldata_int(&d,"next_ms")/1000.,0,'f',1):QString("not ready"))
                    .arg(calldata_int(&d,"generation_ms")));
            }
            calldata_free(&d);
            calldata_t b{};
            if(proc_handler_call(obs_source_get_proc_handler(s.get()),"sound_diffusion_buffer_v1",&b)&&calldata_bool(&b,"adaptive")){
                telemetry_->setText(telemetry_->text()+QString("\nReserve %1 s · %2/%3 clips%4")
                    .arg(calldata_int(&b,"reserve_ms")/1000.,0,'f',1)
                    .arg(calldata_int(&b,"queued_clips")).arg(calldata_int(&b,"target_clips"))
                    .arg(calldata_bool(&b,"prefilling")?" · Prefilling":""));
            }
            calldata_free(&b);
        }
        if(!called){message_->setText(s?"Status unavailable":"Select an Audio Diffusion source");progress_->setValue(0);telemetry_->clear();}
        else if(!active)message_->setText("Inactive or disabled · "+message_->text());
        transition_->setEnabled(bool(s));prompt_->setEnabled(bool(s));duration_->setEnabled(bool(s));steps_->setEnabled(bool(s));adaptive_->setEnabled(bool(s));models_->setEnabled(bool(s)&&!dirty_);
        apply_->setEnabled(bool(s)&&dirty_);revert_->setEnabled(bool(s)&&dirty_);
        generate_->setEnabled(active&&called&&!dirty_);continuous_->setEnabled(active&&called&&!dirty_&&!continuous);
        finish_->setEnabled(active&&continuous);stop_->setEnabled(bool(s)&&called);replay_->setEnabled(active&&called&&!dirty_);
    }
    void pickModels(){
        auto s=source();if(!s||dirty_)return;
        auto* d=obs_source_get_settings(s.get());auto path=QString::fromUtf8(obs_data_get_string(d,"models_dir"));obs_data_release(d);
        if(!QFileInfo(path).isDir())path=QString::fromStdString(sound_preferences::model_directory("sa3","sa3-gguf"));
        const auto chosen=QFileDialog::getExistingDirectory(this,"Stable Audio 3 model directory",path);
        if(chosen.isEmpty()||obs_source_removed(s.get())||selected_!=QString::fromUtf8(obs_source_get_uuid(s.get())))return;
        d=obs_data_create();obs_data_set_string(d,"models_dir",chosen.toUtf8().constData());obs_source_update(s.get(),d);obs_data_release(d);
        notice_->setText("Model directory updated");refreshStatus();
    }
public:
    explicit DiffusionPanel(QWidget* parent=nullptr):QWidget(parent){
        auto* outer=new QVBoxLayout(this);outer->setContentsMargins(0,0,0,0);
        auto* scroll=new QScrollArea(this);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);outer->addWidget(scroll);
        auto* content=new QWidget;scroll->setWidget(content);
        auto* v=new QVBoxLayout(content);v->setContentsMargins(6,6,6,6);v->setSpacing(5);
        auto button=[&](QLayout* row,const char* name,const char* title,auto handler){
            auto* b=new QPushButton(title);b->setObjectName(name);row->addWidget(b);connect(b,&QPushButton::clicked,this,handler);return b;
        };
        picker_=new QComboBox;picker_->setObjectName("diffusion_source");v->addWidget(picker_);
        connect(picker_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{choose();});
        message_=new QLabel;message_->setTextFormat(Qt::PlainText);message_->setWordWrap(true);v->addWidget(message_);
        progress_=new QProgressBar;progress_->setRange(0,100);v->addWidget(progress_);
        telemetry_=new QLabel;telemetry_->setObjectName("diffusion_telemetry");telemetry_->setWordWrap(true);v->addWidget(telemetry_);
        auto* transport=new QHBoxLayout;v->addLayout(transport);
        generate_=button(transport,"diffusion_generate","Generate",[this]{command("generate");});
        continuous_=button(transport,"diffusion_continuous","Continuous",[this]{command("continuous");});
        auto* endings=new QHBoxLayout;v->addLayout(endings);
        finish_=button(endings,"diffusion_finish","Finish segment",[this]{command("finish_segment");});
        stop_=button(endings,"diffusion_stop","Stop",[this]{command("stop");});
        replay_=button(endings,"diffusion_replay","Replay",[this]{command("replay");});
        v->addWidget(new QLabel("Prompt"));
        prompt_=new QPlainTextEdit;prompt_->setObjectName("diffusion_prompt");prompt_->setFixedHeight(86);v->addWidget(prompt_);
        transition_=new QGroupBox("Prompt transition");auto* form=new QFormLayout(transition_);
        alternate_=new QPlainTextEdit;alternate_->setObjectName("diffusion_alternate_prompt");
        alternate_->setPlaceholderText("Optional second prompt");alternate_->setFixedHeight(64);
        form->addRow(alternate_);
        auto percent=[&](const char* name,const char* title){
            auto* field=new QDoubleSpinBox;field->setObjectName(name);field->setRange(0,100);
            field->setDecimals(2);field->setSuffix(" %");form->addRow(title,field);
            return field;
        };
        start_=percent("diffusion_transition_start","Start");
        end_=percent("diffusion_transition_end","End");end_->setValue(100);
        from_=percent("diffusion_mix_from","B mix from");
        to_=percent("diffusion_mix_to","B mix to");to_->setValue(100);
        smooth_=new QCheckBox("Smooth curve");smooth_->setObjectName("diffusion_transition_smooth");form->addRow(smooth_);
        canvas_=new QCheckBox("Four-prompt canvas");canvas_->setObjectName("diffusion_canvas_enabled");form->addRow(canvas_);
        canvas_fields_=new QWidget;auto* fields=new QFormLayout(canvas_fields_);fields->setContentsMargins(0,0,0,0);
        auto text=[&](const char* name,const char* hint){
            auto* field=new QPlainTextEdit;field->setObjectName(name);field->setPlaceholderText(hint);
            field->setFixedHeight(54);fields->addRow(field);return field;
        };
        c_=text("diffusion_prompt_c","C — bottom left");d_=text("diffusion_prompt_d","D — bottom right");
        endpoint_=new QComboBox;endpoint_->setObjectName("diffusion_canvas_endpoint");endpoint_->addItems({"Edit start","Edit end"});fields->addRow(endpoint_);
        pad_=new PromptCanvasPad;pad_->setObjectName("diffusion_canvas_pad");fields->addRow(pad_);
        auto axis=[&](const char* name,const char* title,double initial){
            auto* field=new QDoubleSpinBox;field->setObjectName(name);field->setRange(0,100);field->setDecimals(2);
            field->setSuffix(" %");field->setValue(initial);fields->addRow(title,field);return field;
        };
        x0_=axis("diffusion_canvas_x0","Start X",0);y0_=axis("diffusion_canvas_y0","Start Y",0);
        x1_=axis("diffusion_canvas_x1","End X",100);y1_=axis("diffusion_canvas_y1","End Y",100);
        pad_->onEdit=[this](double x,double y){
            const bool ending=endpoint_->currentIndex()==1;
            auto* a=ending?x1_:x0_;auto* b=ending?y1_:y0_;
            {QSignalBlocker block(a);QSignalBlocker blockB(b);a->setValue(x);b->setValue(y);}
            changed();
        };
        form->addRow(canvas_fields_);
        canvas_fields_->hide();
        v->addWidget(transition_);
        connect(alternate_,&QPlainTextEdit::textChanged,this,[this]{changed();});
        connect(smooth_,&QCheckBox::toggled,this,[this]{changed();});
        auto* controls=new QHBoxLayout;v->addLayout(controls);
        duration_=new QDoubleSpinBox;duration_->setDecimals(2);duration_->setRange(1,60);duration_->setSuffix(" s");controls->addWidget(new QLabel("Duration"));controls->addWidget(duration_);
        steps_=new QSpinBox;steps_->setRange(1,32);controls->addWidget(new QLabel("Steps"));controls->addWidget(steps_);
        adaptive_=new QCheckBox("Adaptive reserve (longer startup)");adaptive_->setObjectName("diffusion_adaptive");v->addWidget(adaptive_);
        auto* edit=new QHBoxLayout;v->addLayout(edit);
        apply_=button(edit,"diffusion_apply","Apply",[this]{apply();});
        revert_=button(edit,"diffusion_revert","Revert",[this]{auto s=source();if(s)load(read(s.get()));refreshStatus();});
        models_=button(v,"diffusion_models","Model directory…",[this]{pickModels();});
        notice_=new QLabel;notice_->setWordWrap(true);v->addWidget(notice_);v->addStretch(1);
        connect(prompt_,&QPlainTextEdit::textChanged,this,[this]{changed();});
        connect(duration_,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this]{changed();});
        connect(steps_,qOverload<int>(&QSpinBox::valueChanged),this,[this]{changed();});
        connect(adaptive_,&QCheckBox::toggled,this,[this]{changed();});
        for(auto* field:{start_,end_,from_,to_})connect(field,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this]{changed();});
        connect(canvas_,&QCheckBox::toggled,this,[this]{changed();});
        connect(c_,&QPlainTextEdit::textChanged,this,[this]{changed();});
        connect(d_,&QPlainTextEdit::textChanged,this,[this]{changed();});
        for(auto* field:{x0_,y0_,x1_,y1_})connect(field,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this]{changed();});
        connect(endpoint_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{refreshCanvas();});
        timer_=new QTimer(this);timer_->setInterval(500);connect(timer_,&QTimer::timeout,this,[this]{refreshSources();refreshStatus();});
        refreshSources();refreshStatus();
    }
    void showEvent(QShowEvent* e)override{QWidget::showEvent(e);refreshSources();refreshStatus();timer_->start();}
    void hideEvent(QHideEvent* e)override{timer_->stop();QWidget::hideEvent(e);}
};
