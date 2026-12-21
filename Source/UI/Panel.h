#pragma once
#import <Cocoa/Cocoa.h>
#include "Controls.h"
inline constexpr CGFloat kJadeWidth = 948, kJadeHeight = 609;
struct JadePanelHost {
    virtual ~JadePanelHost() = default;
    virtual float get(int index) = 0;
    virtual float controller(int index) = 0;
    virtual void set(int index, float value) = 0;
    virtual void gesture(int index, bool begin) = 0;
    virtual void midi(int status, int data1, int data2) = 0;
    virtual int note() = 0;
    virtual int art() = 0;
    virtual float meter() = 0;
    virtual float finger() = 0;
    virtual float flow() = 0;
    virtual jade::Playing performance() = 0;
    virtual jade::PlayingDetail detail() = 0;
};
@interface JadeDiziPanel : NSView
@property(nonatomic, copy) void (^exampleHandler)(int);
@property(nonatomic, readonly) NSString* soundName;
// "auto" follows the preferred system languages. This is not a host parameter.
@property(nonatomic, copy) NSString* languageCode;
@property(nonatomic, copy) void (^languageHandler)(NSString*);
- (NSString*)localized:(NSString*)key;
- (NSMenu*)languageMenu;
- (instancetype)initWithHost:(JadePanelHost*)host;
// The host owns the saved settings. Copy them for per-knob resets and the program menu.
// Pass a factory index for a built-in tone, or -1 for a user file.
- (void)filePatch:(const float*)values preset:(int)index;
- (NSMenu*)soundMenuKeepingPipe:(BOOL)keep;
- (void)releaseKeys;
@end
