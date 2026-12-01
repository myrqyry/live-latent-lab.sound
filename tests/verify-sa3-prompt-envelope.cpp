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
    std::cout<<"SA3_PROMPT_ENVELOPE pass=1\n";
}
