# Vox offline integration roadmap

The [owner-operated conversation preview](talk.md) is a separate
desktop target. Automated checks use generated speech, private displays,
offline Relay and silent outputs only. The board does not run this stack.
No protocol version, model, transport or product timeout is selected by a test result.

## Native display preparation

Signed release 6 booted in slot B and cleared trial verification, but the
physical panel showed vertical bands instead of the idle face. The desktop
conversation and optional dual-input experiments do not run in that application.

- [x] `bash build-c3.sh display-test` checks the idle eyes and ring against
  the full renderer. A synchronous fake panel receives 30 eight-row RGB565
  strips. No commands before readiness, no further transfer after a fault.
- [x] Seven-pin GC9A01 candidate: `gc9a01_c3.hpp` uses dedicated SPI2 with
  the [display pins](wiring.md), no GPIO 20 and no audio. The host test checks 97
  commands and injects faults at 2,346 bus operations, including cleanup.
  The one-shot sequence uses standard sleep-out, RGB565, BGR order and
  inversion; no unverified vendor power or gamma register settings.
- [x] [Display-only OTA variant](ota.md#optional-seven-pin-display) calls
  the panel once before radio startup.
  The ordinary OTA object omits the adapter. A detected transfer failure
  blocks trial confirmation, never bypasses the normal health check.
- [x] Offline follow-up: the C3 IDF 5.5.7 non-DMA FIFO reads whole words.
  Pad short commands in transaction storage without adding clocks. A host
  model reproduced the old one-byte overread under ASan. All 1,959 SPI
  transactions (115,539 bytes including commands) match the old wire data,
  so this is not a demonstrated fix for the bands. The optional diagnostic
  template uses four quadrants with an off-center white cross.
- [x] [Pinned controller comparison and diagnostic](gc9a01.md): 47 of
  49 command/argument records match between the reference drivers.
  The offline pattern's 141 commands and 2,602 injected failures passed
  host checks. A disposable C3 link selected it with fictional inputs.
- [x] [Reference initialization with idle eyes](gc9a01.md#candidate-not-a-release):
  a separate offline opt-in retains the pattern's initialization, waits
  and off/sleep requests. The fake bus matched all 57,600 idle pixels
  and rejected a second attempt after success or any injected failure.
  Disposable C3 links with fictional inputs verified the reference table
  and face path together, and its absence from normal `ota-display`
  initialization. Neither reference frame is enabled for installation.
- [x] [Offline idle motion](gc9a01.md#offline-idle-motion): opt-in host
  painter reuses the full face and window transport with one bounded tile.
  Verified all pixels across blinks, glances and skips, with terminal
  invalidation on errors or lost continuity. A separate C3 object compiled;
  no application or diagnostic selects it. Wire cost is not device timing.
- [x] [Offline screen window](gc9a01.md#offline-screen-window) joins pinned
  setup, one seed, timed motion, retirement and cleanup under a fake owner.
  Verified slow and failed transfers, slot skipping and exclusion against
  a simulated upload. No live trigger, firmware selection or physical cutoff.
  Motion waits now round up to the supplied tick and check the original
  slot. Both previously failing simulated 100 Hz phases reach off/sleep;
  an early wake stops without drawing or retrying.
- [x] [Local trial health](ota.md#reading-studio-update-status) restarts
  the 15-second interval after a station loss observed between polls.
  Host checks cover server start, clock regression and final admission,
  not live connectivity or rollback. The 90-second reset request remains.
- [x] [Embedded Studio update guidance](ota.md#reading-studio-update-status):
  warn before upload about loss of the previous fallback. Distinguish an
  explicit rejection, an uncertain response and staging from trial status.
  `node tests/firmware.cjs` uses simulated replies only. This does not change
  installed release 6 or clear the display hold.
- [x] [Embedded OTA review](ota.md#reading-studio-update-status): match the
  first firmware and diagnostics reports before offering packages. Retire
  Install and Save on observed release or slot changes, falling uptime or
  an HTTP 409 on Save. Inert page tests distinguish a lost Save response
  from a conflict and preserve separate upload progress and receipts.
  This neither identifies every reboot nor changes the server.
- [x] [Inert C3 integration](gc9a01.md#inert-c3-integration) links the
  pinned static face behind a disconnected owner adapter. The host checks
  synthetic approval, changed images, late On/hold/sleep and exclusion
  through cleanup. Earlier disposable C3 links verified all three
  selections and rollback configuration, not physical operation or boot
  recovery. The subsequent static timing change reserves one 10 ms tick
  per outstanding wait. Host checks with exact and modeled 100 Hz waits
  reject the late On and hold while preserving the healthy wire trace.
  At `9b38550`, a disposable ESP-IDF 5.5.7 C3 link of `eyes-review`
  (fictional version 1) included the timing change from `4632469`. The
  application was 904,144 bytes; its initial timing reserve was 2,941,412 µs.
  This was not a build of current sources: the embedded `studio.js` has
  since changed. The image was never installed. No device timing was
  measured or visible output verified.
- [ ] Decide how an explicit owner action would authenticate the reviewed
  images for this boot. No paired administrator or automatic trigger.
- [ ] Keep the affected assembly off. Check continuity unpowered and
  establish module-specific initialization compatibility. Validate addressing, color
  order, inversion and panel visibility on the intended module.
  Do not treat successful SPI writes as evidence that the panel is visible.
  Keep audio disabled. Preserve the existing profile, update trust, A/B
  checks and station/HTTPS health interval; verify recovery before updating.

## Desktop queue

- [x] [Hx1 Vox endpoint](ecosystem.md#continue-on-node-or-vox):
  DE/EN supplied location statements and separate local status check.
  Capture abort, output veto, drain, guard, late worker cleanup, target
  recheck and no replay verified with synthetic inputs. Relay owns the
  joint exercise and thread IDs; not a live handoff or speech test.
- [x] [Virtual Vox Hx1 walkthrough](ecosystem.md#virtual-vox-status-walkthrough):
  separate DE/EN window for unavailable, switching, confirmed, paused
  and stopped states. Checked both sizes under nested isolation. Supplied
  text and simulated confirmations only; mic off and output text only.
- [x] [Desktop recognition deadline](talk.md#recognition-deadline-checks):
  keep the original 12 s deadline through pickup and check the earliest
  decode, session or display cutoff just before writing. Synthetic peer
  and separate local pipe checks only; no change to HF1 or admission.
- [x] [Sleep and session expiry](talk.md#sleep-and-session-expiry):
  Linux suspend time counts against the existing desktop bounds. Checked
  delayed and buffered readiness, crossed launch versions, 30 fake-clock
  cases plus mid-call cutoffs and unknown time. No real suspend or device
  test; stopping cannot recall audio already given to the driver.
- [x] [Mid-question cutoff](talk.md#mid-question-cutoff): after 39 quiet
  blocks the first DE/EN clip includes the final word; after 40 it
  does not. Later recovery was not measured.
- [x] [One longer pause](talk.md#one-longer-pause-compared): reject the
  42-block alternative. First-clip omissions fell from 4/6 to 0/6 but
  unrelated joins rose from 2/6 to 6/6. Complete questions cost 40 ms
  more. [Pre-submit review](talk.md#what-vox-knows-before-sending):
  no reliable continuation signal. A local refusal leaves the transcript
  unchanged; ask the full question again when Listening returns.
- [x] [Local recognition feedback](talk.md#what-vox-knows-before-sending):
  DE/EN “nothing sent this time” persists into Listening. Earlier text
  stays readable and marked as previous. Separate from a Relay ignore.
  Verified with mocked recognition, private rendered cards and a
  controlled clock; no new submission, playback or idle renewal.
- [x] [Stop and mute](talk.md#what-stop-can-undo): distinguish no text
  sent, a local write with unknown outcome, and uncertain delivery.
  A later local miss does not undo a previous submission. Verified
  DE/EN notices against disposable pipes, including loss and no replay.
- [x] [Unconfirmed follow-up](talk.md#what-stop-can-undo): the warning
  identifies the new, undisplayed input. The prior answer or Relay
  ignore stays labeled as previous. Inert DE/EN checks covered first
  failure, both second-write outcomes, scrolling and no extra receive.
- [x] [Expiry and display safety](talk.md#what-stop-can-undo): rendered
  DE/EN closures retain the cause and mic-off status separately from
  submission history. Guarded mock checks covered focus loss, window
  movement, simulated display loss and expiry, including an unread reply.
  A consumed answer stays visible on speech veto. No extra poll or retry.
- [x] [Device loss and output failures](talk.md#what-stop-can-undo):
  DE/EN closures show what was sent separately from the failure.
  Fake removal and stopped output status both leave a buffered reply
  unread. Also checked failed output binding, empty synthesis and an
  interrupted queue with anonymous pipes. No extra receive, replay or
  change to device selection.
- [x] [Spoken follow-up](talk.md#synthetic-checks-only): count the full
  500 ms from the observed empty SDL queue, not the earlier frame time.
  Headless clock and device doubles verified a delayed observation, a
  fresh Listening indication, Stop and earlier deadlines. This is not
  evidence of physical playback completion.
- [x] [Speaker review](talk.md#check-the-speaker-before-enabling-speech):
  DE/EN setup shows the suffix first and scrolls the full output name.
  Verified shared prefixes, duplicates, failed cycles, recovery and
  separate speech approval with fake SDL choices and inert replies.
  No real device, audibility or OS route verification.
- [x] [German open conversation](talk.md#open-conversation--one-explicit-session):
  German state labels, countdown, instructions, recovery and Stop.
  Checked the rendered journey with fictional text and inert events,
  not speech recognition or a live session. Reply content is not translated.
- [x] [Setup event ordering](talk.md#setup-event-ordering): reject keys
  and click starts queued before the changed setup frame's SDL marker.
  Guarded controller checks covered repeat, delayed release, fresh input,
  focus loss and immediate Stop. Not proof of physical visibility.
- [x] [Modified setup clicks](talk.md#setup-event-ordering): a queued
  modifier release cannot turn a modified press into consent, Begin or
  public speech approval. Verified quick Ctrl bursts in private X,
  held keys through redraw, fresh plain clicks and Stop, mute and exit
  with Ctrl pressed mid-click. Inert devices and an empty peer pipe.
- [x] [Desktop canvas bounds](talk.md#setup-event-ordering): clipped
  setup cannot renew consent. Real private X resizes, queued Begin and
  transient viewport faults verified fresh review after restoration
  and terminal active loss in conversation and narrow modes. No claim
  about physical visibility or monitor placement.
- [x] [Inputs left](talk.md#open-conversation--one-explicit-session):
  DE/EN open conversations show remaining local submissions beside the
  timer. Guarded fictional turns verified local withholding, ignored
  submissions, zero during the last pending turn and closure without
  listening again. No change to session limits.
- [x] [Generated German sky pair](talk.md#generated-german-recognition-miss):
  isolated two recognition errors from endpoint trimming and Relay
  eligibility. The existing German prompt reduced word edits but did
  not recover either utterance. Comparison closed without changing
  the CPU decoder or admission rules.
- [x] [Reading a long reply](talk.md#reading-a-long-reply): reuse only the
  current answer texture within a pixel cap. Verified replacement, Stop,
  reset and release with inert fixtures. After Stop, reading cost
  fell from about 53% to 3% of one CPU core for a numbered guide.
- [x] [Independent transcript scrolling](talk.md#open-conversation--one-explicit-session):
  Shift+Up/Down or wheel over the transcript. A 29 px step overlaps
  the 58 px viewport. Generated DE and EN first and last lines, reply
  position and repeat reset checked with a disposable long-answer peer.
  Separate offline Relay checks cover short turns and playback.
- [x] [Presentation and Stop timing](talk.md#presentation-and-stop-timing):
  three generated sessions without CPU pinning did not reproduce the
  freshness shutdown. No scheduling or guard changes. The earlier
  startup issue remains unexplained.
- [x] Open conversations: a local DE/EN hint stays visible after an
  ignored turn. Generated acknowledgements produced one cancelled
  submission each and no speech. Checked persistence through Listening,
  removal at the next decode, Stop and idle expiry, and both follow-ups
  with isolated virtual audio. No retry or change to session limits.

- [x] [Guided DE/EN pair](virtual.md): previous answer stays visible
  through the separately started follow-up. Checked interruption,
  read-only recovery, mute, private loss, text and small displays.
- [x] Silence examples: generated unrelated speech, acknowledgment and
  ambiguous speech with scripted ignore decisions. Capture only, no
  submission or reply on either dummy sink. Pending one-shot preserved.
- [x] Independent Relay offline comparison: two ordered rows unchanged
  across restart, four repeated reads, 20 sequential T1 observations,
  no reply audio. Separate V1 pipes passed. Not the guided UI script.
- [x] Pointer-only one-reply routing without relying on Shift.
- [x] Show the destination that will return after a one-reply override,
  including a held or private text-only preference.
- [x] Interruption feedback distinguishes Stop, focus loss, a missed
  presentation and a stopped local queue without changing the cutoffs.
- [x] Arrow navigation visits enabled actions only. Enter requires a
  presented outline. Focus loss and stalls disarm the selection.
  Selected buttons use an underline independent of the focus border.
- [x] [Virtual Vox Linux target](nix.md) evaluated on both systems;
  original simulator still default. Tested the exported host build and
  standalone launch on a private display, not a pinned package build.
- [x] Show the next scripted question before opting into a guided
  follow-up. Compare every preview glyph with the subsequent question
  and reject Enter on the transition before the preview was drawn.
- [x] Contrast the same generated ambiguous phrase with and without a
  prepared weather topic. Identical source and gated capture payloads,
  distinct opt-ins and IDs. Scripted decisions only.
- [x] Resize and simulated display changes interrupt activation. Tested
  private X11 resizing, blank margins, undersized refusal and recovery.
  Display-index transitions used synthetic bounds, not real monitors.
- [x] Reproduced listening with only 56 pixels of the focused window
  still on screen. X11 now checks face and status bounds independently
  of focus. Occlusion and other compositors remain unverified.
- [x] Tested 550×350 motion, controls and text plus activation refusal
  one pixel below either minimum. This is not a low-vision usability study.
- [x] Private walkthroughs have help and missing-tool diagnostics.
  Cleanup no longer inherits process targets from the calling shell.
- [x] Reproduced a buffered Guided + Enter starting before the new
  question appeared. Start now needs an enabled, presented control
  after changes to mode, language, route, privacy or mute.
- [x] Both desktop sizes: buffered activation checks across all scripts,
  persistent and temporary outputs, loss/restoration, privacy and mute.
  Clear View removes settled results without reconnecting or changing
  output. Pending refusal, late events and a new explicit turn checked.
- [x] Recovery illustration: all four endings, exact draft/empty/result
  pixels and zero playback. Private normal/small pointer and keyboard
  walkthroughs checked active refusal, queued Enter and return.
- [x] Reproduced silent exit with no SDL display. Added a display-free
  help command and checked compiler, pkg-config and module refusals.
  The idle reply area explains Start instead of looking busy.
- [x] Injected eSpeak initialization and German/English voice selection
  failures now give a clear refusal instead of an assertion in the
  controller, display test and desktop. Both V1 streams stayed identical.
- [x] Controlled presentation stalls discarded clicks and Back in
  Recovery. Show retry guidance and retain the watchdog. The original
  intermittent misses were not instrumented; their cause remains open.
- [x] Contrast the keyboard outline against white hover fills, show the
  minimum window size, and keep pending Mute ahead of page changes.
- [x] Per-reply dummy bus counts distinguish stopped or completed
  playback from pre-frame refusal. Show the previous reply separately
  from the next output, and name both destinations for a one-turn choice.
- [x] Walkthrough failures report a known state and test line, including
  watchdog interruptions. Keep real-time checks separate from builds.
- [x] Reproduced Ctrl+Enter starting and Alt+M unmuting. Guard desktop
  key combinations and unfinished clicks; preserve Stop and mute.
- [x] Undo once discards an unused temporary route without lifting a
  persistent hold or changing privacy. No active turn can be redirected.
- [x] Reconnect before submission preserves a silent next submission.
  Reconnect during draft recovers text without spending a second turn.
  Checked all nine persistent/one-shot combinations at both boundaries.
- [x] Distinguish idle text-only replies from a disabled muted Start.
- [x] Clear View returns from weather to the original Ambiguous question.
  Retry follow up preserves the previous answer. Tested Delete, arrow
  navigation and refusal of a stale Start release.
- [x] The private display's symbolic F6 injected Alt as well. Verified
  unmodified F6 separately from the rejected desktop shortcut.
- [x] Interrupted Silence and a completed ignore now have distinct
  guidance, including mute and reconnect before a weather comparison.
- [x] Pointer and keyboard focus warn before route changes while active,
  even with temporary outputs. Submitted text is not cancelled.
- [x] Arrows follow the main top row. Keyboard entry to Recovery and
  Back preserve focus on the illustration, never on Start.
- [x] A stalled idle view shows retry guidance while rejecting a queued
  Enter. No automatic retry or change to the presentation deadline.
- [x] Recovery opens on Next in keyboard mode. Up and Down from there
  follow the actual rows. Checked disjoint control bounds on the main
  panel, Silence, guided replies and the illustration.
- [x] All 14 walkthroughs passed sequentially at both private Xvfb sizes.
  Both size selectors dispatched 14 unique cases in a mock; injected
  failure on the third stopped the sequence with its exit code.
- [x] Recognize the stop reason even before a mock sink receipt. Check
  geometry, stall guidance and suppression of unknown title contents.
- [x] In an instrumented desktop, Escape, SDL quit and window close
  each allowed a queued Start and route change before cleanup. All
  three now end the input batch immediately. No synthetic frame was
  presented for the late activation even before the fix.
- [x] Keypad Enter now shares Return handling. Both private sizes
  passed Start, Stop, Recovery and refusal on Ctrl, mute, unpresented
  selection and focus loss.
- [x] Standalone display-free help covers sample modes, dummy outputs,
  one-shot scope and reconnect. Both help forms matched without a
  display in an otherwise empty directory; extra arguments refused.
- [x] Active output warnings distinguish Silence (no submission),
  stopping before submission, pending text and already-final text.
- [x] Repeating Single retained 63 generated reply blocks across Stop
  or completion and a subsequent silent text-only turn on both routes.
  The sinks did not replay them. Release the clip on retirement and
  record synthesis separately from actual dummy bus writes.
- [x] Post-preflight eSpeak failure used to abort all three host
  programs. Initial generation failure now exits with a short message.
  A failed second Guided clip preserves the previous view but disables
  Start; reply failure preserves final text without playback or retry.
- [x] A successful converter could return all-zero PCM or half the
  expected frames. Require nonzero PCM and duration within one sample
  before padding. Across 600 generated clips the largest observed
  deviation was under one sample. This does not verify intelligibility.
- [x] Failed sample selection now shows Unavailable or Muted and Start
  off. Both private sizes refused stale Start. A small-display retry
  retained mute and the held text route through explicit unmute.
- [x] Reproduced two separate M presses and M plus a click undoing
  mute before a frame showed Unmute. Require a presented Unmute for
  the inverse action and for the beginning of a pointer gesture.
- [x] Rapid P then P used to remove Private before it appeared. The
  next explicit sample reached mock Vox. Require a presented Private
  state before clearing it by key or pointer.
- [x] A pending one-shot over held headphones used the same return
  hint as an explicit Text preference. Show Held Text through playback
  and preserve the underlying hold on Undo once and Stop.
- [x] One-shot hints distinguish explicit Text from Private Text on
  either side. Suppressed output does not draw an empty meter over
  the longer label.
- [x] In 16 Guided combinations the local sink rejected old playback
  but its test observer retained 64 stale messages. Filter the binding
  before observation on both sinks. The two turns retain distinct text,
  grants and exactly one submission each. No live handoff tested.
- [x] Active Text only, Silence and mock playback used identical empty
  meters. Show distinct no-audio hints, including an unused one-shot
  during Silence. Preserve held and private warnings.
- [x] After Stop during draft the inactive panel showed the same advice
  as Ready. Show Wait for text and distinguish pending from read-only
  recovery. Early Enter does not transfer across settlement.
- [x] Private walkthrough diagnostics distinguish pending draft,
  recovery and final mock receipts. Report only known labels.
- [x] Terminal-only pixel checks default to dummy video. Missing
  video, window, software renderer and texture fail with short messages
  instead of assertion dumps. Private X11 checks remain separate.
- [x] Missing or damaged local comparison data aborted the German V1
  pipe. Refuse before output with a fixed diagnostic instead.
- [x] [One German Relay turn](virtual.md#one-german-turn-through-disposable-offline-relay):
  private SDL Start, generated capture, known transcript and one
  disposable offline row. The original window shows the actual delta
  and saved reply, checked against pixels. No submission on early Stop;
  no fallback on mismatched ID, timeout or EOF. No live token stream.
- [x] The trial PNG shows Listening, first draft fragment and saved
  reply from one window. Each text region is checked before export.
- [x] In a separate one-turn trial, Stop during the draft leaves text
  pending. The same saved answer arrives without a new submission.
  Repeat Start and reconnect remain inert before and after the final.
- [x] In both trial walkthroughs the muted window refuses click and
  Enter. Unmute returns to Ready with an empty chat. A fresh pointer
  Start admits one generated German sample.
- [x] Early Stop sends nothing. In the lost-final walkthrough Relay
  saves one row but the window never receives the final. The draft
  clears, delivery is unconfirmed and no retry occurs.
- [x] Separate `talk` app: explicit listening and text sharing, local
  Whisper CPU recognition, one scoped Actuarius session and opt-in
  local eSpeak output. No automatic input on launch. Generated DE and
  EN first questions and follow-ups through offline Relay retained the
  first question and produced two dummy outputs after one Start.
  The earlier trial remains a known-transcript comparison.
- [x] Generated callback input: 512-sample SDL chunks become contiguous
  320-sample detector frames. Expired display credit, overflow and
  incomplete samples fail closed; explicit reset discards old bytes.
- [x] [Owner binary under isolation](talk.md#owner-binary-under-isolation):
  unmodified offline launcher and real executable, private SDL virtual
  input and silent FIFO. English question and follow-up used one chat.
  Verified model and device error guidance and simulated readiness
  expiry. This does not identify any particular prior startup failure.
- [x] [Display isolation](virtual.md#display-isolation) supersedes
  earlier test assumptions. Network isolation alone left filesystem X
  sockets and locks shared. All three launchers now require a private
  mount namespace and fresh /tmp as well as a private network. Checked
  with outer disposable socket/lock sentinels and isolation failures.
- [x] [Open conversation](talk.md#open-conversation--one-explicit-session)
  uses a separate launch scope, exact Relay readiness and its own
  consent key and button. Old consent never enables open topics.
  Active only inside one bounded foreground session, not room monitoring.
  The local eligibility filter cannot identify speakers or fix recognition
  errors. A misheard German question passed as a different question.
- [x] Actual isolated binary with synthetic offline provider: generated
  aurora/other planets (DE) and sky/simpler explanation (EN) retained
  context through two silent output periods per session. A generated
  English acknowledgement before the question was ignored. This is a
  context demonstration, not a check of live answer quality.
- [x] [Headless readiness](talk.md#first-run) distinguishes stale Vox,
  unavailable Relay conversation mode and local speech startup errors.
  Close the data pipes before waiting for scoped Relay cleanup; bound
  escalation and reap the child even if it ignores termination.
  Synthetic pending renewal completed before launcher return without
  a model call. No live credentials or provider validation.
- [x] First-run launcher: list missing setup items together before any
  child starts. Distinguish an offline handshake from audio readiness
  and show the separate manual open-conversation command. Checked
  redaction, refusal and successful cleanup with isolated stand-ins.
- [x] Show local asset checks and the offline Relay wait before each
  begins. Label failures by step, including timeouts and Relay cleanup.
  Verified progress with delayed stand-ins and simulated timeout paths.
- [x] [Same-PC handler fixture](talk.md#same-pc-handler-fixture): one
  joint Node/Vox contention run with synchronous Vox cancellation.
  Separate Vox checks retain the claim through delayed worker cleanup
  and launcher loss, and stop on changed file or directory identity.
- [ ] Trusted shared provisioning and real integration are unresolved.
  Ordinary launches have no overlap protection. Selecting a handler
  must not transfer microphone, playback or conversation authority.
- [ ] Physical routing, audibility, live account confirmation, latency
  and real-room recognition remain unverified, owner-only boundaries.
- [x] On 560×364 the old launch margins left only 517×329. Prefer a
  550×350 client when it fits. Check exact fit, first Start, refusal
  one pixel short on either axis and fresh activation after resize.
- [x] Reproduced Shift-click replacing a persistent text hold after
  an idle stall when the key release was queued with the click. Keep
  event-ordered modifiers across display stalls and resizes, not the
  pending pointer gesture. Check Shift and Ctrl with the hold in place.

## Verified host checkpoints

- [x] [Virtual Vox](virtual.md): one opt-in runs one generated German
  or English question. A private display check compares face pixels and
  verifies final text survives Stop and reconnect. Both dummy outputs
  reject stale bindings before callback expiry. Independent V1 playback
  checks passed, including a queued Stop and late frame. A separate T1
  controller fixture accepts synthetic saved answers without speech.
- [x] [Text reader](ecosystem.md): 11/11 T1 traces, 15 observations.
  First terminal wins. Revocation clears provisional and final results and
  prevents recovery. No snapshot replays audio. Blank submissions and
  out-of-range text sequences are rejected.
- [x] [Raw structural fixture](../tests/raw_frames.cpp): T1 eb315239cdf8
  60/60 (17 accepted); V1 6a090987548f 94/94 (41 accepted). Four local
  text and eight voice examples matched positive objects by channel or
  sender. Run `bash build.sh voice-contract` for local checks. With trusted
  external vector documents, run
  `./build/raw-frames /path/to/text-t1.json /path/to/voice-v1.json`.
  No shared checkout or network required for normal builds.
- [x] C1 candidate 7859610999a2 read-only comparison: 32/32 text and
  53/53 voice. All 63 last-valid duplicate negatives were lost if parsed
  through a last-key-wins map first. Escaped single keys and V1 signed
  zero passed. This was a separate comparison, not adoption of C1.
- [x] [Hands-free timing](conversation.md): HF1 A–F+, absolute cap and
  independent clock uncertainty. Reproduced stale callback timestamps
  closing a newer epoch; six delayed event paths now check binding first.
- [x] [Speech measurements](pipeline.md): extended dialogue 15/15;
  H1 German 3/4, English 4/4 intended matches, 0/28 unintended.
  Under load the cooperative STT abort returned seconds late. A local
  privacy cutoff cannot depend on worker exit.
- [x] [Linux build](nix.md): pinned core built; simulator and contract
  tests compiled with cached host tools, not the full pinned Nix closure.

## Next checks and boundaries

- [x] Desktop activation checks: focus, X11 unmap/restore, repeated keys,
  stalled presentation, pending clicks and early Shift release. A stalled
  opt-in previously started after resume; it now needs a fresh action.
  Stale mute can silence, not unmute. Releasing an older pointer press
  no longer reverses keyboard Stop or mute. The output override remains scoped.
- [x] Measured idle rendering on a private software display. Keep the
  20 ms audio cadence separate from visible idle and hidden event waits.
  See [Virtual Vox](virtual.md) for scope and measurements.
- [x] Desktop controls on a small display: the original 880×560 window
  clipped controls at 800×480. Checked pointer and keyboard paths with
  a scaled panel and the original face resolution.
- [x] A missing delta or oversized combined preview used to leave the
  desktop waiting without a read. Verified one same-ID get, text-only
  settlement and fresh opt-in across all three desktop output choices.
  The narrower controller accepts six complete frozen T1 traces (nine
  observations) individually, including gap-and-read. The aggregate
  case passes with a terminal snapshot appended in memory. Incomplete
  and revoked traces remain tests for the separate decoded reader.
- [x] Desktop grant timing: wrapping a deadline could reject fresh
  playback or let a late headphone block through. Checked bounded
  counter wrap on both simulated sinks, queued and direct callbacks,
  driver ticks, stale bindings and fresh opt-in. See [limits](virtual.md#clock-boundaries).
- [x] Desktop synthesis and frame zero now run on separate steps.
  Compared 75 ms before and after queue insertion. Verified interruption
  and original grant expiry before the first block on both dummy sinks.
- [x] Tested delayed stream end and driver completion after mute, expiry,
  disconnect, stop and revocation. Ten queue/driver cases preserve late
  text and the new opt-in. A retired bridge now ignores even playback.end.
- [x] Tested local chat with audio routed away in both timing profiles.
  Text settlement cannot rearm Vox or stop remote audio. A fresh owner
  opt-in recovers; explicitly text-only turns still complete silently.
- [x] Reproduced an idle greeting entering the SDL queue in private mode.
  Dummy-output tests now check privacy, remote and text-only choices,
  unavailable outputs, one-turn preferences, queue flush and recovery.
  This stays in the C++ simulator with the existing SDL/eSpeak fixtures.
- [x] A one-turn remote choice now remains attached to the active reply.
  The simulator's availability key previously toggled the next preference
  instead. Loss stops the selected reply, not the next one.
- [x] [Private headphone trace](voice-draft1.md): synthetic capture and
  desktop reader, local silence, remote Stop and loss, missing grant,
  unverified headphones and one text recovery without replay.
- [x] Owner choice A: an unavailable preferred remote stays text-only,
  even on reconnect. An available explicit persistent speaker selection
  restores future output. One-turn overrides do not clear a persistent
  hold. Tested headphones, laptop and TV with private and ordinary replies.
- [x] Both hands-free timing profiles now use the simulator selection and
  availability controls. Loss retires the grant before the next tick.
  Stale completion, one-shot queue interruption, greeting denial during
  hands-free use and explicit text-only recovery passed.
- [x] [Public text checks](distribution.md): inventory, archive exclusions,
  Linux export refusal and sanitized release-tool error regression.
  These checks do not clear history, media or release binaries.
- [x] [Output timing](pipeline.md): one Small run reached the first
  nonzero block at 2383 ms (DE) and 2164 ms (EN) after endpoint. Mock
  stop took 380 / 360 ns respectively. Both discarded three queued
  blocks without replay or chat loss. Neither is acoustic latency.
- [x] [Dual-slot capture](dual16.md): explicit synthetic calibration,
  bounded time alignment, single-channel fallback and matched offline
  speech comparisons. No default change, hardware driver or duplex mode.
- [x] Synthetic aperture checks: broadside alone missed copied slots;
  opposite arrivals exposed them. An energy veto still retained 56
  wrong lags in 204 active competing matches. No steering policy change.
- [x] Continuous delay sweep: half-bin ambiguity kept left, quarter-bin
  mixing deviated up to 14.68% RMS on the synthetic multitone.
- [x] Preserve a delayed ending once inside an admitted zero block.
  Drop it on mute; no extra frame or replay into the next session.
- [ ] Before selecting any steering or interpolation policy, establish
  physical spacing, differential response, C3 timing and room behavior
  under separate hardware authorization.
- [ ] Review any proposed new protocol behavior jointly before integrating.
  Raw test metadata is not authenticated. Decoded events alone cannot
  prove byte limits, duplicate handling, sender identity or permissions.
- [ ] Owner review before live capture, hardware integration or provider use.
  Relay owns post-transcription assessment. Keep independent physical mute,
  visible listening, local stop and fresh speaker authorization mandatory.

## Implementation choices

Prefer Rust for new Linux tools when it improves safety or bounded
execution. Keep ESP-IDF, the hardware-mirroring C++ simulator, native
speech engines and Studio UI in their existing stacks. For a migration,
first compare correctness, rejection and recovery on the same fixtures,
then CPU, latency, RSS and Linux portability. Do not duplicate Protocol
or Relay components.
