#pragma once

namespace fixes::dialogexit {
// Right mouse button leaves an NPC conversation (the topic choice screen), as its Back does.
void Install();
// Probes (dialogexittest): the conversation's topic choice was drawn with its options up within the last 150 ms; how
// many right clicks DS2Fix turned into the conversation's Back so far. Any thread.
bool ConversationUp();
unsigned Backs();
}  // namespace fixes::dialogexit
