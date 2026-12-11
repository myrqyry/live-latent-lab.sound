#pragma once
#include "../runtime/realtime-handoff.hpp"

namespace sound_nam {
// Preserve the historical API and null-as-clear behavior.
template<class T> using Handoff =
    starter::runtime::RealtimeHandoff<T, starter::runtime::NullPublication::clear>;
}
