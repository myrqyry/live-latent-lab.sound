// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace stts {
// Observe only current, fresh partials on the explicitly selected input.
// The first snapshot, resets and reattachment are baselines, not events.
// One event per partial run, including while idle.
class BargeIn {
    bool bound_=false,partial_=false;
    uint64_t sequence_=0,revision_=0;
public:
    void reset(){bound_=false;partial_=false;sequence_=revision_=0;}
    bool observe(bool connected,uint64_t sequence,uint64_t revision,bool partial){
        if(!connected){reset();return false;}
        if(!bound_||sequence<sequence_||revision<revision_){
            bound_=true;sequence_=sequence;revision_=revision;partial_=partial;
            return false;
        }
        const bool fresh=revision>revision_;
        if(sequence>sequence_)partial_=false;
        sequence_=sequence;revision_=revision;
        if(!partial){partial_=false;return false;}
        if(!fresh)return false;
        const bool event=!partial_;partial_=true;return event;
    }
};
}
