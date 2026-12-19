#pragma once
#include <cstdint>
#include <string>

namespace blitz::lan {
void FinalWhistle();
void PollPeer();
std::string PingLabel();
std::string RematchLabel();
void ToggleRematch();
}
