#pragma once
#import <Cocoa/Cocoa.h>
#include "Sequence.h"

// Compact overview of the actual MIDI performance. The horizontal scale
// follows elapsed seconds, including the tempo changes and the room tail.
@interface JadePhraseView : NSView
@property(nonatomic, copy) void (^seek)(double);
@property(nonatomic) BOOL available;
- (void)setTrack:(const jade::Sequence&)track cues:(const std::vector<double>&)cues;
- (void)follow:(double)seconds;
@end
