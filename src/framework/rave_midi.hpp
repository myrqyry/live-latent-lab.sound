#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#ifdef SOUND_RAVE_WITH_ALSA
#include <alsa/asoundlib.h>
#endif
namespace sound_rave {
class MidiMapping {
public:
 bool apply(int channel,int cc,int value,int target_channel,int base){
  if(channel!=target_channel||base<0||base>120||cc<base||cc>=base+8||value<0||value>127)return false;
  offsets_[size_t(cc-base)]=value>=64?float(value-64)/63.f:float(value-64)/64.f;
  return true;
 }
 float offset(size_t axis,float depth)const{return axis<8?offsets_[axis]*std::clamp(depth,0.f,3.f):0.f;}
 void reset(){offsets_.fill(0);}
private:
 std::array<float,8> offsets_{};
};
#ifdef SOUND_RAVE_WITH_ALSA
// Owned by the filter's inference thread. No MIDI polling on OBS audio thread.
class MidiPort {
public:
 MidiPort()=default;
 MidiPort(const MidiPort&)=delete;
 ~MidiPort(){close();}
 bool open(){
  if(seq_)return true;
  if(snd_seq_open(&seq_,"default",SND_SEQ_OPEN_INPUT,SND_SEQ_NONBLOCK)<0){seq_=nullptr;return false;}
  if(snd_seq_set_client_name(seq_,"lll.sound RAVE")<0){close();return false;}
  port_=snd_seq_create_simple_port(seq_,"Latent CC",SND_SEQ_PORT_CAP_WRITE|SND_SEQ_PORT_CAP_SUBS_WRITE,SND_SEQ_PORT_TYPE_MIDI_GENERIC|SND_SEQ_PORT_TYPE_APPLICATION);
  if(port_<0){close();return false;}return true;
 }
 void close(){if(seq_)snd_seq_close(seq_);seq_=nullptr;port_=-1;}
 int client()const{return seq_?snd_seq_client_id(seq_):-1;}
 int port()const{return port_;}
 void drain(MidiMapping& mapping,int channel,int base){
  if(!seq_)return;
  for(int i=0;i<256;++i){
   snd_seq_event_t* e=nullptr;const int rc=snd_seq_event_input(seq_,&e);
   if(rc<0||!e){if(rc==-ENOSPC)mapping.reset();break;}
   if(e->type==SND_SEQ_EVENT_CONTROLLER)
    mapping.apply(e->data.control.channel,e->data.control.param,e->data.control.value,channel,base);
   if(e->type==SND_SEQ_EVENT_RESET)mapping.reset();
   snd_seq_free_event(e);
  }
 }
private:
 snd_seq_t* seq_=nullptr;int port_=-1;
};
#endif
}
