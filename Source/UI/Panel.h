#pragma once
#import <Cocoa/Cocoa.h>
#include "PanelHost.h"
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
