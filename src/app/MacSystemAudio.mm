#include "Sources.h"
#include <chrono>

#import <CoreAudio/CoreAudioTypes.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreMedia/CoreMedia.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <dispatch/dispatch.h>

namespace {
constexpr auto milliseconds = std::chrono::milliseconds(100);

// Wait in short intervals so closing the app or changing the input is never
// blocked by a permission dialog or an unresolved capture request.
bool waitFor(dispatch_semaphore_t semaphore, const std::atomic<bool>& running) {
    for (int attempt = 0; attempt != 80 && running.load(); ++attempt)
        if (dispatch_semaphore_wait(semaphore, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC)) == 0)
            return running.load();
    return false;
}
}

@interface SpectraMacAudioSink : NSObject <SCStreamOutput, SCStreamDelegate> {
    spectra::Engine* engine;
    // The serial output queue owns the engine pointer until it is detached.
    std::atomic<bool> streamFailed;
    double rate;
    int channels;
}
- (instancetype)initWithEngine:(spectra::Engine*)input;
- (void)detach;
- (bool)failed;
@end

@implementation SpectraMacAudioSink
- (instancetype)initWithEngine:(spectra::Engine*)input {
    self = [super init];
    if (self) {
        engine = input;
        streamFailed = false;
        rate = 48000;
        channels = 2;
    }
    return self;
}
- (void)detach {
    engine = nullptr;
}
- (bool)failed {
    return streamFailed.load();
}
- (void)stream:(SCStream*)stream didStopWithError:(NSError*)error {
    (void)stream;
    (void)error;
    streamFailed = true;
}
- (void)stream:(SCStream*)stream didOutputSampleBuffer:(CMSampleBufferRef)sample
         ofType:(SCStreamOutputType)type {
    (void)stream;
    if (type != SCStreamOutputTypeAudio || !sample || !CMSampleBufferIsValid(sample)
        || !CMSampleBufferDataIsReady(sample))
        return;

    const auto format = CMSampleBufferGetFormatDescription(sample);
    const auto* asbd = format ? CMAudioFormatDescriptionGetStreamBasicDescription(format) : nullptr;
    const auto count = CMSampleBufferGetNumSamples(sample);
    if (!asbd || count < 1 || count > 48000 || asbd->mSampleRate < 8000 || asbd->mSampleRate > 384000
        || asbd->mChannelsPerFrame < 1 || asbd->mChannelsPerFrame > 2
        || asbd->mFormatID != kAudioFormatLinearPCM || !(asbd->mFormatFlags & kAudioFormatFlagIsFloat)
        || (asbd->mFormatFlags & kAudioFormatFlagIsBigEndian) || asbd->mBitsPerChannel != 32)
        return;

    struct TwoAudioBuffers {
        UInt32 mNumberBuffers;
        AudioBuffer mBuffers[2];
    } storage{};
    static_assert(offsetof(TwoAudioBuffers, mBuffers) == offsetof(AudioBufferList, mBuffers));
    auto* buffers = reinterpret_cast<AudioBufferList*>(&storage);
    CMBlockBufferRef block = nullptr;
    const auto result = CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
        sample, nullptr, buffers, sizeof(storage), kCFAllocatorDefault, kCFAllocatorDefault,
        kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment, &block);
    const auto frames = static_cast<int>(count);
    if (result == noErr) {
        if (engine && buffers->mNumberBuffers >= 1 && buffers->mNumberBuffers <= 2) {
            const auto& left = storage.mBuffers[0];
            const int channelCount = static_cast<int>(asbd->mChannelsPerFrame);
            const bool planar = left.mNumberChannels == 1;
            const auto* l = static_cast<const float*>(left.mData);
            if (l && left.mDataByteSize >= frames * sizeof(float) * left.mNumberChannels) {
                if (rate != asbd->mSampleRate || channels != channelCount) {
                    rate = asbd->mSampleRate;
                    channels = channelCount;
                    engine->begin(rate, channels);
                }
                if (channelCount == 1 && planar) {
                    engine->tap(l, static_cast<const float*>(nullptr), frames);
                } else if (channelCount == 2 && planar && buffers->mNumberBuffers == 2) {
                    const auto& right = storage.mBuffers[1];
                    if (right.mData && right.mNumberChannels == 1 && right.mDataByteSize >= frames * sizeof(float))
                        engine->tap(l, static_cast<const float*>(right.mData), frames);
                } else if (channelCount == 2 && left.mNumberChannels == 2) {
                    std::array<float, 256> a{}, b{};
                    for (int at = 0; at < frames;) {
                        const int n = std::min(frames - at, int(a.size()));
                        for (int i = 0; i < n; ++i) {
                            a[i] = l[2 * (i + at)];
                            b[i] = l[2 * (i + at) + 1];
                        }
                        engine->tap(a.data(), b.data(), n);
                        at += n;
                    }
                }
            }
        }
    }
    if (block)
        CFRelease(block);
}
@end

