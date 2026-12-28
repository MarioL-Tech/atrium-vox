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
    // Only this exact recorded pair of boots is in scope. Never accept live inputs.
    if page != DEMO {
        return writeln!(out, "Stopped: the review no longer matches the example. Nothing sent.");
    }
    writeln!(out, "\n{} — two turquoise eyes, ring and IDLE, held for two seconds.", page.action)?;
    writeln!(out, "One static face only. No update, listening or automatic repeat.")?;
    writeln!(out, "\nBoard: {}    Owner: {}", page.board, page.owner)?;
    writeln!(out, "Peer:  {}     Channel: {}", page.peer, page.channel)?;
    writeln!(out, "Boot:  {}    Ready: {} µs", hex(&page.current.boot), page.current.ready_us)?;
    writeln!(out, "\nExample audit · both applications match; both marked VALID.")?;
    writeln!(out, "Earlier: A was running. The old B is not the reviewed replacement.")?;
    for (i, label) in
        ["A · recovery, no display", "B · running and selected, no display commands on boot"]
            .iter()
            .enumerate()
    {
        let image = page.current.images[i];
        writeln!(out, "{label}")?;
        writeln!(out, "  Sequence {} · {} bytes", page.current.sequence[i], image.bytes)?;
        writeln!(out, "  SHA-256: {}", hex(&image.digest))?;
    }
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

    #[derive(Clone, Copy, Debug, PartialEq, Eq)]
    struct Challenge {
        gesture: u32,
        nonce: u32,
        issued: u64,
    }

    struct ProtectedEvent {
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

    struct Attempt {
        frozen: Review,
        phase: Phase,
    }

    fn fresh(from: u64, to: u64) -> bool {
        matches!(to.checked_sub(from), Some(0..2_000_000))
    }

    impl Attempt {
        fn open(page: Review) -> Self {
            Self { frozen: page, phase: if page == DEMO { Reading } else { Withheld } }
        }

        // Every observation must belong to the same uninterrupted review.
        // A terminal result is sticky, even if an earlier value returns.
        fn observe(&mut self, live: Review, event: Event) {
            let same = live == self.frozen;
            self.phase = match (&self.phase, event) {
                (Withheld | Unknown | DeviceRefused | WouldAdmit, _) => return,
                (_, Recheck) if same => return,
                (Reading, Success(callback, Some(p)))
                    if same && p.page == self.frozen && p.gesture != 0 && fresh(p.when, callback) =>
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
                    Released(echo)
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
        }
    }

    const T: Challenge = Challenge { gesture: 41, nonce: 53, issued: 121_000_000 };
    const CLICK: u64 = 9_900_000;
    const CALLBACK: u64 = 10_000_000;

    fn protected(when: u64, page: Review) -> Event {
        Success(CALLBACK, Some(ProtectedEvent { page, when, gesture: T.gesture }))
    }

    fn started() -> Attempt {
        let mut a = Attempt::open(DEMO);
        a.observe(DEMO, protected(CLICK, DEMO));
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
                let mut a = Attempt::open(DEMO);
                a.observe(DEMO, if trusted { protected(when, DEMO) } else { Success(CALLBACK, None) });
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
            let mut a = Attempt::open(DEMO);
            a.observe(DEMO, veto);
            assert_eq!(a.phase, Withheld);
            a.observe(DEMO, protected(CLICK, DEMO));
            a.observe(DEMO, Issue(T));
            assert_eq!(a.phase, Withheld);
        }
        let stale = Challenge { gesture: 40, ..T };
        for veto in [Cancel, OwnerCredentialLost, ChannelLost, Issue(stale)] {
            let mut a = Attempt::open(DEMO);
            a.observe(DEMO, protected(CLICK, DEMO));
            a.observe(DEMO, veto);
            assert_eq!(a.phase, Withheld);
            a.observe(DEMO, Recheck); // restored credentials and original channel
            a.observe(DEMO, Issue(T));
            a.observe(DEMO, Release(T, CALLBACK));
            assert_eq!(a.phase, Withheld);
        }
        for veto in [Cancel, OwnerCredentialLost, ChannelLost, Issue(T), Release(stale, CALLBACK)] {
            let mut a = started();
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
            assert_eq!(Attempt::open(other).phase, Withheld);
            let mut a = Attempt::open(DEMO);
            a.observe(DEMO, protected(CLICK, other));
            assert_eq!(a.phase, Withheld);
            let mut b = started();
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
            let mut a = started();
            a.observe(DEMO, Release(T, CLICK + release));
            a.observe(DEMO, DeviceCheck(T, T.issued + returned, T.issued + handoff));
            assert_eq!(a.phase, expected);
            a.observe(DEMO, protected(CLICK, DEMO));
            a.observe(DEMO, Issue(T));
            a.observe(DEMO, Release(T, CALLBACK));
            assert_eq!(a.phase, expected);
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
            let mut a = started();
            a.observe(DEMO, Release(T, CALLBACK));
            a.observe(DEMO, event);
            assert_eq!(a.phase, Unknown);
            a.observe(DEMO, DeviceCheck(T, T.issued + 1, T.issued + 2));
            a.observe(DEMO, Issue(T));
            assert_eq!(a.phase, Unknown);
        }
    }
}
