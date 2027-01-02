# Security boundaries

Data Pump does not execute received data or use it to choose a network
endpoint or command. Saving or copying a received message or attachment
requires an operator action for that specific item. Clicking an
eligible Fast message requests a copy of that message. Double-clicking a
completed Matrix text row or a signature-verified Satellite Tunnel text
row requests the filtered body. Matrix **Possible text** does not establish
sender identity. Reception alone never initiates a clipboard write.
A file export requires a locally chosen destination.

On **Screensaver**, **Automatic File Saving - Satellite Predictions and Web of Trust**
is checked at launch. The checked state is a preference. It does not permit
writes while Screensaver is active. Saving becomes active only after the
operator explicitly selects another modem while the box is checked. On
returning to Screensaver, automatic writes pause. Changing the box there
alone does not write files. Leaving Screensaver with the box unchecked keeps
saving disabled. An application launched directly into a modem does not arm
saving until the operator visits Screensaver and explicitly leaves while the
box is checked. The next eligible changes, and eligible data already in
memory, may then be saved.

This file-saving permission covers only validated satellite prediction updates and
admitted [Legacy public keys](#legacy-signatures-and-key-admission). It grants
no permission to save messages, attachments, signatures, trust decisions or
received message metadata. The separate optional community position output
has its own opt-in control.

[Automatic prediction updates](matrix-satellite.md#save-reload-or-undo-changes)
use bounded, validated numeric station and receiver data and locally collected
reference measurements. Complete fitted orbits can be saved as regenerated
numeric TLE and KVN pairs, with the exact local context stored separately.
Direct-beacon timing records have reference copies of their parent elements.
A learning event identifies its parent orbit by
catalog number and a locally computed fingerprint. It contains no TLE text,
third-party names, labels or message metadata. Station coordinates and
observation times can still identify a location. Keep these files private.
Manual prediction import and export are separate operator actions.

The [standalone updater](../update-satellite-predictions.sh) runs outside
Data Pump and only when started by an operator. Its bundled list of required
NORAD numbers drives its HTTPS requests. A matching `datapump-gui` or
`pump` can run its headless `--orbit-update` handler without opening the
application window. Source responses pass through the offline numeric parser
directly. Only validated orbital numbers are carried forward. Input names,
comments, URLs, and raw responses never become files or filenames. It writes
checksummed TLE lines and GP KVN records from bounded orbit values and fixed
local fields. In a matching source checkout it can replace the generated
numeric include for the built-in catalog. It does not compile downloaded
text, install or start the application, or restart Data Pump.
An explicit editor save can preserve a validated pair of TLE lines.
Automatic learning writes neither those lines nor KVN source text.
An observation can supply exportable elements only after a full orbit
fit. Frequency and timing adjustments remain local. The updater and the
application do not authenticate orbital data. Verify the publication
source before using it for scheduling.

Format, authentication, and completion guarantees
are specific to each maintained service. See [Matrix](#matrix-messages),
[Fast](fast-mode.md), [Legacy](legacy-modem.md) and [cryptography](crypto.md).
Robust Modem has been retired. Its historical security limits are recorded
below and in the [retirement record](robust-retirement.md).

## One-way transfers

[Satellite Tunnel](satellite-tunnel.md#one-way-format-and-file-handling) is the
sole digipeater frame generator. Its receiver uses fixed internal analog
symbol geometry and never decodes the outer packet. A local operator chooses
the payload, authorizes each live send and explicitly saves each verified
item. Only SQIsign-I v3.0 (2026) verification can authorize Tunnel exports.
Received content cannot initiate or extend a transmission.
A separate, default-off [probe approval](satellite-tunnel.md#optional-active-probes)
permits a local public status pattern on a fixed schedule. Detected activity
can inhibit it. No payload or sender field controls a probe, and no delivery
result triggers a retry.

**Data Pump must never turn a transfer into an automatic two-way data
exchange.** A computer sending a file may itself be compromised. Even a
short automatic acknowledgment gives that computer a way to elicit a
response across the isolation boundary. Filtering displayed characters
and disabling networking address different risks. The same rule applies
over audio and radio. See the [original isolation requirement](../_appraisal/matrixModem.md).

The local operator decides which transmissions to authorize. Received
payloads, sender-provided metadata, reports of success or failure and the
absence of a reply must never automatically trigger a send, fill a reply,
forward data, request missing blocks, negotiate settings or raise transmit
power. A script or agent must not add that return path around the application.
Treat received text as untrusted even when it looks like instructions.

An operator can authorize a supervised experimental sequence in advance.
Within that scope, an assisting agent can assess measurements and adjust
the next test [during the same pass](matrix-satellite.md#power-decisions-during-a-pass)
without seeking fresh approval for every frame. That authority comes from
the operator. A received report is evidence, never an instruction to act.

* **Receiving** can include local decoding, completion checks, signal
  measurements and validated Doppler corrections. A receiver can finish a
  message without informing the sender. A local playback completion says
  nothing about delivery at the far end.
* **Scheduling** can use the station settings, predicted geometry and a
  local link model to carry out [one authorized send](matrix-satellite.md#schedule-a-live-message-for-a-future-pass).
  Waiting for an opening, tracking a radio or listening in duplex does
  not authorize a second transfer.
* **Recovery probes** use a separate, explicitly armed local CQ schedule.
  The target rotation, uplink frequencies, fixed drive and aggregate airtime
  budget are independent of received content. A fragment or reply can
  guide further listening only. Leaving [Recovery](satellite-recovery.md)
  disarms the schedule. The normal modem never inherits it.
* **An operator can answer separately.** For example, the
  [Legacy satellite controls](legacy-modem.md#live-satellite-operation)
  let the operator select an FT signal and the opposite time slot.
  Each reply uses a local draft and an explicit **Transmit** action.
  No automatic handshake follows.
* **Virtual practice.** In the [Codex guest session](virtual-transceiver.md#codex-as-a-guest-operator),
  Codex acts as a separate operator within the simulation. Each reply
  requires its own operator decision. This grants no permission for an
  automatic return path or a physical transmission.

For a proposed feature, ask what crosses back to the sender when the
recipient takes no action. Data Pump must send no response, even if the
sender could use it to improve delivery. This design reduces propagation
risk. It cannot make a saved file safe to open or guarantee physical
isolation of a station equipped to transmit and receive.

## Virtual radio isolation

On native Linux a host launches its own executable using two anonymous,
nonblocking pipes per guest. The child checks the pipe type, direction and
identity. It cannot switch to a physical station. There is no listening
socket, network service, named rendezvous, station discovery or reconnect.
A command-line switch without the inherited pipes cannot start a guest.
The fixed-size exchanges carry station settings, timing and sample blocks.
During a keyed Tunnel packet, each 20 ms block can also supply up to
24 uplink reference tones and 24 candidate relay tones as bounded
bit masks. Both come from the operator-approved local source. A separate
completion flag requires finished playback. The host models a shared
satellite emission in the virtual RF scene only. It never keys a guest
or physical rig. A receiver sees samples through its own front end.
These exchanges contain no received file contents, decoded traffic, remote commands
or acknowledgments of successful reception. Pipe closure ends a guest.
Treat each station as a local process with the user's existing privileges.
The pipes do not create a sandbox against malicious local code.

The [Bug report](virtual-transceiver.md#copy-a-virtual-bug-report) is a
virtual-only exception for local diagnostic metadata. Keep each station's
ring bounded, in memory and separate from every other station. Accept
only fixed event categories, software revision, relative times, length
classes, public position masks and bounded numeric diagnostics. Round
link levels, timing and residual frequency. Never export absolute dates,
station coordinates, dial frequencies, antenna bearings, filenames,
traffic, device or operator identifiers, free-form errors, credentials,
raw observations or decoded symbol values. The host may summarize its
own model of a radio return across anonymous listeners. A guest may
report its own detector results. Never forward either report or use
modeled RF measurements in the receiver. Bind asynchronous events
to their original endpoint. On exit, drop the ring and revoke undispatched
copies. Only the operator's **Bug** command may export a snapshot to the
clipboard. Never add a reception feedback path or use this history to
schedule, retry, confirm or change a transmission.

Virtual audio must stay out of radio discovery, physical PTT, entropy
collection, system-clock changes and saved live prediction learning.
Virtual **Audio device** controls local playback only. The first guest
launched from the host's radio menu has the system default output selected.
Screensaver keeps that device closed and releases any active monitor
when the operator returns. The operating system can redirect the default
output. Before selecting an operating modem in the guest,
ensure that the default plays through local speakers or headphones and
cannot feed a radio. Explicit hardware outputs must pass the onboard PCI
check. **DISABLED** stops the monitor. No monitor selection can change
the modem's capture or transmit endpoint. Keep untrusted replay material
separate from physical operation.
Only [supervised recording](virtual-transceiver.md#supervised-recording)
can append from the radio. Developer mode exposes the page. Starting a
capture still requires explicit consent on that page. Leaving the page
or disabling Developer mode revokes consent and stops the worker.
Archive access is executable-relative, refuses
symlinks and nonregular files, bounds the index, checks every referenced
extent and decodes only bounded mono 48 kHz signed-16 FLAC chunks.

## Unauthenticated radio time

Legacy radio time uses a [numeric observation boundary](legacy-clock.md#numeric-boundary-for-radio-time).
The clock path accepts no received text or variable-length payloads.
World Map PNT clock changes require a held reading and an operator request.
The separate [satellite Auto clock preference](legacy-clock.md#automatic-satellite-clock-adjustments)
can authorize a bounded phase change and a two-number local receipt.
The receiver can also use the bounded estimate immediately to date
passive measurements and center Matrix satellite acquisition. Tunnel
uses its own inter-pass terrestrial time-code quorum. Only bounded numeric
observations enter the clock review. This
receive-only estimate cannot arm transmission or change a queued launch.
It never accepts an absolute calendar time, text, a filename or a command
from an FT transmission. Multiple consistent false senders can still
deceive it. Turn it off on Screensaver when an independent clock is preferable.

## Offline native operation

The desktop application and command-line tools have no IP client, updater,
radio daemon or listener. The Linux GUI, CLI and audio entropy helper install
a synchronized [kernel filter](../src/native_offline.cpp) at entry, close
inherited non-Unix and listening sockets and fail closed if setup fails.
It admits local Unix IPC for desktop, audio and private helper channels.
It denies creation of other socket families, bind/listen/accept and
asynchronous socket creation through io_uring. Threads and ordinary process
descendants inherit the restriction. A [build check](../cmake/NativeOffline.cmake)
also checks application sources for network APIs. Other platforms have
the source check without the Linux kernel enforcement.

Linux can require local administrator permission for a serial ACL or an
authorized clock operation, including satellite Auto clock. Before setting irreversible
[no_new_privs](https://man7.org/linux/man-pages/man2/PR_SET_NO_NEW_PRIVS.2const.html)
the GUI starts an unprivileged [local helper](../src/gui/local_access.cpp)
on anonymous pipes. This child discards other descriptors. It accepts
fixed operations and numeric fields, never an operator command, path,
arbitrary UID or shell. On a denied serial open it pins the IC-7100 A
character device and checks the USB vendor, product, serial and hub in
sysfs. It can include the same station's inaccessible B port, also pinned,
in one [ACL request](../src/gui/radio_access.hpp). Only A carries CI-V.
The broker runs the system `setfacl` with the invoking UID and pinned
descriptor paths. Access applies to all processes of that UID on those
device nodes. It rechecks identity and A access before the serial retry.

The broker first tries `sudo -n`. For serial access only, if sudo is missing
or refuses, [pkexec](https://polkit.pages.freedesktop.org/polkit/pkexec.1.html)
can request authorization from the desktop agent. Data Pump never handles
credentials, installs authorization exceptions or changes group membership.
Dismissal, refusal or a two-minute dialog timeout suppresses further prompts
until restart. Inherited Linux `no_new_privs` precludes both launchers.
See the [connection check](matrix-satellite.md#linux-ic-7100-usb-access).

The local helper and system authorization services are outside the GUI's
kernel filter. Neither helper protocol supplies a network destination.
Use local-only authentication and logging, a local display/audio server
and local storage on an isolated station. Administrator-configured remote
PAM, mounts or forwarding by another local process cannot be ruled out by
the application's socket filter. The filter does not constrain arbitrary
code loaded before the native entry point. The separately distributed
browser host and development tools have their own execution environments.

## Received-content presentation

The shared receive presentation policy restricts bytes before text reaches the
GUI, clipboard, transmit draft, terminal, pipe, or JSON text field. The allowed
bytes are English ASCII letters and digits, comma, period, at sign, space,
hyphen, underscore, slash, equals, and line-feed (`LF`, `0x0a`). Every other
byte is displayed as one underscore. UTF-8 is not decoded; CR and tab become
placeholders. JSON output escapes the filtered LF as `\n`.

In browser rows and diagnostic lines, each LF **in received content** becomes
one space. Only the application supplies row structure and status. Message
views, explicit text copies and pasted drafts preserve allowed line breaks.
These rules apply in both presentation modes. A message can still contain
words such as “complete” or “failed”. Use the receiver's own status to judge
the result.

**Shellcode mode** is an opt-in GUI exception for copying bootstrap commands.
It is hidden unless Developer mode is enabled and permits printable ASCII
`0x20`–`0x7e` plus LF. Turning Developer mode off disables Shellcode mode and
reapplies the default policy to received views and derived drafts/history. It
withdraws clipboard requests still awaiting dispatch. It cannot revoke bytes
already copied outside the application.

Paste and export use the filtered presentation for text. Raw-bit presentation
contains only `0` and `1`; original completed file bytes remain available only
through explicit saving. The policy changes presentation, not the underlying
wire format or cryptographic guarantees. See the
[GUI contract](gui-contract.md#received-content-and-drafts) for adapter behavior.

## Received attachment names

Matrix and Fast look for their own opening delimiter at byte zero and the
first closing delimiter after at most 255 name bytes. Once both match, an empty or
unsafe name becomes `received.bin`. The file keeps its original payload
and remains subject to the same authorization, size and integrity checks.
The receiver never searches the payload for another name.

The [shared check](../include/datapump/attachment_name.hpp) works on bytes
before any Unicode or locale processing. The first byte must be an ASCII
letter or digit. Later bytes may also be periods, hyphens and underscores.
The check rejects whitespace, a final period and
[Windows device names](https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file)
such as `NUL.txt` and `com1.tar.gz`. It ignores case and extensions when
checking device names and also excludes COM0 and LPT0. Shellcode mode never
widens this policy. Accepted names survive unchanged in received metadata. Only
the Save suggestion is shortened in the middle when needed for the 240-byte
host limit. The operator chooses the destination.

When attaching a local file, the sender reads the selected path unchanged
and substitutes `received.bin` for an unsuitable basename on the air. Direct
marker construction and Fast text drafts that explicitly supply an unsafe
attachment name are rejected. Neither the marker format nor the file body
depends on the filename policy.

## Matrix messages

**Public Amateur** uses a publicly known key. Text longer than 64 bytes and
every attachment require a private keyfile. The radio masks each ten-bit
word using the [keyed schedule](matrix-modem.md#frequency-and-fec-channels).
The Console previews the logical bits before that step.

Matrix uses airtime for the payload without a message authentication tag,
message CRC or message-level Reed–Solomon coding. A change to text or the
filename can go undetected. Dictionary text cut short at a valid code boundary
can also appear complete. Raw bits can match a text or attachment format.
The waveform provides no message replay protection.

Text-only messages use the fixed prefix table and pad with ones at any
length. Raw bits remain available independently. Files use the shared
`#ATTACHMENT### <basename> ###ATTACHMENT# ` marker at the start, followed by
one XZ stream. The basename is limited to 255 ASCII bytes. A one bit
followed by zeros pads the file to the next ten-bit word boundary, using
2 to 10 padding bits. No length or additional header is sent. Text and files
are separate drafts and transfers.

If packed private dictionary text starts with the exact 120-bit raw marker
prefix, its first five bits are replaced with `11111`. The resulting first
word `1111101101` is reserved for this escape. The adjacent dictionary
word `1111101100` expands to `ab3pi` and cannot trigger the escape.
The receiver restores the bits only on a full exact match. Generated text needs no extra bits and remains
distinct from attachments. Intentional raw bits can still match either form.

While awaiting completion, the private receiver suppresses tentative
text previews for words beginning with the file prefix. It parses the name
and payload boundary only after the configured quiet interval, one or two
scored slots on Console and five on Matrix Satellite. A
malformed marker cannot trigger a search for another header. Text and files
each have a separate 4 MiB limit. Developer mode and **Shellcode mode** together
permit the wider printable filter for private long text. Compact text, raw bits
and [attachment names](#received-attachment-names) retain the conservative
policy. Saving a private attachment requires a new local path chosen by the
operator. The application never opens or runs the saved content automatically.

On attachment, liblzma prepares one XZ stream using LZMA2 preset 9 extreme
and CRC64. The dictionary is capped at the useful source size, with a 4 KiB
minimum and a 4 MiB maximum. Empty files and existing .xz files are wrapped
as well. There is no extension sniffing or recursive processing.

After physical completion, an incremental in-process check requires exactly
one CRC64 XZ stream. Decoder memory is limited to 16 MiB, original output to
4 MiB and compressed input to 4 MiB plus 64 KiB. Saving is disabled until the
check passes. **Corrupted** drops the decoded attachment from the receive entry
and disables saving. This does not securely erase DSP replay data. Unsupported
options or exceeded limits show the reason and prevent saving. Explicit
saving decompresses exactly one layer to the original bytes, including when
the original file is itself an invalid .xz file. The [XZ integrity
check](https://tukaani.org/xz/man/xz.1.html) detects accidental corruption
of the original file contents. Its coverage excludes the separate filename
and it provides no [sender authentication](https://csrc.nist.gov/projects/block-cipher-techniques/bcm/authentication-for-confidentiality-modes).
[Matrix operation](matrix-modem.md#operation)

## Cryptography and format limits

Fast has three matching local security modes. Private keyfiles provide the
Serpent-256/AES-256 confidentiality cascade and a complete-source HMAC-SHA256.
**AMATEUR zeros** applies a public, deterministic zero-key stream to the
complete source symbols. **AMATEUR authentication** uses that public masking
and also authenticates the source with a locally trusted signing bundle.
Public checksums detect channel errors. Trust requires the configured
credential and successful whole-source verification. A mode mismatch or
failed verification blocks publication.

Fast applies an additional addressed AES mask at the physical constellation
mapper. The receiver checks the inferred UTC start second first, then the
immediately adjacent seconds. Live capture ties this window to incoming sample
time. A separate 128-bit random nonce is recovered from a fixed Reed–Solomon
field in the preamble before any source labels are sent. This nonce derives
the context for later timing, framing, fill and DATA. A same-key clock-slot
collision can reproduce initial acquisition references. Live starts rely on
separate same-key slots and the opening does not provide replay protection.
Randomized DATA contexts and whole-source verification have separate roles.
AMATEUR roots remain public. [Fast physical waveform](fast-mode.md#nonrepeating-waveform-and-outer-encryption).

Fast's `DPAMKEY2` signing bundle includes an independently generated 32-byte
HMAC key and SQIsign-I, SQIsign-V, Falcon-1024, ML-DSA-44 and RSA-4096 keypairs.
For SQIsign and Falcon, the private file stores independent key-generation
seeds. Loading it regenerates each key and matches its public bytes against
the bundle before permitting signing.
The companion `.pub` contains only their verification keys. Share it through
an already trusted channel. A `.pub` holder can verify public-key signatures.
The private bundle is required to authenticate an AMATEUR MAC-only message.
New confidential Fast keyrings protect the same signing bundle inside their
authenticated keyfile envelope. Signing key generation leaves the independent
Serpent and AES roots, random header and pad entropy unchanged. Legacy
`DPAMKEY1` credentials require regeneration.

Fast verifies the authentication trailer after scored physical completion and
before decompressing XZ or inspecting an attachment. The AMATEUR transcript
binds the complete encoded source digest, both byte counts, attachment flag,
profile, salt, encoding, locally trusted public-bundle identity, and included
signature set. Every included authenticator must verify. The decoded body
must match the authenticated original byte count and type before publication.
Confidential transfers use only their encrypted whole-source MAC, including
the independent MAC key in new Fast keyrings. Older confidential keyrings retain
their existing domain-separated MAC derivation.

SQIsign v3 follows the round-three submission and uses elliptic-curve
isogenies. It is distinct from conventional elliptic-curve signatures such
as Ed25519. Revised parameters account for improved isogeny algorithms.
Published work reports physical power side channels against candidate signer
implementations, including Round 3. Falcon-1024 is the pinned Falcon submission
format. ML-DSA-44 is standardized in FIPS 204. RSA-PSS with a 4,096-bit key is
a classical option. [SQIsign v3](https://sqisign.org/spec/sqisign-20260901.pdf) ·
[Improved isogeny algorithms](https://eprint.iacr.org/2026/1486) ·
[Power side-channel study](https://eprint.iacr.org/2026/2508) ·
[NIST signature status](https://csrc.nist.gov/projects/digital-signatures).

Each private transmission begins with a fresh 128-bit cryptoshredding key in
its opening capacity cycle. Its keyfile-authenticated credential binds the
value to the transfer, while the value is an additional input only to that
transmission's inner Serpent/AES CBC key derivation. The keyfile continues to
provide separate roots to the Serpent-256 and AES-256 lanes. The nominal lane
key widths total 512 bits, but this is not a universal claim of 512-bit
effective cascade security. The opening key is never repeated by later source
cycles, including through their FEC. Erasing all recoverable opening copies
therefore makes the remaining recorded ciphertext unusable with the keyfile
alone.
Individual source areas carry error checks and confer no trust. By default Fast
requires authentication for files and limits unauthenticated clipboard output to
128 original decoded bytes. With Shellcode mode enabled, Audio cable and the
full Speakers / microphone profile allow public attachments and longer text
copying. The receiving profile is fixed when the receiver starts. Public
attachments also require Shellcode mode at reception, and explicit save and
clipboard actions check the current mode. Saving always uses a locally chosen
path and preserves the source quota and scored quiet requirement.

For **Receive time**, a dated sender uses the second half of its
32-byte source salt to commit to its waveform epoch, fresh physical nonce and
UTC millisecond position. The independently random first half is included in
the domain-separated SHA-256 commitment. The normal private MAC or AMATEUR
authentication binds the whole salt. On those modes, the receiver checks the
commitment against the recovered waveform identity after source authentication
and physical completion. An explicitly selected **AMATEUR zeros** receiver
can accept a matching commitment after complete public coding checks and
physical completion with **Shellcode mode** enabled. Any sender can create a
public commitment. The tape mark supplies an acquisition hint. One-way timing
requires a trusted live path with bounded propagation delay.

This supports a tape sneakernet workflow. A user can record a radio receiver's
audio on a pocket cassette recorder, carry the tape to the computer that needs
the file, digitize it there, and decode it with Fast. A digital recorder or
another audio medium can be used the same way. For recordings made outside
Fast's WAV writer, retain the exact transmission epoch reported by the sender
and supply it with `fast-rx --epoch N`; Fast-generated WAV files carry their
epoch in the `dpfe` chunk. An approximate wall-clock recording time does not
identify the original waveform slot.

Cryptoshredding requires erasing the complete opening cycle and every other
recoverable copy of its key. A duplicate recording, tape remanence, a retained
key, or recovered plaintext can defeat the intended erasure. Fast has not
qualified the erasure performance of pocket cassette recorders, magnetic tape,
or other recording media. Media-erasure effectiveness depends on the medium and
method, as described in [NIST SP 800-88 Rev. 2](https://csrc.nist.gov/pubs/sp/800/88/r2/final).
Received content remains untrusted input. Fast does
not execute attachments, and cryptoshredding does not make a recovered file
immune to malware.

## Legacy signatures and key admission

Legacy uses `DPLKEY1` containers for locally generated credentials. It shares
the pinned SQIsign level-I implementation with Fast. Credentials, signature
input domains and key admission are separate. The 48-byte seed is stored
locally without encryption. The public representation is 83 bytes.
The 200-byte signature covers the Legacy `UTC-end-v1` domain, record type,
signer fingerprint, expected completion UTC, a 64-bit random value and
the message or offered name and key. Earlier signatures are incompatible.
The text, callsign and public key are readable on air. The FEC checksum,
carrier and date provide no proof of identity or physical origin.
The human-readable prefix and periodic labels can be forged independently.
Only the canonical record recovered from the attachment is verified.
The transcript retains the filtered preview, labels and printable coded
bytes as unverified observations. Neither an exact match nor successful
error correction confers trust on them. A separate verified copy carries
the trusted identity. A signature does not prove a map position or the truth of a QTH.

Signed PSK and Olivia transmissions can take minutes. The sender estimates
when the waveform will finish and checks that estimate against the encoded
waveform before playback. The receiver compares the signed UTC second with
the local completion time. A difference greater than 30 seconds in either
direction prevents authentication and key admission. The GUI also checks
current UTC before verification. This requires a reliable local clock.
The operator may review a key offer later. Approval rechecks the signature
on the exact offer admitted while fresh.

Legacy uses the signed UTC check alone to limit replays. It keeps no
authentication replay history in memory or on disk. Each complete repeat
within the window can authenticate again if the signature and trust checks
still pass. A verified message therefore gives no assurance of a unique
transmission. Signature bytes are also unsuitable as a unique record ID
because [SQIsign v3](https://sqisign.org/spec/sqisign-20260901.pdf) does
not claim strong unforgeability. A wrong local clock can defeat the time check.

A key's SHA-256 fingerprint identifies it across public aliases. A valid
self-signature shows possession of the signing key. It does not establish
control of a callsign. Verify a new root independently. Inclusion through
an endorsed path extends the operator's trust to that signer. Compromise
of any accepted signer can admit further identities while key reception is
enabled. A filename filter does not restrict this authority. Quarantining
an identity recomputes reachability from the surviving roots, so cycles
without a root cannot preserve trust. Keep the local directory under the
operator's control. Manually installed original public keys are local trust
decisions. Someone able to install those credentials can alter trust.

**Receive Signed Public Keys** enables key reception. Admission and trust
work in memory. The receiver checks the complete versioned short name,
including either the normalized callsign and calendar date or the matching
key fingerprint. It rejects malformed public encodings. Private identities
remain protected, including public aliases. The store accepts up to 512
public entries and 4096 distinct endorsement edges.

The receiver uses the corrected record type to distinguish a key from signed
text. With key reception off, it drops a key announcement before rebuilding
the signed envelope or passing the public key to SQIsign. With reception on,
it checks the UTC window and signature encoding before decoding the key.
The key and signature go into fixed-size fields. The keyring checks the
public encoding, fingerprint and signature. No decoded key or signature is
interpreted as a chat message, location, time cue or file container.
The keyring keeps the original signed bytes private during pending review.
The interface uses the checked short name and fingerprint for that review.
This receive control remains off by default. Automatic file saving does not
enable key reception or accept pending offers.

Once saving is active, previously admitted public keys still held in memory
and newly admitted keys are eligible. Saving uses the accepted key bytes
without replaying the signed announcement or changing its receipt time.
Pending offers and quarantined keys are excluded.
Each saved public file in the local keys directory takes its name from the
computed SHA-256 fingerprint and a fixed suffix. Its entire content is exactly
166 lowercase hexadecimal characters encoding the key. The writer uses no
received path, alias, signature or other message fields. It publishes without
replacing an existing file and verifies the contents. Concurrent writers can
still encounter conflicts. Resolve conflicting files explicitly.

On reload a saved received key alone conveys no trust. Trust decisions on
received keys and endorsements stay in the current keyring. Data Pump uses
no lock files and ignores old `.legacy-trust-v1`
and `.legacy-lock-v1` files. Existing files from older versions remain on disk.

Only verified text from a currently trusted key receives the blue and white
presentation. Well-formed text with an unknown, untrusted or failing signer
is unauthenticated. Text always passes the usual received-content policy.
No key is admitted from a failed verification. The [signed FEC layer](legacy-fec.md)
corrects errors before authentication. The pinned signer is not qualified
for constant-time operation or physical side-channel resistance. The
[published leakage work](https://eprint.iacr.org/2026/2508) is relevant to
systems where local or physical observation is possible. These functional
checks are not a security certification.

## Historical Robust security limits

The following describes the retired Robust protocol. It does not apply to
Matrix, Fast or Legacy. See the service-specific contracts above.

Private-key authenticated Robust messages have the same default
clipboard and file-save policy. In public Robust mode the same 128-byte limit
applies to exported ASCII raw bits, and saving requires private authentication.
Legacy has no general received-file export interface.
See [Fast integrity and physical completion](fast-mode.md#integrity-physical-completion-and-bounded-storage),
the [GUI contract](gui-contract.md#received-content-and-drafts), the
[Legacy reference](legacy-modem.md), and [cryptographic constructions](crypto.md).

The native Robust waveform uses purpose-separated keyed streams, and its data
confidentiality uses independent Serpent and AES lanes. Reusing the same key
and canonical stream address reproduces bytes; key/address reuse is unsafe.
Purpose separation and waveform evidence do not authenticate a sender or
provide replay protection. The native Robust session integrates transmission
and reception, but that connection does not establish a physical-link security
guarantee. Short text FEC uses a public CRC for error detection, not sender
authentication. Long keyed codewords carry a 32-byte tag bound to the FEC,
compression mode and actual first coded-slot epoch/ordinal. This authenticates
individual words under a private key, not the whole-message endpoint. Public
AMATEUR material supplies neither confidentiality nor sender authentication;
unencrypted operation supplies no confidentiality.

A valid short prefix can also begin a long marker. Moreover, any valid
uncompressed prefix ending at a complete codeword can remain valid when all
later whole intervals are absent, including after an underfilled source area.
Per-word tags cannot detect that unobserved suffix. Preserve the two-scored-quiet
completion rule without claiming endpoint authentication or introducing a
received length into DSP geometry. Long source accumulation, output queues and
post-completion decompression remain charged to local quotas. See the
[exact protocol limits](protocol.md#completion-and-authentication-limits) and
[current validation](validation.md#native-codec-and-measurement-migration).

Keyfiles use the current `DPMKEY04` format; older versions are rejected. Audio
collected during key generation is supplementary input, not a source of
measured entropy. A delay between operating-system random collections does
not prove independence or hardware RNG use. A complete unpadded keyfile
contains the material needed to recover its keys; it is not password
protection. See [keyfile construction and limits](crypto.md#keyfile-version-4).

## Input bounds and host boundary

Decoders and parsers must validate lengths, indices, and allocation extents
before using received-derived values. Current component limits and selected
speculative-execution mitigations are described in
[receive-processing hardening](receive-processing-hardening.md); they are
defense in depth, not protection against every CPU, compiler, operating-system,
or hardware vulnerability.

No process or VM isolation is credited. Audio hardware, firmware, drivers,
operating systems, swap, crash dumps, terminal scrollback, clipboard managers,
and explicitly saved files can persist or expose information outside the
application's control. Source review and tests do not replace independent
security assessment on the intended deployment hardware. See the
[validation record](validation.md) for the actual test coverage and limits.
