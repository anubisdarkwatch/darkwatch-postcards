// Replay the Tab5 decoder on mono, signed 16-bit little-endian 16 kHz PCM.
#include "../Tab5Postcards/ColorReceiver.h"
#include <cstdio>

int main() {
    static uint8_t rgb[640 * 496 * 3];
    ColorReceiver receiver(rgb);
    int16_t sample;
    while (fread(&sample, sizeof(sample), 1, stdin) == 1) {
        auto event = receiver.push(sample);
        if (event == ColorReceiver::Lost) return 2;
        if (event == ColorReceiver::Complete) {
            size_t size = 3 * receiver.width() * receiver.height();
            return fwrite(rgb, 1, size, stdout) == size ? 0 : 1;
        }
    }
    return 1;
}
