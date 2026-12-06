#include "engines/micro_dtln.hpp"
#include "tensorflow/lite/micro/examples/dtln/dtln_inout_data.h"
#include <cassert>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>
int main() {
    stts::micro::DtlnStage model;
    assert(model.initialize());
    stts::micro::DtlnStage::Frame output{};
    assert(!model.process(nullptr,257,output));
    assert(!model.process(feature_data,256,output));
    assert(model.process(feature_data,257,output));
    assert(std::equal(output.begin(), output.end(), golden_ref));
    std::vector<double> ms;
    for(int i=0;i<500;++i){
        const auto begin=std::chrono::steady_clock::now();
        assert(model.process(feature_data,257,output));
        ms.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
    }
    assert(model.reset());
    assert(model.process(feature_data,257,output));
    assert(std::equal(output.begin(),output.end(),golden_ref));
    std::sort(ms.begin(),ms.end());
    std::printf("DTLN_STAGE_PASS arena=%zu p50_ms=%.3f p95_ms=%.3f\n",model.arena_used_bytes(),ms[249],ms[474]);
}
