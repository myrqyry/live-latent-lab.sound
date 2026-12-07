#include "framework/audio-pressure.hpp"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s\n",#x);return 1;}}while(false)
int main(){
 using namespace lll_gpu_init;
 CHECK(adaptive_cadence_enabled(nullptr));
 CHECK(adaptive_cadence_enabled("1"));
 CHECK(!adaptive_cadence_enabled("0"));
 CHECK(!adaptive_cadence_enabled(""));
 CHECK(!adaptive_cadence_enabled("invalid"));

 char tmp[]="/tmp/lll-pressure-unit.XXXXXX";
 CHECK(mkdtemp(tmp));CHECK(setenv("LLL_GPU_INIT_LOCK_DIR",tmp,1)==0);
 {
  AudioPressure pressure;
  Lease reader,init;
  CHECK(init.try_acquire()==Admission::acquired);
  pressure.observe(64);CHECK(reader.try_pressure(true)==Admission::acquired);reader.release();
  pressure.observe(65);CHECK(reader.try_pressure(true)==Admission::busy);
  for(int i=0;i<7;++i)pressure.observe(54);
  CHECK(reader.try_pressure(true)==Admission::busy);
  pressure.observe(56);
  for(int i=0;i<7;++i)pressure.observe(55);
  CHECK(reader.try_pressure(true)==Admission::busy);
  pressure.observe(55);CHECK(reader.try_pressure(true)==Admission::acquired);reader.release();
  pressure.observe(80);CHECK(reader.try_pressure(true)==Admission::busy);
  pressure.reset();CHECK(reader.try_pressure(true)==Admission::acquired);reader.release();
  pressure.observe(75);CHECK(reader.try_pressure(true)==Admission::busy);
 }
 // Streaming RVC has a 150 ms hop, not DAC44's 75 ms budget.
 {
  AudioPressure pressure(100,75);
  Lease observer;
  CHECK(!pressure.observe(99));CHECK(observer.try_pressure(true)==Admission::acquired);observer.release();
  CHECK(pressure.observe(100));CHECK(observer.try_pressure(true)==Admission::busy);
  for(int i=0;i<7;++i)CHECK(pressure.observe(75));
  CHECK(pressure.observe(76)); // hysteresis band interrupts recovery
  for(int i=0;i<7;++i)CHECK(pressure.observe(75));
  CHECK(!pressure.observe(75));CHECK(observer.try_pressure(true)==Admission::acquired);observer.release();
  CHECK(pressure.observe(120));
 }
 Lease reader;CHECK(reader.try_pressure(true)==Admission::acquired);reader.release();
 unlink((std::string(tmp)+"/lll-gpu-init-v1.lock").c_str());
 unlink((std::string(tmp)+"/lll-gpu-audio-pressure-v1.lock").c_str());rmdir(tmp);
 puts("AUDIO_PRESSURE_PASS");
}
