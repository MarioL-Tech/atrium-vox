# Virtual Vox · voice conversation

**Owner-operated Linux preview.** Unlike `virtual-vox` and the private
display trial, this app can open the real default microphone and play
real sound. Use it alone in a quiet room. It cannot tell who spoke or
distinguish a nearby voice, a recording or a TV from you. Do not use
it for secrets. It does not listen on startup.

## First run

Use an existing, trusted Relay checkout with its scoped
`speech/session.sh` and a matching debug binary, and a local
**multilingual** whisper.cpp model. The checked example uses Small,
not the English-only variant. Keep weights and account data out of
both project trees. Nothing downloads or signs in for you.

On NixOS the [allowlisted development shell](nix.md) has a separate
`talk` target. In the Vox checkout, with dependencies available:

```bash
src=$(bash nix/export.sh) || exit 1
nix develop "path:$src#talk"
```

On other Linux distributions use Bash, C++17, pkg-config, SDL2,
SDL2_ttf, whisper.cpp, eSpeak NG with German and English data,
libsamplerate, nlohmann/json, Python 3 and fontconfig with a sans font.
Build once, then launch from a private terminal:

```bash
export VOX_RELAY_ROOT=/absolute/path/to/atrium-relay
export VOX_WHISPER_MODEL=/absolute/path/to/ggml-small.bin
bash build.sh talk
bash talk.sh --offline
```

1. **Offline** means real local recognition and a real disposable Relay
   session with a synthetic Actuarius responder. It still uses your mic
   after opt-in. The reply demonstrates history, not actual weather.
2. Select **DE** or **EN** (Tab). Output starts as **text only**.
   For a non-private test, press **O** to cycle named outputs. Verify
   the device, then press **P** to allow public speech. O clears that
   permission, even when choosing another output. There is no automatic
   speaker selection or automatic fallback. For private replies stay
   text only: the app cannot verify headphones.
3. Read the disclosure. Click **Allow listening and text sharing** (C),
   then **Begin session** (Enter). Wait for the pink **Listening** label
   before speaking. One opt-in covers multiple utterances in this short
   session. Pause for about 800 ms to finish each utterance.
4. Try *Wie ist die Temperatur heute?* Wait for **Listening** again,
   then ask *Und morgen?* No repeated wake word or Start. In English,
   try *What is the weather today?* then *And tomorrow?* Relay decides
   locally whether a final transcript is eligible. Acknowledgements,
   unrelated or ambiguous input may be ignored. This is a conservative
   question and follow-up filter, not general speaker identification.
5. **X** stops, **M** mutes and ends, **Esc** exits. Ending closes
   capture, playback and the chat scope. It cannot retract text already
   sent. No automatic replay, restart or reconnect. Relaunch for a new
   conversation. The mouse wheel and arrow keys scroll the reply.

A session expires after 30 seconds from Relay readiness or the last
admitted question, including processing and playback, and at most
five minutes or 30 candidates. Ignored questions never buy extra
time. The mic is closed while decoding, waiting and speaking. This
is half-duplex: use Stop to interrupt playback, not voice. There is
a brief settling pause, not acoustic echo cancellation. A prolonged
display stall, focus loss or moving the window during a session ends it.

## Optional ChatGPT

Only the owner should run `bash talk.sh --chatgpt`. This requires
Relay's separately configured owner access. Relay asks for typed
confirmation on the private foreground terminal before the window
opens. Declining or timing out opens no listening session. The window
still requires its own consent and explicit Start.

**Eligible final text and session context go to OpenAI in this mode.**
The on-device speech detector and local CPU recognizer can make mistakes.
All final candidates go by private pipes to local Relay for its eligibility
check. Vox sends no audio to Relay or the provider, saves no recordings,
does not receive account credentials and exposes no tools or spoken
approvals. No permanent service is started. In-memory buffers are not
a secure-erasure guarantee.

Speech is local eSpeak NG, not a cloud voice. Very long, sensitive-looking
or unsupported answers stay text only and end speech permission. Local
filters do not guarantee privacy. OS audio routing can change outside
Vox; check the actual output before enabling public speech. A lost
device ends the session rather than switching devices.

## Synthetic checks only

With the same dependencies, a built offline Relay and the variables
above, use Xvfb, xdotool, ImageMagick 7, iproute2 and util-linux:

```bash
bash build.sh talk-check
./build/local-voice "$VOX_WHISPER_MODEL"
bash tests/talk.sh
```

This separate binary replaces the microphone with generated PCM, forces
SDL dummy output and refuses provider mode. The test runs on a private
display and isolated loopback. It uses actual local CPU recognition,
not prefilled transcripts. It saves only synthetic window previews in
`build/`. This is not a physical microphone, audibility or provider test.

### Owner binary under isolation

After building **both** `talk` and `talk-check`, run
`bash tests/talk.sh --owner`. This check requires Linux with the SDL
disk backend (tested with the SDL2 compatibility library over SDL3).
It invokes unmodified copies of `talk.sh --offline` and the Python
launcher. A temporary shim selects private X11 and SDL virtual audio,
then executes the actual `build/vox-talk`. The check verifies the
running executable, not just its window title. Two generated English
questions in anonymous memory pass through SDL's capture callback.
Synthesized output drains to a silent FIFO that checks for nonzero
samples. No recording is retained. The test also checks missing input
and output guidance, model startup failure and the readiness timeout
branch (simulated expiry, not a 90-second wait). Never bypass the
isolation wrapper if a dependency is unavailable.

### Where to look if startup fails

Before a window opens, the terminal distinguishes missing files, display
or font problems, Relay readiness and local speech initialization.
**Relay ready** means the scoped process answered, not that the
microphone is on. The 30-second budget includes model loading. After
launch the footer explains input and playback failures. No output
selection means text only. If the selected device cannot open, the
session ends instead of switching speakers. Diagnostics do not quote
child errors, filesystem paths, transcript text or device names.
