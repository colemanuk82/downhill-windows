// A single offline pass over an immutable clip. No desktop capture, game HUD or live input.
#pragma once
#include "Replay.h"

namespace replay {
static void sound(SnowAudio& audio, Player& play, bool mute) {
    const Body& b = play.body;
    const Sim& s = play.scene;
    // Let the wind fall away with the slow-motion shot. Keep the landing transient sharp.
    const float slow = ss(-.7f, -.12f, (play.frame - play.clip->land) / hz) *
                       (1 - ss(.27f, .96f, (play.frame - play.clip->land) / hz));
    audio.snow(s.snow.x, s.snow.y, SNOWDAY == SNOW_SLUSH);
    audio.rail(play.rail);
    const Cam cam = play.camera(16.f / 9);
    play.scape.frame(audio, *s.W, cam.p, cam.r, b.p, b.speed, play.pulse, play.turning, play.grab, true);
    if (play.pulse.finish)
        audio.cheer(1.f);
    audio.update(b.speed * (1 - .38f * slow), s.air ? 0 : std::clamp(b.lean / .92f, -1.f, 1.f), b.brake, s.air,
                 mx(0, b.height), play.pulse.landing, play.pulse.hit, play.pulse.gate, play.pulse.finish, M_RIDE, mute);
}

struct Job {
    std::atomic<bool> cancel{false};
    std::atomic<int> progress{0};
    std::string error;
    bool fail(std::string reason) {
        error = std::move(reason);
        return false;
    }
    bool write(Renderer& r, std::shared_ptr<const Clip> clip, NSString* path, bool portrait) {
        @autoreleasepool {
            if (!clip)
                return fail("No clean run to replay yet.");
            while (r.busy.load() > 0 && !cancel.load())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (cancel.load())
                return false;
            const int w = portrait ? 1080 : 1920, h = portrait ? 1920 : 1080, fps = 30;
            const int total = int(std::ceil(clip->duration() * fps)), samples = 48000 / fps;
            Player player;
            player.begin(r.W, clip);
            Movie movie;
            if (!movie.start(path, w, h, fps))
                return fail(movie.error);
            r.setTier(0);
            if (!r.resize(w, h))
                return fail("Not enough graphics memory for the replay.");
            id<MTLTexture> target = r.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead,
                                           MTLStorageModeShared);
            if (!target)
                return fail("Cannot create the offscreen replay target.");
            UIBatch clean;
            std::vector<uint8_t> pixels(size_t(w) * h * 4);
            std::vector<float> audio(samples * 2);
            SnowAudio mix;
            for (int f = 0; f < total; ++f)
                @autoreleasepool {
                    if (cancel.load())
                        return false;
                    player.seek(float(f) / fps);
                    id<MTLCommandBuffer> cb = [r.queue commandBuffer];
                    if (!cb)
                        return fail("Cannot create a replay command buffer.");
                    player.draw(r, cb, target, clean);
                    [cb commit];
                    sound(mix, player, false);
                    mix.renderOffline(audio.data(), samples);
                    for (int j = 0; j < samples; j++) {
                        float t = (f * samples + j) / 48000.f;
                        float a = ss(0, .12f, t) * ss(0, .35f, clip->duration() - t);
                        audio[j * 2] *= a;
                        audio[j * 2 + 1] *= a;
                    }
                    [cb waitUntilCompleted];
                    if (cb.status != MTLCommandBufferStatusCompleted)
                        return fail("Metal failed to draw the replay.");
                    [target getBytes:pixels.data()
                         bytesPerRow:w * 4
                          fromRegion:MTLRegionMake2D(0, 0, w, h)
                         mipmapLevel:0];
                    if (!movie.push(pixels.data(), w * 4, audio.data()))
                        return fail(movie.error);
                    progress.store((f + 1) * 100 / total);
                }
            if (cancel.load())
                return false;
            if (!movie.finish())
                return fail(movie.error);
            fprintf(stderr, "Saved %d frames at %d x %d, %.2fs, %s\n", total, w, h, double(total) / fps,
                    clip->title.c_str());
            return true;
        }
    }
};
} // namespace replay
