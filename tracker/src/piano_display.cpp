#include "piano_display.h"
#include "common.h"
#include "corelib_gfx.h"
#include "screens/screens.h"
#include <algorithm>

static Bitmap* piano;

static Bitmap* sized(Bitmap*& bitmap, int columns, int rows) {
  if (bitmap && (bitmap->widthPixels != columns * gfxGetCharWidth() ||
                 bitmap->heightPixels != rows * gfxGetCharHeight())) {
    gfxBitmapFree(bitmap);
    bitmap = nullptr;
  }
  if (!bitmap) bitmap = gfxBitmapCreate(columns, rows);
  if (bitmap) gfxBitmapClear(bitmap);
  return bitmap;
}

// Draw a chunky 32x9 grid in code. These coordinates describe
// stepped key silhouettes, not an image asset or a stretched keyboard.
static constexpr int pianoWidth = 32, pianoHeight = 9;
static int pianoPitchAtNative(int x, int y) {
  if (x < 1 || y < 1 || x >= pianoWidth - 1 || y >= pianoHeight - 1) return -1;
  static const int blackLeft[] = {3, 8, 16, 21, 26};
  static const int blackPitch[] = {1, 3, 6, 8, 10};
  if (y <= 4) {
    for (int i = 0; i < 5; ++i)
      if (x >= blackLeft[i] && x < blackLeft[i] + 3) return blackPitch[i];
  }
  static const int whiteLeft[] = {1, 5, 10, 14, 18, 23, 28};
  static const int whiteRight[] = {4, 9, 13, 17, 22, 27, 31};
  static const int whitePitch[] = {0, 2, 4, 5, 7, 9, 11};
  for (int i = 0; i < 7; ++i)
    if (x >= whiteLeft[i] && x < whiteRight[i]) return whitePitch[i];
  return -1;
}

int monitorPianoPitchAt(int x, int y, int width, int height) {
  const int scale = std::min(width / pianoWidth, height / pianoHeight);
  if (scale < 1) return -1;
  x -= (width - pianoWidth * scale) / 2;
  y -= (height - pianoHeight * scale) / 2;
  if (x < 0 || y < 0 || x >= pianoWidth * scale || y >= pianoHeight * scale) return -1;
  return pianoPitchAtNative(x / scale, y / scale);
}

uint16_t monitorPianoNotes(void) {
  if (!chipnomadState) return 0;
  const PlaybackStatus* playing = chipnomadGetPlaybackStatus(chipnomadState);
  uint16_t notes = 0;
  for (int t = 0; t < chipnomadState->project.tracksCount; ++t) {
    const PlaybackTrackState& track = playing->tracks[t];
    if (!playing->trackEnabled[t] || track.note.pitchFinal >= NOTE_OFF) continue;
    // Chord pitches are already transposed/quantized by the engine.
    if (track.chordVoiceCount > 1) {
      for (int v = 0; v < track.chordVoiceCount && v < CHORD_MAX_VOICES; ++v)
        if (track.chordPitchFinal[v] < NOTE_OFF) notes |= 1u << (track.chordPitchFinal[v] % 12);
    } else notes |= 1u << (track.note.pitchFinal % 12);
  }
  return notes;
}

