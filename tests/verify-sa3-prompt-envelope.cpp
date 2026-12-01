#include "framework/sa3_prompt_envelope.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){
    using namespace sound_prompt;
    Envelope e;
    assert(build(4,8,0,100,0,100,false,e));
    assert(e.count==2&&e.points[0]==4&&e.points[1]==0&&e.points[2]==8&&e.points[3]==1);
    assert(build(4,8,25,75,20,80,true,e));
    assert(e.count==17&&e.points[0]==5&&e.points[1]==.2f&&e.points[32]==7&&e.points[33]==.8f);
    assert(std::abs(e.points[17]-.5f)<1e-6);
    assert(build(0,12,20,80,100,0,false,e)&&e.points[1]==1&&e.points[3]==0);
    assert(build(0,12,0,100,50,50,false,e)&&e.points[1]==.5f&&e.points[3]==.5f);
    auto saved=e;
    assert(!build(4,8,90,10,0,100,false,e)&&e.points==saved.points);
    assert(!build(4,4,0,100,0,100,false,e));
    assert(!build(0,8,0,100,NAN,100,false,e));
    std::array<Envelope,3> xy{};
    assert(build_canvas(4,12,25,75,0,0,100,100,false,xy));
    for(const auto& lane:xy)assert(lane.count==17&&lane.points[0]==6&&lane.points[32]==10);
    for(unsigned i=0;i<17;++i){
        float t=float(i)/16,sum=0;
        assert(std::abs(xy[0].points[2*i+1]-t*(1-t))<1e-6);
        assert(std::abs(xy[1].points[2*i+1]-t*(1-t))<1e-6);
        assert(std::abs(xy[2].points[2*i+1]-t*t)<1e-6);
        for(const auto& lane:xy)sum+=lane.points[2*i+1];
        assert(sum>=0&&sum<=1.000001f);
    }
    assert(build_canvas(0,4,0,100,50,50,50,50,true,xy));
    for(const auto& lane:xy)for(unsigned i=0;i<lane.count;++i)assert(lane.points[2*i+1]==.25f);
    auto saved_canvas=xy;
    assert(!build_canvas(0,4,0,100,101,50,0,0,false,xy)&&xy[0].points==saved_canvas[0].points);
    assert(!build_canvas(0,4,90,10,0,0,0,0,false,xy));
    assert(!build_canvas(0,4,0,100,0,NAN,0,0,false,xy));
    std::cout<<"SA3_PROMPT_CANVAS pass=1\n";
    std::cout<<"SA3_PROMPT_ENVELOPE pass=1\n";
}
