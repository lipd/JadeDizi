#pragma once
#import <Cocoa/Cocoa.h>
#import "Localization.h"

// Use the editor instance supplied by the bundle. Never link a second copy of the view into its host.
@protocol JadeLanguageChecks
@property(nonatomic, copy) NSString* languageCode;
- (NSMenu*)languageMenu;
- (NSString*)localized:(NSString*)key;
@end

inline bool checkLanguage(NSView* view, NSString* code) {
    using namespace jade::ui;
    id<JadeLanguageChecks> panel = (id<JadeLanguageChecks>)view;
    NSDictionary* expected = @{@"zh-Hans" : @"音色", @"en" : @"Sound", @"ja" : @"音色", @"ko" : @"음색"};
    auto menu = [panel languageMenu];
    NSInteger i = [menu indexOfItemWithRepresentedObject:code];
    if (i < 0 || [menu itemAtIndex:i].target != view)
        return false;
    [menu performActionForItemAtIndex:i];
    if (![panel.languageCode isEqual:code])
        return false;
    NSString* resolved = [code isEqual:@"auto"] ? systemLanguage(NSLocale.preferredLanguages) : code;
    if (![[panel localized:@"sound"] isEqual:expected[resolved]])
        return false;
    for (NSMenuItem* item in [panel languageMenu].itemArray)
        if (!item.isSeparatorItem &&
            (item.state == NSControlStateValueOn) != [code isEqual:item.representedObject])
            return false;
    return true;
}
inline bool snapshot(NSView* view, NSString* path) {
    auto bitmap = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
    if (!bitmap)
        return false;
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:bitmap];
    NSData* png = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return png.length > 10000 && [png writeToFile:path atomically:YES];
}