static void drawPiano() {
  // The old five-column bitmap was drawn flush against the right edge.  Use a
  // six-column backing bitmap and offset the keyboard itself by a quarter
  // character: this moves the visible keys left by about 3/4 of a character
  // while keeping their original five-character width.
  constexpr int col = 34, columns = 6;
  constexpr int row = 12, rows = 3;
  if (!sized(piano, columns, rows)) return;

  const auto cs = appSettings.colorScheme;
  const int bitmapWidth = piano->widthPixels;
  const int bitmapHeight = piano->heightPixels;
  const int charWidth = gfxGetCharWidth();
  const int keyboardLeft = charWidth / 4;
  const int keyboardWidth = 5 * charWidth;
  if (keyboardWidth <= 0 || keyboardLeft + keyboardWidth > bitmapWidth) return;

  // Keep the compact keyboard proportions from the reference image.  The
  // geometry is rasterized at the final display resolution, so every outline
  // has the same pixel thickness instead of stretching a 32x9 source grid.
  const int keyboardHeight = std::max(1, keyboardWidth * 2 / 5);
  const int top = std::max(0, (bitmapHeight - keyboardHeight) / 2 + 2);
  if (top + keyboardHeight > bitmapHeight) return;
  const int stroke = std::max(1, std::min(2, keyboardHeight / 17));
  const int whiteDividerTop = keyboardHeight * 56 / 100;
  const int blackBottom = keyboardHeight * 67 / 100;
  const int blackWidth = std::max(stroke * 2 + 1, (keyboardWidth / 7) * 55 / 100);
  const uint16_t playing = monitorPianoNotes();

  static const int whitePitch[7] = {0, 2, 4, 5, 7, 9, 11};
  static const int blackBoundary[5] = {1, 2, 4, 5, 6};
  static const int blackPitch[5] = {1, 3, 6, 8, 10};
  const int colors[5] = {
    cs.textValue, cs.textValue, cs.background, cs.textInfo, cs.textInfo
  };

  gfxSetBgColor(cs.background);
  gfxClearRect(col, row, columns, rows);

  // Draw separate palette/alpha passes to preserve the existing inactive and
  // playing-note appearance.  Only the geometry changes; pitch detection and
  // playback monitoring remain untouched.
  for (int layer = 0; layer < 5; ++layer) {
    gfxBitmapClear(piano);
    for (int y = 0; y < keyboardHeight; ++y) {
      for (int x = 0; x < keyboardWidth; ++x) {
        const bool outerFrame =
          x < stroke || x >= keyboardWidth - stroke ||
          y < stroke || y >= keyboardHeight - stroke;

        int pitch = -1;
        bool black = false;
        bool outline = outerFrame;

        // Black keys sit over the joins between the corresponding white keys.
        // Their widths and side strokes are calculated in final pixels, so
        // they remain consistent at every supported font resolution.
        for (int key = 0; key < 5; ++key) {
          const int boundary = blackBoundary[key] * keyboardWidth / 7;
          const int left = boundary - blackWidth / 2;
          const int right = left + blackWidth;
          if (x >= left && x < right && y >= stroke && y <= blackBottom) {
            black = true;
            pitch = blackPitch[key];
            outline = outerFrame || x < left + stroke || x >= right - stroke ||
              y >= blackBottom - stroke + 1;
            break;
          }
        }

        if (!black) {
          const int whiteKey = std::min(6, x * 7 / keyboardWidth);
          pitch = whitePitch[whiteKey];
          if (y >= whiteDividerTop) {
            for (int divider = 1; divider < 7; ++divider) {
              const int boundary = divider * keyboardWidth / 7;
              if (x >= boundary - stroke / 2 && x < boundary + (stroke + 1) / 2) {
                outline = true;
                break;
              }
            }
          }
        }

        if (pitch < 0) continue;
        const bool active = (playing & (1u << pitch)) != 0;
        const int targetLayer = active ? (black ? 4 : 3) : (black ? 2 : 1);
        int alpha = 255;

        if (outline) {
          if (layer != 0) continue;
        } else {
          if (layer != targetLayer) continue;
          // Retain the subtle lower white-key shade used by the original
          // display while keeping the key outlines uniformly thin.
          if (!active && !black && y >= keyboardHeight * 70 / 100) alpha = 12;
          else if (!active && !black) alpha = 24;
        }

        piano->data[(top + y) * bitmapWidth + keyboardLeft + x] = alpha;
      }
    }
    gfxSetFgColor(colors[layer]);
    gfxDrawBitmap(piano, col, row);
  }
}

void pianoDisplayDraw(void) {
  if (!chipnomadState) return;
  if (currentScreen == &screenSong || currentScreen == &screenChain ||
      currentScreen == &screenPhrase || currentScreen == &screenCompact || currentScreen == &screenTable ||
      currentScreen == &screenInstrument || currentScreen == &screenInstrumentPool ||
      currentScreen == &screenModulation || currentScreen == &screenMixer ||
      currentScreen == &screenGroove || currentScreen == &screenSettings ||
      currentScreen == &screenProject) {
    ScreenOverlayCoordinates overlay;
    drawPiano();
  }
}
