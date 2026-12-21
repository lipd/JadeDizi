#pragma once
#import <Cocoa/Cocoa.h>
#include "Controls.h"

namespace jade::ui {
// UI state belongs to a single editor. No locale or localized name is sent to the audio host.
inline NSArray<NSString*>* languages() {
    return @[ @"zh-Hans", @"en", @"ja", @"ko" ];
}
inline NSString* languageName(NSString* code) {
    return @{@"zh-Hans" : @"中文", @"en" : @"English", @"ja" : @"日本語", @"ko" : @"한국어"}[code];
}
inline NSString* systemLanguage(NSArray<NSString*>* preferred) {
    for (NSString* tag in preferred) {
        NSString* language = [NSLocale componentsFromLocaleIdentifier:tag][NSLocaleLanguageCode];
        if ([language isEqualToString:@"zh"])
            return @"zh-Hans";
        if ([languages() containsObject:language])
            return language;
    }
    return @"en";
}

class PanelStrings {
    NSDictionary<NSString*, NSString*>* table = nil;

    static NSDictionary* read(NSURL* root, NSString* code) {
        NSString* path = [code stringByAppendingString:@".lproj/Localizable.strings"];
        NSData* data = [NSData dataWithContentsOfURL:[root URLByAppendingPathComponent:path]];
        if (!data)
            return nil;
        id contents = [NSPropertyListSerialization propertyListWithData:data
                                                                options:NSPropertyListImmutable
                                                                 format:nullptr
                                                                  error:nil];
        return [contents isKindOfClass:NSDictionary.class] ? contents : nil;
    }
    NSArray<NSString*>* group(NSString* prefix, int count, int first = 0, const int* ids = nullptr) const {
        auto values = [NSMutableArray<NSString*> arrayWithCapacity:count];
        for (int i = 0; i < count; ++i) {
            auto key = [NSString stringWithFormat:@"%@.%d", prefix, ids ? ids[i] : first + i];
            [values addObject:(*this)(key)];
        }
        return values;
    }

  public:
    NSString* selection = nil;
    NSString* language = nil;
    NSArray<NSString*>*presets = nil, *techniques = nil, *knobs = nil, *details = nil;
    NSArray<NSString*>*hints = nil, *detailTips = nil, *profiles = nil, *bends = nil;

    NSString* operator()(NSString* key) const { return table[key] ?: key; }
    NSString* presetLabel(int index) const {
        return [NSString stringWithFormat:@"%02d  %@", index + 1, presets[index]];
    }
    void load(NSURL* resources, NSString* code, int knobCount) {
        selection = [languages() containsObject:code] ? [code copy] : @"auto";
        language =
            [selection isEqualToString:@"auto"] ? systemLanguage(NSLocale.preferredLanguages) : selection;
        // Read the plug-in's own resources, never the DAW's main localization table.
        table = read(resources, language);
        if (!table) {
            language = @"en";
            table = read(resources, language);
        }
        presets = group(@"preset", kPresetCount, 1);
        techniques = group(@"art", ArtCount, 24);
        knobs = group(@"knob", knobCount);
        hints = [group(@"artTip", ArtCount, 24) arrayByAddingObjectsFromArray:group(@"knobTip", knobCount)];
        details = group(@"detail", detailCount, 0, detailCC);
        detailTips = group(@"detailTip", detailCount, 0, detailCC);
        profiles = group(@"profile", 3);
        bends = group(@"bend", 3);
    }
};
} // namespace jade::ui