namespace spectra {
void Sources::requestMacSystemPermission() {
    if (!CGPreflightScreenCaptureAccess())
        CGRequestScreenCaptureAccess();
}

void Sources::captureSystem() {
    @autoreleasepool {
        if (!CGPreflightScreenCaptureAccess()) {
            statusText("Select System output to grant access");
            return;
        }
        statusText("Connecting system audio");
        const auto contentDone = dispatch_semaphore_create(0);
        __block SCShareableContent* content = nil;
        [SCShareableContent getShareableContentExcludingDesktopWindows:YES onScreenWindowsOnly:YES
            completionHandler:^(SCShareableContent* result, NSError* requestError) {
                (void)requestError;
                content = result;
                dispatch_semaphore_signal(contentDone);
            }];
        if (!waitFor(contentDone, running) || !content.displays.count) {
            if (running)
                statusText("System audio unavailable");
            return;
        }
        SCDisplay* display = content.displays.firstObject;
        for (SCDisplay* candidate in content.displays)
            if (candidate.displayID == CGMainDisplayID()) {
                display = candidate;
                break;
            }
        SCContentFilter* filter = [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
        SCStreamConfiguration* configuration = [[SCStreamConfiguration alloc] init];
        configuration.width = 2;
        configuration.height = 2;
        configuration.minimumFrameInterval = CMTimeMake(1, 1);
        configuration.queueDepth = 3;
        configuration.capturesAudio = YES;
        configuration.excludesCurrentProcessAudio = YES;
        configuration.sampleRate = 48000;
        configuration.channelCount = 2;
        SpectraMacAudioSink* sink = [[SpectraMacAudioSink alloc] initWithEngine:&engine];
        SCStream* stream = [[SCStream alloc] initWithFilter:filter configuration:configuration delegate:sink];
        const auto queue = dispatch_queue_create("audio.spectra.system-capture", DISPATCH_QUEUE_SERIAL);
        NSError* error = nil;
        if (![stream addStreamOutput:sink type:SCStreamOutputTypeAudio sampleHandlerQueue:queue error:&error]) {
            statusText("System audio unavailable");
            return;
        }
        const auto startDone = dispatch_semaphore_create(0);
        __block bool started = false;
        [stream startCaptureWithCompletionHandler:^(NSError* startError) {
            started = startError == nil;
            dispatch_semaphore_signal(startDone);
        }];
        if (waitFor(startDone, running) && started) {
            statusText("System output");
            while (running && ![sink failed])
                std::this_thread::sleep_for(milliseconds);
        }
        // Stop any in-flight writer before handing the engine to a new source.
        dispatch_sync(queue, ^{ [sink detach]; });
        [stream stopCaptureWithCompletionHandler:nil];
        if (running)
            statusText("System audio stopped; select to retry");
    }
}
} // namespace spectra
