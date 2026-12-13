# Optical QR transfers

`encode_qr` produces QR Code Model 2 with Level L error correction. It emits
UTF-8 ECI assignment 26 followed by one byte-mode segment, preserves embedded
zero bytes, chooses the smallest fitting version, and evaluates all eight
standard masks. Error correction is kept at Level L rather than automatically
raised for short messages.

Input is limited to 500 Unicode scalar values, or at most 2000 UTF-8 bytes.
Combining characters count separately. Invalid UTF-8, surrogate code points,
overlong encodings, and values beyond U+10FFFF are rejected. Versions 1 through
40 are available, so 500 four-byte characters fit as well as 500 ASCII
characters. Longer text should use the modem transfer path.

`QrCode::dark(x,y)` exposes the matrix for native GUI rendering. Out-of-range
coordinates are white. SVG and plain PBM (`P1`) exporters include a four-module
white quiet zone on every edge. Export scale is 1 through 32 pixels per module,
default 4. SVG consists exclusively of locally generated rectangles/path
geometry and never interpolates the input text into markup. PBM needs no image
library to produce or display in a compatible GUI toolkit.

The GUI dropdown above the QR preview controls its brightness and selects Dark
red on every startup (Dark gray in monochrome). Dim red and Dark red reduce the
background and four-module quiet zone to dark red; monochrome output uses gray
instead. Off hides the preview on black while keeping the message. The selection
remains in effect when the message changes. Choose Normal for the original
black-on-white rendering when scanning. This presentation setting does not change
the module matrix or the black-and-white SVG/PBM exports.

On the Robust Console the preview spans the editor and transmit rows: 115 logical
pixels square at the default window size, and at least 87 at the minimum size.
It retains whole-pixel modules and the complete four-module quiet zone.
Click the QR preview to fill the app window with a larger, sharply rendered code.
The window keeps its size and title bar, and the code follows window resizing.
Click it again or press Escape to restore the original preview and controls.
The expanded view keeps the selected brightness and follows message changes.

The Matrix Console shows the active outgoing text beside the operating
presets, with brightness above the presets. Developer mode uses the QR
area for the Link command editor. [Matrix Console](matrix-modem.md)

The optical representation is plaintext: it does not automatically add modem
encryption, authentication, or content trust. It transports the exact supplied
UTF-8 bytes through a standard QR reader. Users decide how to handle the
decoded text.

## Vendored implementation

The encoder is Project Nayuki's MIT-licensed C++ QR generator, release **v1.8.0**.
The tag resolves to upstream commit
[`720f62bddb7226106071d4728c292cb1df519ceb`](https://github.com/nayuki/QR-Code-generator/commit/720f62bddb7226106071d4728c292cb1df519ceb).
Its source and header are kept unchanged in `third_party/qrcodegen`, with the
license alongside them. It uses only the C++ standard library and adds no
runtime dependency. The wrapper implements input validation and output
rendering; it does not implement another QR Reed-Solomon variant.

Both files were verified byte-for-byte against that commit. Immutable upstream
sources and SHA-256 checksums:

| Source | SHA256 |
| --- | --- |
| [qrcodegen.hpp](https://github.com/nayuki/QR-Code-generator/blob/720f62bddb7226106071d4728c292cb1df519ceb/cpp/qrcodegen.hpp) | `b779c3b156cf7a57ce789d6fee4fc991ccc2913774d26c909d22bb8f26b2a793` |
| [qrcodegen.cpp](https://github.com/nayuki/QR-Code-generator/blob/720f62bddb7226106071d4728c292cb1df519ceb/cpp/qrcodegen.cpp) | `1f3b3fcdac6954c32cf583ccd02ec9b5901f756a38c461acedc70be4a77d3757` |

Tests exercise UTF-8 and capacity boundaries, embedded zeros, finder/quiet-zone
geometry, SVG safety, PBM pixel parity, and a frozen module matrix computed by
the release's separate Python implementation. Independent ZXing-C++ decoding
of exported PBMs is also used during implementation validation, without adding
that decoder to the project's build dependencies.

[Upstream library documentation](https://www.nayuki.io/page/qr-code-generator-library)
describes the implementation's standard encoding and licensing.
