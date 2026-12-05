#include "framework/dac44-hop-trace.hpp"
#include <cstdio>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);return 1;}}while(false)
int main(){
    sound_dac44::HopTrace<3> trace;
    trace.record(7,100,51.25);
    trace.record(8,200,65.5);
    trace.record(9,300,73.0);
    trace.record(10,400,82.0);
    CHECK(trace.size()==3&&trace.dropped()==1);
    CHECK(trace[0].hop==7&&trace[0].finished_ns==100&&trace[0].ms==51.25);
    CHECK(trace[2].hop==9&&trace[2].finished_ns==300&&trace[2].ms==73.0);
    std::puts("DAC_HOP_TRACE_CONTRACT_PASS");
}
