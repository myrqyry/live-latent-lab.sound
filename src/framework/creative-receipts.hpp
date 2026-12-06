#pragma once
#include <array>
#include <cstdint>
#include <cstring>
// Source-local bounded receipts; caller serializes with its existing job mutex.
// Terminal outcomes are immutable. IDs are never used outside their source instance.
namespace lll_creative {
class Receipts {
 struct Row {uint64_t id=0;const char*state="unknown";bool terminal=false;};
 std::array<Row,16> rows_{};
 size_t next_=0;
public:
 void admit(uint64_t id){rows_[next_]={id,"queued",false};next_=(next_+1)%rows_.size();}
 void set(uint64_t id,const char*state,bool terminal=false){
  for(auto&r:rows_)if(id&&r.id==id&&!r.terminal){r.state=state;r.terminal=terminal;return;}
 }
 const char* get(uint64_t id) const {
  for(const auto&r:rows_)if(id&&r.id==id)return r.state;
  return "unknown";
 }
};
}
