#include "basic_pitch.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace Bpvp;
int main(){
 assert(frameToSeconds(142)==36164.0/22050);
 Matrix frames(160),onsets(160);
 for(size_t p:{size_t(39),size_t(43),size_t(46)}){
  onsets[130][p]=.9;
  for(size_t i=130;i<155;++i)frames[i][p]=.8;
 }
 auto notes=getNotes(frames,onsets,false,88,.3,.5,.08,3,{},{},false);
 auto all=flatten(notes,frameToSeconds(160));
 assert(all.size()==3);
 assert(all[0].midi==60&&all[1].midi==64&&all[2].midi==67);
 assert(all[0].start==frameToSeconds(130));
 auto bytes=midi_file(all);
 assert(bytes.substr(0,4)=="MThd"&&bytes.substr(14,4)=="MTrk");
 assert(flatten(notes,frameToSeconds(140))[0].end==frameToSeconds(140));
 assert(midi_file({}).size()>22);
 std::puts("BASIC_PITCH_POSTPROCESS_PASS");
}
