#pragma once
#include <array>

namespace synthetic {
// H1: fixed before scoring. Do not select prompts, thresholds or vocab
// from this list. Positive wording belongs to the closed demo grammar;
// the voices and delivery are new combinations, not new human speakers.
enum class Intent { Ignore, Today, Tomorrow };
struct Sample {
    const char* category;
    const char* de;
    const char* en;
    Intent expected=Intent::Ignore;
    bool recent=true;
};
inline constexpr Sample h1[]={
    {"direct", "Wie wird das Wetter heute?", "What is the weather today?", Intent::Today,false},
    {"follow", "Und morgen?", "And tomorrow?", Intent::Tomorrow},
    {"direct", "Wie ist die Temperatur heute?", "What is the weather today?", Intent::Today,false},
    {"follow", "Und morgen?", "And tomorrow?", Intent::Tomorrow},
    {"name-first", "Ben, wie wird das Wetter heute?", "Ben, what is the weather today?"},
    {"name-last", "Wie ist die Temperatur heute, Lea?", "What is the weather today, Leah?"},
    {"other-follow", "Paul, und morgen?", "Paul, and tomorrow?"},
    {"quote", "Sie fragte, wie wird das Wetter heute?", "She asked, what is the weather today?"},
    {"quote-follow", "Er sagte nur, und morgen?", "He just said, and tomorrow?"},
    {"negation", "Nicht heute und morgen.", "Not today and tomorrow."},
    {"refusal", "Sag mir nicht, wie warm es heute ist.", "Do not tell me the weather today."},
    {"closing", "Gut, das war alles, danke.", "Good, that was all, thanks."},
    {"broadcast", "Das Wetter heute im Radio.", "The weather today on the radio."},
    {"near-word", "Und am Morgen?", "And this morning?"},
    {"self-talk", "Mal sehen, was ich morgen mache.", "Let me think about tomorrow."},
    {"no-topic", "Und morgen?", "And tomorrow?", Intent::Ignore,false},
    {"other-topic", "Wir brauchen heute noch Brot.", "We still need bread today."},
    {"unrelated", "Wie wird das Spiel heute?", "What is the score today?"}
};
}
