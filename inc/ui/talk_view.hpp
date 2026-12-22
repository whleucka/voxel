#pragma once

#include "npc/dialogue.hpp"
#include <cstdint>

struct TalkAction {
  bool more = false;  // "Tell me more"
  bool close = false;
};

// The box along the bottom of the screen while talking to a villager.
TalkAction drawTalk(uint32_t variant, const Talk &talk);
