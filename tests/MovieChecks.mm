// Exercise the real H.264 and stereo writer in the suite’s isolated temporary directory.
#include "SnowAudio.h"
#include "Movie.h"
#include <vector>
#include <cstdio>
#include <cassert>
int main(int argc, char** argv) {
    @autoreleasepool {
        if (argc != 2)
            return 2;
        NSString* dir = [NSString stringWithUTF8String:argv[1]];
        NSString* path = [dir stringByAppendingPathComponent:@"export.mp4"];
        const int w = 320, h = 180, n = 35;
        const int fps = 30, samples = 48000 / fps;
        Movie m;
        size_t stride = 4 * w + 32;
        std::vector<unsigned char> pixels(stride * h);
        std::vector<float> pcm(samples * 2);
        SnowAudio sound;
        assert(!m.start(path, w | 1, h, fps));
        assert(!m.start(path, w, h, 29));
        assert(!m.finish());
        assert(!m.push(nullptr, 0, nullptr));
        if (!m.start(path, w, h, fps)) {
            fprintf(stderr, "start failed: %s\n", m.error.c_str());
            return 1;
        }
        for (int i = 0; i < n; i++) {
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) {
                    auto* p = pixels.data() + y * stride + x * 4;
                    p[0] = 40 + (y * 90 / h);
                    p[1] = 100 + (x * 130 / w);
                    p[2] = 120 + ((i * 30 + x) / 6) % 96;
                    p[3] = 255;
                }
            }
            sound.update(22, .35, .10, (i > 15 && i <= 28), (i > 15 && i <= 28) ? 1 : 0, i == 29 ? .9 : 0, false, false,
                         false, 1, false);
            sound.renderOffline(pcm.data(), samples);
            if (!m.push(pixels.data(), stride, pcm.data())) {
                fprintf(stderr, "push failed at %d: %s\n", i, m.error.c_str());
                return 1;
            }
        }
        if (!m.finish()) {
            fprintf(stderr, "finish failed: %s\n", m.error.c_str());
            return 1;
        }
        assert(!m.start(path, w, h, fps));
        NSString* failed = [path stringByAppendingString:@"-cancel.mp4"];
        assert(m.start(failed, w, h, fps));
        assert(m.push(pixels.data(), stride, pcm.data()));
        m.cancel();
        assert(![NSFileManager.defaultManager fileExistsAtPath:failed]);
        assert(m.start(failed, w, h, fps));
        assert(!m.push(pixels.data(), stride - 64, pcm.data()));
        assert(![NSFileManager.defaultManager fileExistsAtPath:failed]);
        assert(m.start(failed, w, h, fps));
        assert(m.push(pixels.data(), stride, pcm.data()));
        assert(m.push(pixels.data(), stride, pcm.data()));
        assert([@"sentinel" writeToFile:failed atomically:YES encoding:NSUTF8StringEncoding error:nil]);
        assert(!m.finish());
        assert([[NSString stringWithContentsOfFile:failed encoding:NSUTF8StringEncoding
                                             error:nil] isEqualToString:@"sentinel"]);
        puts("movie writer, cancellation, validation, no-clobber passed");
    }
    return 0;
}
