// DOWNHILL - offline H.264/AAC export. Keep all calls on one background worker.
#pragma once
#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>

class Movie {
  public:
    std::string error;
    Movie() = default;
    Movie(const Movie&) = delete;
    Movie& operator=(const Movie&) = delete;
    ~Movie() { cancel(); }

    bool start(NSString* path, int width, int height, int fps = 30) {
        cancel();
        error.clear();
        if (!path.length || width < 16 || height < 16 || width > 4096 || height > 4096 || ((width | height) & 1) ||
            fps <= 0 || fps > 120 || sampleRate % fps)
            return fail("Invalid movie path, size or frame rate");
        destination = [NSURL fileURLWithPath:path];
        if ([NSFileManager.defaultManager fileExistsAtPath:destination.path])
            return fail("A file with this name already exists");
        // Stage beside the final file so promotion is atomic even on another volume.
        NSString* name = [NSString stringWithFormat:@".downhill-%@.mp4", NSUUID.UUID.UUIDString];
        pending = [destination.URLByDeletingLastPathComponent URLByAppendingPathComponent:name];
        w = width;
        h = height;
        rate = fps;
        frame = 0;
        NSError* err = nil;
        writer = [[AVAssetWriter alloc] initWithURL:pending fileType:AVFileTypeMPEG4 error:&err];
        if (!writer)
            return fail("Cannot open the replay file", err);
        writer.shouldOptimizeForNetworkUse = YES;
        int bitRate = std::clamp(int(double(w) * h * rate * .40), 1000000, 80000000);
        NSDictionary* picture = @{
            AVVideoCodecKey : AVVideoCodecTypeH264,
            AVVideoWidthKey : @(w),
            AVVideoHeightKey : @(h),
            AVVideoCompressionPropertiesKey : @{
                AVVideoProfileLevelKey : AVVideoProfileLevelH264HighAutoLevel,
                AVVideoAverageBitRateKey : @(bitRate),
                AVVideoExpectedSourceFrameRateKey : @(rate),
                AVVideoMaxKeyFrameIntervalKey : @(rate),
                AVVideoAllowFrameReorderingKey : @NO
            },
            AVVideoColorPropertiesKey : @{
                AVVideoColorPrimariesKey : AVVideoColorPrimaries_ITU_R_709_2,
                AVVideoTransferFunctionKey : AVVideoTransferFunction_ITU_R_709_2,
                AVVideoYCbCrMatrixKey : AVVideoYCbCrMatrix_ITU_R_709_2
            }
        };
        NSDictionary* sound = @{
            AVFormatIDKey : @(kAudioFormatMPEG4AAC),
            AVSampleRateKey : @(sampleRate),
            AVNumberOfChannelsKey : @2,
            AVEncoderBitRateKey : @192000
        };
        if (![writer canApplyOutputSettings:picture forMediaType:AVMediaTypeVideo] ||
            ![writer canApplyOutputSettings:sound forMediaType:AVMediaTypeAudio])
            return fail("H.264 or AAC encoding unavailable");
        AudioStreamBasicDescription pcm = {};
        pcm.mFormatID = kAudioFormatLinearPCM;
        pcm.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
        pcm.mSampleRate = sampleRate;
        pcm.mFramesPerPacket = 1;
        pcm.mChannelsPerFrame = 2;
        pcm.mBitsPerChannel = 32;
        pcm.mBytesPerPacket = pcm.mBytesPerFrame = 2 * sizeof(float);
        if (CMAudioFormatDescriptionCreate(nullptr, &pcm, 0, nullptr, 0, nullptr, nullptr, &format))
            return fail("Cannot configure replay audio");
        video = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:picture];
        audio = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio
                                                   outputSettings:sound
                                                 sourceFormatHint:format];
        // Both tracks arrive in lockstep from the same producer. Independent pull scheduling can
        // stall one track waiting for future samples from the other. We still wait for each input
        // before appending and give every frame its fixed presentation timestamp.
        video.expectsMediaDataInRealTime = YES;
        audio.expectsMediaDataInRealTime = YES;
        if (![writer canAddInput:video])
            return fail("Cannot create the replay video track");
        [writer addInput:video];
        if (![writer canAddInput:audio])
            return fail("Cannot create the replay audio track");
        [writer addInput:audio];
        pixels = [AVAssetWriterInputPixelBufferAdaptor
            assetWriterInputPixelBufferAdaptorWithAssetWriterInput:video
                                       sourcePixelBufferAttributes:@{
                                           (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
                                           (id)kCVPixelBufferWidthKey : @(w),
                                           (id)kCVPixelBufferHeightKey : @(h),
                                           (id)kCVPixelBufferIOSurfacePropertiesKey : @{}
                                       }];
        if (![writer startWriting])
            return fail("Cannot start the replay encoder");
        [writer startSessionAtSourceTime:kCMTimeZero];
        return pixels.pixelBufferPool || fail("Cannot allocate the replay pixel pool");
    }

    // Both tracks use the same integer frame clock. Provide 48000 / fps stereo sample pairs per frame.
    // The encoder owns copies of both inputs when push returns.
    bool push(const void* bgra, size_t bytesPerRow, const float* interleavedStereo) {
        @autoreleasepool {
            if (!writer || !bgra || bytesPerRow < size_t(w) * 4 || !interleavedStereo)
                return fail("Missing replay video or audio");
            if (!ready(video))
                return false;
            CVPixelBufferRef pixel = nullptr;
            if (CVPixelBufferPoolCreatePixelBuffer(nullptr, pixels.pixelBufferPool, &pixel))
                return fail("Cannot allocate a replay frame");
            bool ok = CVPixelBufferLockBaseAddress(pixel, 0) == kCVReturnSuccess;
            if (ok) {
                auto* dst = static_cast<unsigned char*>(CVPixelBufferGetBaseAddress(pixel));
                size_t stride = CVPixelBufferGetBytesPerRow(pixel);
                for (int y = 0; y < h; ++y)
                    memcpy(dst + y * stride, static_cast<const unsigned char*>(bgra) + y * bytesPerRow, size_t(w) * 4);
                CVPixelBufferUnlockBaseAddress(pixel, 0);
                ok = [pixels appendPixelBuffer:pixel withPresentationTime:CMTimeMake(frame, rate)];
            }
            CVPixelBufferRelease(pixel);
            if (!ok)
                return fail("Cannot encode a replay frame");

            if (!ready(audio))
                return false;
            int count = sampleRate / rate;
            size_t bytes = count * 2 * sizeof(float);
            CMBlockBufferRef block = nullptr;
            CMSampleBufferRef sample = nullptr;
            ok = !CMBlockBufferCreateWithMemoryBlock(nullptr, nullptr, bytes, kCFAllocatorDefault, nullptr, 0, bytes, 0,
                                                     &block) &&
                 !CMBlockBufferReplaceDataBytes(interleavedStereo, block, 0, bytes) &&
                 !CMAudioSampleBufferCreateReadyWithPacketDescriptions(
                     nullptr, block, format, count, CMTimeMake(frame * count, sampleRate), nullptr, &sample) &&
                 [audio appendSampleBuffer:sample];
            if (sample)
                CFRelease(sample);
            if (block)
                CFRelease(block);
            if (!ok)
                return fail("Cannot encode replay audio");
            ++frame;
            return true;
        }
    }

    bool finish() {
        if (!writer || !frame || writer.status != AVAssetWriterStatusWriting)
            return fail("No replay to save");
        [video markAsFinished];
        [audio markAsFinished];
        [writer endSessionAtSourceTime:CMTimeMake(frame, rate)];
        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        [writer finishWritingWithCompletionHandler:^{
          dispatch_semaphore_signal(done);
        }];
        if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC)))
            return fail("Replay encoder timed out");
        if (writer.status != AVAssetWriterStatusCompleted)
            return fail("Cannot finish writing the replay");
        if (renamex_np(pending.fileSystemRepresentation, destination.fileSystemRepresentation, RENAME_EXCL))
            return fail(strerror(errno));
        pending = nil;
        cancel();
        return true;
    }

    void cancel() {
        if (writer.status == AVAssetWriterStatusWriting)
            [writer cancelWriting];
        pixels = nil;
        audio = video = nil;
        writer = nil;
        if (format)
            CFRelease(format);
        format = nullptr;
        if (pending)
            unlink(pending.fileSystemRepresentation);
        destination = pending = nil;
    }

  private:
    static constexpr int sampleRate = 48000;
    int w = 0, h = 0, rate = 0;
    int64_t frame = 0;
    NSURL *destination = nil, *pending = nil;
    AVAssetWriter* writer = nil;
    AVAssetWriterInput *video = nil, *audio = nil;
    AVAssetWriterInputPixelBufferAdaptor* pixels = nil;
    CMAudioFormatDescriptionRef format = nullptr;

    bool ready(AVAssetWriterInput* input) {
        auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (writer.status == AVAssetWriterStatusWriting) {
            if (input.readyForMoreMediaData)
                return true;
            if (std::chrono::steady_clock::now() >= end)
                return fail("Replay encoder stalled");
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return fail("Replay encoder stopped");
    }

    bool fail(const char* what, NSError* err = nil) {
        error = what;
        NSString* why = (err ?: writer.error).localizedDescription;
        if (why.length)
            error += std::string(" — ") + why.UTF8String;
        cancel();
        return false;
    }
};
