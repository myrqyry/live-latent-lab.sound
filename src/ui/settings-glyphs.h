#pragma once
// Native settings glyphs: standard QIcon pixmaps, no custom icon engine or
// external theme dependency. Draw at device resolution using native ink roles.
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QWidget>
#include <QEvent>
#include <QTimer>
#include <functional>
namespace settings_glyphs {
namespace { // Keep the QObject vtable local to its owning plugin module.
// Keep ordinary QIcon pixmaps refreshed when OBS changes its appearance.
// Lifetime is tied to the extension page, not the host navigation widget.
class PaletteWatch final : public QObject {
public:
    PaletteWatch(QWidget *target,QObject *owner,std::function<void()> refresh)
        :QObject(owner),refresh_(std::move(refresh)){target->installEventFilter(this);}
protected:
    bool eventFilter(QObject *,QEvent *event)override{
        switch(event->type()){
        case QEvent::PaletteChange:case QEvent::ApplicationPaletteChange:
        case QEvent::StyleChange:case QEvent::ScreenChangeInternal:
            if(!queued_){queued_=true;QTimer::singleShot(0,this,[this]{queued_=false;refresh_();});}
            break;
        default:break;
        }
        return false;
    }
private:
    std::function<void()> refresh_;bool queued_=false;
};
inline QIcon icon(const QWidget *widget,const QString &id,bool navigation=false){
    QIcon result;
    const auto palette=widget->palette();
    for(qreal dpr:{1.,2.,widget->devicePixelRatioF()})for(auto mode:{QIcon::Normal,QIcon::Active,QIcon::Selected,QIcon::Disabled}){
        QPixmap pix(qRound(16*dpr),qRound(16*dpr));pix.setDevicePixelRatio(dpr);pix.fill(Qt::transparent);
        const auto role=mode==QIcon::Selected&&navigation?QPalette::HighlightedText:navigation?QPalette::Text:QPalette::WindowText;
        QPainter p(&pix);p.setRenderHint(QPainter::Antialiasing);p.scale(16./24,16./24);
        QPen pen(palette.color(mode==QIcon::Disabled?QPalette::Disabled:QPalette::Active,role),1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);p.setPen(pen);p.setBrush(Qt::NoBrush);
        auto line=[&](qreal x,qreal y,qreal a,qreal b){p.drawLine(QPointF(x,y),QPointF(a,b));};
        auto dot=[&](qreal x,qreal y){p.drawEllipse(QPointF(x,y),1.8,1.8);};
        if(id=="aftermarket"||id=="Panels"){
            p.drawRoundedRect(QRectF(3,3.5,18,17),2.5,2.5);line(8.5,4,8.5,20);line(3.5,11.5,8.5,11.5);line(11,9,14,9);dot(16,9);line(18,9,19,9);line(11,15,12,15);dot(14,15);line(16,15,19,15);
        }else if(id=="lab"||id=="Sight"||id=="lll.sight"){
            QPainterPath path;path.moveTo(12,3);path.lineTo(20,7.5);path.lineTo(20,16.5);path.lineTo(12,21);path.lineTo(4,16.5);path.lineTo(4,7.5);path.closeSubpath();p.drawPath(path);line(4,7.5,12,12);line(20,7.5,12,12);line(12,12,12,21);if(id=="lab"){p.drawEllipse(QPointF(12,12),3.3,3.3);}
        }else if(id=="Sound"||id=="lll.sound"||id=="Mixer"){
            for(int i=0;i<5;++i){const int h=(i==2?8:i%2?5:2);line(4+4*i,12-h,4+4*i,12+h);}
        }else if(id=="Appearance"){
            p.drawRoundedRect(QRectF(3,4,18,16),3,3);line(3.5,9,20.5,9);dot(7,6.5);line(8,14,16,14);line(8,17,13,17);
        }else if(id=="Gradients"){
            p.drawRoundedRect(QRectF(3,5,18,14),3,3);for(int i=0;i<4;++i)line(6+i*4,8,6+i*4,16-i*1.8);
        }else if(id=="Menus"){
            for(int i=0;i<3;++i){dot(5,6+6*i);line(9,6+6*i,20,6+6*i);}
        }else{
            p.drawRoundedRect(QRectF(3,6,18,12),3,3);for(int i=0;i<3;++i)p.drawRoundedRect(QRectF(5.5+i*5,9,3,6),1,1);
        }
        p.end();result.addPixmap(pix,mode);
    }
    return result;
}
}
} // namespace settings_glyphs
