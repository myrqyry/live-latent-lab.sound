#pragma once
#include "note_conversion.hpp"
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
namespace Bpvp {
struct MidiNote {double start,end;int midi,velocity;};
inline std::vector<MidiNote> flatten(const std::vector<std::vector<Note>>& voices,double duration){
 std::vector<MidiNote> out;
 for(auto& voice:voices)for(auto& n:voice){
  if(!std::isfinite(n.start)||!std::isfinite(n.end)||!std::isfinite(n.pitch)||!std::isfinite(n.amplitude)||n.pitch<=0)throw std::runtime_error("invalid decoded note");
  double start=std::max(0.,n.start),end=std::min(duration,n.end);
  if(end<=start)continue;
  int midi=int(std::lround(69+12*std::log2(n.pitch/440.)));
  if(midi<21||midi>108)throw std::runtime_error("note out of model range");
  out.push_back({start,end,midi,std::clamp(int(std::lround(n.amplitude*127)),1,127)});
 }
 std::sort(out.begin(),out.end(),[](const auto&a,const auto&b){return a.start!=b.start?a.start<b.start:a.midi<b.midi;});
 return out;
}
inline void big(std::string& out,uint32_t n,int bytes){for(int i=bytes-1;i>=0;--i)out.push_back(char((n>>(i*8))&255));}
inline void vlq(std::string& out,uint32_t n){
 if(n>0xfffffff)throw std::runtime_error("MIDI delta too large");
 unsigned char data[4];int i=0;data[i++]=n&127;while((n>>=7))data[i++]=(n&127)|128;while(i)out.push_back(char(data[--i]));
}
inline std::string midi_file(const std::vector<MidiNote>& notes){
 // 1000 PPQN at 60 BPM: one tick per millisecond. No inferred tempo.
 struct Event{uint32_t tick;int pitch,velocity;};
 std::vector<Event> events;events.reserve(notes.size()*2);
 for(auto& n:notes){
  if(!std::isfinite(n.start)||!std::isfinite(n.end)||n.start<0||n.end<=n.start||n.end>3600||n.midi<0||n.midi>127||n.velocity<1||n.velocity>127)throw std::runtime_error("invalid MIDI note");
  auto start=uint32_t(std::llround(n.start*1000)),end=std::max(start+1,uint32_t(std::llround(n.end*1000)));
  events.push_back({start,n.midi,n.velocity});events.push_back({end,n.midi,0});
 }
 std::sort(events.begin(),events.end(),[](auto&a,auto&b){if(a.tick!=b.tick)return a.tick<b.tick;if(bool(a.velocity)!=bool(b.velocity))return !a.velocity;return a.pitch<b.pitch;});
 std::string track;track.append("\x00\xff\x51\x03\x0f\x42\x40",7);
 uint32_t prev=0;
 for(auto& e:events){vlq(track,e.tick-prev);prev=e.tick;track.push_back(char(e.velocity?0x90:0x80));track.push_back(char(e.pitch));track.push_back(char(e.velocity));}
 track.append("\x00\xff\x2f\x00",4);
 std::string out="MThd";big(out,6,4);big(out,0,2);big(out,1,2);big(out,1000,2);out+="MTrk";big(out,uint32_t(track.size()),4);out+=track;return out;
}
}
