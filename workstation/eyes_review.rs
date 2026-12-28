//! Offline walkthrough only. No transport, enrollment, or approval provider.
use std::io::{self, BufRead, Write};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Image {
    bytes: u32,
    digest: [u8; 32],
}

const fn example(bytes: u32, marker: u8) -> Image {
    Image { bytes, digest: [marker; 32] }
}

// Independent fictional audit roles, not labels supplied by a board.
const RECOVERY: Image = example(800001, 0x11);
const OLD_B: Image = example(800002, 0x22);
const STATIC: Image = example(800003, 0x33);
const ACTION: &str = "Show eyes once";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Snapshot {
    boot: [u8; 16],
    ready_us: u64,
    sequence: [u32; 2],
    running: char,
    selected: char,
    valid: [bool; 2],
    images: [Image; 2],
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Review {
    board: &'static str,
    owner: &'static str,
    peer: &'static str,
    channel: &'static str,
    action: &'static str,
    before: Snapshot,
    current: Snapshot,
}

const DEMO: Review = Review {
    board: "Comet-11",
    owner: "Owner-14",
    peer: "Peer-12",
    channel: "Channel-13",
    action: ACTION,
    before: Snapshot {
        boot: [1; 16],
        ready_us: 9_000_000,
        sequence: [7, 6],
        running: 'A',
        selected: 'A',
        valid: [true; 2],
        images: [RECOVERY, OLD_B],
    },
    current: Snapshot {
        boot: [2; 16],
        ready_us: 1_000_000,
        sequence: [7, 8],
        running: 'B',
        selected: 'B',
        valid: [true; 2],
        images: [RECOVERY, STATIC],
    },
};

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

fn review(input: impl BufRead, mut out: impl Write, page: Review) -> io::Result<()> {
    writeln!(out, "OFFLINE · FICTIONAL REVIEW · No device access or activation.")?;
    writeln!(out, "Keep the affected R6 assembly powered off.")?;
    // Only this exact recorded pair of boots is in scope. Never accept live inputs.
    if page != DEMO {
        return writeln!(out, "Stopped: the review no longer matches the example. Nothing sent.");
    }
    writeln!(out, "\n{} — two turquoise eyes, ring and IDLE.", page.action)?;
    writeln!(out, "One static face only. No update, listening or automatic repeat.")?;
    writeln!(out, "After sending the complete frame, the device would request a two-second hold.")?;
    writeln!(out, "This does not guarantee a visible image or how long it stays visible.")?;
    writeln!(out, "Software cannot cut panel or backlight power. Failure can leave the panel on.")?;
    writeln!(out, "\nBoard: {}    Owner: {}", page.board, page.owner)?;
    writeln!(out, "Peer:  {}     Channel: {}", page.peer, page.channel)?;
    writeln!(out, "Boot:  {}    Ready: {} µs", hex(&page.current.boot), page.current.ready_us)?;
    writeln!(out, "\nExample audit · both applications match; both marked VALID.")?;
    writeln!(out, "Earlier: A was running. The old B is not the reviewed replacement.")?;
    for (i, label) in ["A · recovery", "B · running and selected"].iter().enumerate() {
        let image = page.current.images[i];
        writeln!(out, "{label}, no display commands at boot")?;
        writeln!(out, "  Sequence {} · {} bytes", page.current.sequence[i], image.bytes)?;
        writeln!(out, "  SHA-256: {}", hex(&image.digest))?;
    }
    writeln!(out, "\nRestarting the controller while the panel stays powered does not guarantee")?;
    writeln!(out, "a panel reset, a blank screen or backlight shutdown.")?;
    writeln!(out, "Neither app finishes an interrupted display shutdown at boot.")?;
    writeln!(out, "\nDo not enter a password or code. Typing cannot approve this action.")?;
    write!(out, "[Enter/c] Cancel   [r] Request protected confirmation: ")?;
    out.flush()?;
    let mut line = Vec::new();
    if input.take(4).read_until(b'\n', &mut line).is_ok() && matches!(line.as_slice(), b"r\n" | b"r\r\n")
    {
        writeln!(
            out,
            "\nProtected confirmation unavailable. No trusted owner prompt exists in this demo."
        )?;
        writeln!(out, "Studio pairing cannot approve this. Nothing sent. No activation.")
    } else {
        writeln!(out, "\nCancelled. Nothing sent. No activation.")
    }
}

fn main() -> io::Result<()> {
    review(io::stdin().lock(), io::stdout().lock(), DEMO)
}

// No provider or positive path in the ordinary executable. These events
// are invented in-process, never parsed, signed, saved or transmitted.
#[cfg(test)]
mod tests {
    use super::*;
    use std::cell::{Cell, OnceCell};
    use std::rc::Rc;

    #[derive(Clone, Copy, Debug, PartialEq, Eq)]
    struct Challenge {
        gesture: u32,
        nonce: u32,
        issued: u64,
    }

    struct ProtectedEvent {
        prompt: Rc<Prompt>,
        page: Review,
        when: u64,    // trusted action time, including suspend, not callback arrival
        gesture: u32, // models a fresh correlation unique to this action
    }

    enum Event {
        Success(u64, Option<ProtectedEvent>),
        Issue(Challenge),
        Release(Challenge, u64),
        DeviceCheck(Challenge, u64, u64),
        Recheck,
        Cancel,
        OwnerCredentialLost,
        ChannelLost,
        UploadRejected,
        ReplyLost,
    }

    #[derive(Debug, PartialEq, Eq)]
    enum Phase {
        Reading,
        Present { action: u64, callback: u64, gesture: u32 },
        Issued { action: u64, callback: u64, ticket: Challenge },
        Released(Challenge),
        Withheld,
        Unknown,
        DeviceRefused,
        WouldAdmit,
    }
    use Event::*;
    use Phase::*;

    // One authority for this fictional board/boot, borrowed by all its windows.
    // KnownFresh is a scenario precondition, never inferred from an empty UI.
    // This models neither process exclusion nor a durable record. A real helper
    // would need both; loss of continuity must not mint another fresh authority.
    #[derive(Clone, Copy, PartialEq, Eq)]
    enum Access {
        KnownFresh,
        Busy,
        Retired,
        Lost,
    }

    struct BoardBoot {
        access: Cell<Access>,
        possible_release: OnceCell<Challenge>,
    }

    impl BoardBoot {
        fn scenario(initial: Access) -> Self {
            Self { access: Cell::new(initial), possible_release: OnceCell::new() }
        }

        fn open(&self, page: Review, opened: u64) -> Result<Attempt<'_>, Phase> {
            // A new window cannot infer cancellation from silence, a local
            // device prediction, or the absence of an earlier window.
            if self.access.get() == Access::Lost || self.possible_release.get().is_some() {
                return Err(Unknown);
            }
            if self.access.get() != Access::KnownFresh || page != DEMO {
                return Err(Withheld);
            }
            self.access.set(Access::Busy);
            Ok(Attempt { boot: self, prompt: Rc::new(Prompt { page, opened }), phase: Reading })
        }

        fn lose_continuity(&self) {
            self.access.set(Access::Lost);
        }

        fn retire(&self) {
            // No same-boot post-cancel reopen policy is implemented.
            if self.access.get() == Access::Busy {
                self.access.set(Access::Retired);
            }
        }
    }

    // Allocation identity stands in for a provider-bound prompt, not a page
    // hash. A queued event holds its original identity even after the UI closes.
    struct Prompt {
        page: Review,
        opened: u64,
    }

    struct Attempt<'boot> {
        boot: &'boot BoardBoot,
        prompt: Rc<Prompt>,
        phase: Phase,
    }

    impl Drop for Attempt<'_> {
        fn drop(&mut self) {
            self.boot.retire();
        }
    }

    fn fresh(from: u64, to: u64) -> bool {
        matches!(to.checked_sub(from), Some(0..2_000_000))
    }

    impl Attempt<'_> {
        // Capture at the synthetic action, never attach the current prompt at delivery.
        fn protected(&self, when: u64, page: Review) -> Event {
            Success(
                CALLBACK,
                Some(ProtectedEvent { prompt: Rc::clone(&self.prompt), page, when, gesture: T.gesture }),
            )
        }

        // Every observation must belong to the same uninterrupted review.
        // A terminal result is sticky, even if an earlier value returns.
        fn observe(&mut self, live: Review, event: Event) {
            let same = self.boot.access.get() == Access::Busy && live == self.prompt.page;
            self.phase = match (&self.phase, event) {
                (Withheld | Unknown | DeviceRefused | WouldAdmit, _) => return,
                (_, Recheck) if same => return,
                (Reading, Success(callback, Some(p)))
                    if same
                        && Rc::ptr_eq(&p.prompt, &self.prompt)
                        && p.page == self.prompt.page
                        && p.when >= self.prompt.opened
                        && p.gesture != 0
                        && fresh(p.when, callback) =>
                {
                    Present { action: p.when, callback, gesture: p.gesture }
                }
                (Present { action, callback, gesture }, Issue(ticket))
                    if same
                        && ticket.gesture == *gesture
                        && ticket.nonce != 0
                        && ticket.issued >= live.current.ready_us =>
                {
                    Issued { action: *action, callback: *callback, ticket }
                }
                (Issued { action, callback, ticket }, Release(echo, at))
                    if same && echo == *ticket && at >= *callback && fresh(*action, at) =>
                {
                    // Burn the shared opportunity before even a modeled transfer.
                    if self.boot.possible_release.set(echo).is_ok() {
                        Released(echo)
                    } else {
                        Unknown
                    }
                }
                // Independent hypothetical device observations, not a receipt.
                (Released(ticket), DeviceCheck(echo, returned, handoff)) if same && echo == *ticket => {
                    if fresh(ticket.issued, returned)
                        && handoff >= returned
                        && fresh(ticket.issued, handoff)
                    {
                        WouldAdmit
                    } else {
                        DeviceRefused
                    }
                }
                (Released(_), _) => Unknown,
                _ => Withheld,
            };
            if matches!(self.phase, Withheld | Unknown | DeviceRefused | WouldAdmit) {
                self.boot.retire();
            }
        }
    }

    const T: Challenge = Challenge { gesture: 41, nonce: 53, issued: 121_000_000 };
    const CLICK: u64 = 9_900_000;
    const CALLBACK: u64 = 10_000_000;

    fn started(boot: &BoardBoot) -> Attempt<'_> {
        let mut a = boot.open(DEMO, 0).unwrap();
        a.observe(DEMO, a.protected(CLICK, DEMO));
        a.observe(DEMO, Issue(T));
        a
    }

    #[test]
    fn terminal_has_only_cancel_or_unavailable() {
        for input in ["", "\n", "c\nr\n", "other\nr\n", "r", "r \n", "r\nr\n", "r\r\n"] {
            let mut out = Vec::new();
            review(input.as_bytes(), &mut out, DEMO).unwrap();
            let text = String::from_utf8(out).unwrap();
            assert!(text.starts_with("OFFLINE · FICTIONAL"));
            let (before, _) = text.split_once("[Enter/c]").unwrap();
            assert!(before.contains("Keep the affected R6 assembly powered off."));
            assert!(before.contains("After sending the complete frame, the device would request"));
            assert!(before.contains("a two-second hold."));
            assert!(before.contains("does not guarantee a visible image or how long it stays visible"));
            assert!(before.contains("cannot cut panel or backlight power"));
            assert!(before.contains("Failure can leave the panel on."));
            assert!(before.contains("A · recovery, no display commands at boot"));
            assert!(before.contains("B · running and selected, no display commands at boot"));
            assert!(before
                .contains("Restarting the controller while the panel stays powered does not guarantee"));
            assert!(before.contains("a panel reset, a blank screen or backlight shutdown."));
            assert!(before.contains("Neither app finishes an interrupted display shutdown at boot."));
            assert!(!text.contains("held for two seconds"));
            assert_eq!(text.matches("Nothing sent.").count(), 1);
            let request = input == "r\nr\n" || input == "r\r\n";
            assert_eq!(text.contains("confirmation unavailable"), request);
            assert_eq!(text.contains("Cancelled."), !request);
        }
    }

    #[test]
    fn same_success_at_ten_seconds_does_not_date_the_action() {
        // The older action crosses a simulated suspend. Without its trusted
        // origin neither callback can progress, even the genuinely recent one.
        for when in [CLICK, 7_000_000, CALLBACK + 1] {
            for trusted in [false, true] {
                let boot = BoardBoot::scenario(Access::KnownFresh);
                let mut a = boot.open(DEMO, 0).unwrap();
                let event = if trusted { a.protected(when, DEMO) } else { Success(CALLBACK, None) };
                a.observe(DEMO, event);
                let eligible = trusted && when == CLICK;
                assert_eq!(matches!(a.phase, Present { .. }), eligible);
                a.observe(DEMO, Issue(T));
                assert_eq!(matches!(a.phase, Issued { .. }), eligible);
                a.observe(DEMO, Release(T, CALLBACK + 1));
                assert_eq!(a.phase, if eligible { Released(T) } else { Withheld });
            }
        }
    }

    #[test]
    fn loss_cancel_early_challenge_and_old_gesture_are_final() {
        for veto in [Cancel, OwnerCredentialLost, ChannelLost, Issue(T)] {
            let boot = BoardBoot::scenario(Access::KnownFresh);
            let mut a = boot.open(DEMO, 0).unwrap();
            let queued = a.protected(CLICK, DEMO);
            a.observe(DEMO, veto);
            assert_eq!(a.phase, Withheld);
            a.observe(DEMO, queued);
            a.observe(DEMO, Issue(T));
            assert_eq!(a.phase, Withheld);
        }
        let stale = Challenge { gesture: 40, ..T };
        for veto in [Cancel, OwnerCredentialLost, ChannelLost, Issue(stale)] {
            let boot = BoardBoot::scenario(Access::KnownFresh);
            let mut a = boot.open(DEMO, 0).unwrap();
            a.observe(DEMO, a.protected(CLICK, DEMO));
            a.observe(DEMO, veto);
            assert_eq!(a.phase, Withheld);
            a.observe(DEMO, Recheck); // restored credentials and original channel
            a.observe(DEMO, Issue(T));
            a.observe(DEMO, Release(T, CALLBACK));
            assert_eq!(a.phase, Withheld);
        }
        for veto in [Cancel, OwnerCredentialLost, ChannelLost, Issue(T), Release(stale, CALLBACK)] {
            let boot = BoardBoot::scenario(Access::KnownFresh);
            let mut a = started(&boot);
            a.observe(DEMO, veto);
            assert_eq!(a.phase, Withheld);
            a.observe(DEMO, Release(T, CALLBACK));
            assert_eq!(a.phase, Withheld);
        }
    }

    #[test]
    fn exact_roles_and_frozen_review() {
        fn change(edit: impl FnOnce(&mut Review)) {
            let mut other = DEMO;
            edit(&mut other);
            let boot = BoardBoot::scenario(Access::KnownFresh);
            assert!(matches!(boot.open(other, 0), Err(Withheld)));
            let mut a = boot.open(DEMO, 0).unwrap();
            a.observe(DEMO, a.protected(CLICK, other));
            assert_eq!(a.phase, Withheld);
            let independent = BoardBoot::scenario(Access::KnownFresh);
            let mut b = started(&independent);
            b.observe(other, Recheck);
            b.observe(DEMO, Recheck);
            b.observe(DEMO, Release(T, CALLBACK));
            assert_eq!(b.phase, Withheld);
        }
        change(|r| r.board = "Comet-12");
        change(|r| r.owner = "Owner-15");
        change(|r| r.peer = "Peer-13");
        change(|r| r.channel = "Channel-14");
        change(|r| r.action = "Repeat");
        change(|r| r.before.images[1] = STATIC);
        change(|r| r.current.images[1] = OLD_B);
        change(|r| r.current.images.swap(0, 1));
        change(|r| r.current.boot[15] += 1);
        change(|r| r.current.selected = 'A');
        change(|r| r.current.running = 'A');
        change(|r| r.current.sequence[1] += 2);
        for i in 0..2 {
            change(|r| r.current.valid[i] = false);
            change(|r| r.current.images[i].bytes += 1);
            change(|r| r.current.images[i].digest[31] += 1);
        }
    }

    #[test]
    fn two_strict_clocks_and_no_replay() {
        // A 1.5 s delay before issue plus a 1.8 s device path is allowed.
        // Local release is 50 ms into that path, not a shared clock sample.
        for (release, returned, handoff, expected) in [
            (1_550_000, 150_000, 1_800_000, WouldAdmit),
            (1_999_999, 150_000, 1_999_999, WouldAdmit),
            (2_000_000, 150_000, 1_800_000, Withheld),
            (1_550_000, 2_000_000, 2_010_000, DeviceRefused),
            (1_550_000, 150_000, 2_000_000, DeviceRefused),
            (1_550_000, 150_000, 149_999, DeviceRefused),
        ] {
            let boot = BoardBoot::scenario(Access::KnownFresh);
            let mut a = started(&boot);
            a.observe(DEMO, Release(T, CLICK + release));
            a.observe(DEMO, DeviceCheck(T, T.issued + returned, T.issued + handoff));
            assert_eq!(a.phase, expected);
            a.observe(DEMO, a.protected(CLICK, DEMO));
            a.observe(DEMO, Issue(T));
            a.observe(DEMO, Release(T, CALLBACK));
            assert_eq!(a.phase, expected);
        }
    }

    #[test]
    fn cancelled_callback_cannot_follow_an_identical_window() {
        let boot = BoardBoot::scenario(Access::KnownFresh);
        let mut a = boot.open(DEMO, 0).unwrap();
        let pending = a.protected(CLICK, DEMO); // 9.900 s
        assert!(matches!(boot.open(DEMO, CLICK), Err(Withheld))); // concurrent
        a.observe(DEMO, Cancel); // before callback at 10 s
        assert!(matches!(boot.open(DEMO, 9_950_000), Err(Withheld)));
        a.observe(DEMO, pending);
        a.observe(DEMO, Issue(T));
        a.observe(DEMO, Release(T, CALLBACK));
        assert_eq!(a.phase, Withheld);
        drop(a);
        assert!(matches!(boot.open(DEMO, CALLBACK), Err(Withheld)));
        assert!(boot.possible_release.get().is_none());
    }

    #[test]
    fn prompt_identity_and_origin_are_independent_of_page_equality() {
        // Independent first attempts, not permission to reopen after cancellation.
        for (foreign, when, accepted) in [
            (true, 9_985_000, false),
            (false, CLICK, false), // action predates the prompt
            (false, 9_985_000, true),
        ] {
            let boot = BoardBoot::scenario(Access::KnownFresh);
            let opened = 9_950_000;
            let mut a = boot.open(DEMO, opened).unwrap();
            let callback = if foreign {
                // Even identical fields and opening time cannot identify this prompt.
                let prompt = Rc::new(Prompt { page: DEMO, opened });
                Success(CALLBACK, Some(ProtectedEvent { prompt, page: DEMO, when, gesture: T.gesture }))
            } else {
                a.protected(when, DEMO)
            };
            a.observe(DEMO, callback);
            a.observe(DEMO, Issue(T));
            a.observe(DEMO, Release(T, CALLBACK + 20_000));
            assert_eq!(a.phase, if accepted { Released(T) } else { Withheld });
            assert_eq!(boot.possible_release.get(), accepted.then_some(&T));
            if accepted {
                assert!(matches!(boot.open(DEMO, CALLBACK + 20_001), Err(Unknown)));
                a.observe(DEMO, DeviceCheck(T, T.issued + 150_000, T.issued + 1_800_000));
                assert_eq!(a.phase, WouldAdmit);
            }
        }
    }

    #[test]
    fn missing_continuity_never_proves_cancellation() {
        let before = BoardBoot::scenario(Access::KnownFresh);
        let mut pending = started(&before);
        before.lose_continuity();
        pending.observe(DEMO, Release(T, CALLBACK));
        assert_eq!(pending.phase, Withheld);
        assert!(before.possible_release.get().is_none());
        assert!(matches!(before.open(DEMO, CALLBACK), Err(Unknown)));

        // Suppose OTA won Ready, then the upload was rejected before a late
        // action. Neither that rejection nor a predicted device refusal tells
        // the workstation what happened. No OTA or device execution here.
        for observation in [UploadRejected, DeviceCheck(T, T.issued + 2_000_000, T.issued + 2_000_001)] {
            let boot = BoardBoot::scenario(Access::KnownFresh);
            let mut sent = started(&boot);
            sent.observe(DEMO, Release(T, CALLBACK));
            assert_eq!(boot.possible_release.get(), Some(&T));
            boot.lose_continuity();
            sent.observe(DEMO, observation);
            assert_eq!(sent.phase, Unknown);
            drop(sent);
            assert_eq!(boot.possible_release.get(), Some(&T));
            assert!(matches!(boot.open(DEMO, CALLBACK + 1), Err(Unknown)));
        }
        // A replacement with no surviving record lacks continuity too.
        let replacement = BoardBoot::scenario(Access::Lost);
        assert!(matches!(replacement.open(DEMO, CALLBACK + 1), Err(Unknown)));
    }

    #[test]
    fn dropping_the_window_does_not_restore_the_opportunity() {
        for release in [false, true] {
            let boot = BoardBoot::scenario(Access::KnownFresh);
            let mut a = started(&boot);
            if release {
                a.observe(DEMO, Release(T, CALLBACK));
            }
            drop(a);
            let expected = if release { Unknown } else { Withheld };
            assert_eq!(boot.open(DEMO, CALLBACK + 1).err(), Some(expected));
        }
    }

    #[test]
    fn after_release_stop_or_silence_is_not_cancellation() {
        let restamped = Challenge { issued: T.issued + 1, ..T };
        for event in [
            ReplyLost,
            Cancel,
            ChannelLost,
            OwnerCredentialLost,
            Release(T, CALLBACK),
            DeviceCheck(restamped, T.issued + 1, T.issued + 2),
        ] {
            let boot = BoardBoot::scenario(Access::KnownFresh);
            let mut a = started(&boot);
            a.observe(DEMO, Release(T, CALLBACK));
            a.observe(DEMO, event);
            assert_eq!(a.phase, Unknown);
            a.observe(DEMO, DeviceCheck(T, T.issued + 1, T.issued + 2));
            a.observe(DEMO, Issue(T));
            assert_eq!(a.phase, Unknown);
            drop(a);
            assert!(matches!(boot.open(DEMO, CALLBACK + 1), Err(Unknown)));
        }
    }
}
