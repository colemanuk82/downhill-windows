// DOWNHILL - one haptics session per active controller. No device work on the frame queue.
#pragma once
#import <CoreHaptics/CoreHaptics.h>
#import <GameController/GameController.h>
#import <QuartzCore/QuartzCore.h>
#include <atomic>

@interface ControllerHaptics : NSObject
- (instancetype)initWithDevice:(GCDeviceHaptics*)device;
- (void)impact:(float)landing collision:(BOOL)collision;
- (void)cancel;
@end

@implementation ControllerHaptics {
    dispatch_queue_t _queue;
    GCDeviceHaptics* _device;
    CHHapticEngine* _engine;
    id<CHHapticPatternPlayer> _player;
    std::atomic_bool _cancelled;
}
- (instancetype)initWithDevice:(GCDeviceHaptics*)device {
    if ((self = [super init])) {
        _device = device;
        _cancelled = false;
        _queue = dispatch_queue_create("downhill.controller.haptics", DISPATCH_QUEUE_SERIAL);
    }
    return self;
}
- (void)impact:(float)landing collision:(BOOL)collision {
    const double deadline = CACurrentMediaTime() + .12;
    dispatch_async(_queue, ^{
      if (self->_cancelled || CACurrentMediaTime() > deadline)
          return;
      if (!self->_engine) {
          self->_engine = [self->_device createEngineWithLocality:GCHapticsLocalityDefault];
          self->_engine.playsHapticsOnly = YES;
      }
      // Restart after an interruption only at the next impact. Build a fresh player for each short pulse.
      if (![self->_engine startAndReturnError:nil] || self->_cancelled || CACurrentMediaTime() > deadline)
          return;
      float strength = collision ? .82f : .16f + .46f * landing;
      double duration = collision ? .135 : .04 + .045 * landing;
      auto intensity = [[CHHapticEventParameter alloc] initWithParameterID:CHHapticEventParameterIDHapticIntensity
                                                                     value:strength];
      auto sharpness = [[CHHapticEventParameter alloc] initWithParameterID:CHHapticEventParameterIDHapticSharpness
                                                                     value:collision ? .62f : .21f];
      auto event = [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous
                                                 parameters:@[ intensity, sharpness ]
                                               relativeTime:0
                                                   duration:duration];
      auto pattern = [[CHHapticPattern alloc] initWithEvents:@[ event ] parameters:@[] error:nil];
      if (!pattern)
          return;
      [self->_player stopAtTime:CHHapticTimeImmediate error:nil];
      self->_player = [self->_engine createPlayerWithPattern:pattern error:nil];
      if (!self->_cancelled && CACurrentMediaTime() <= deadline)
          [self->_player startAtTime:CHHapticTimeImmediate error:nil];
    });
}
- (void)cancel {
    _cancelled = true;
    dispatch_async(_queue, ^{
      [self->_player stopAtTime:CHHapticTimeImmediate error:nil];
      [self->_engine stopWithCompletionHandler:nil];
      self->_player = nil;
      self->_engine = nil;
    });
}
@end
