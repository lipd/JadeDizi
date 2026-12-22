#pragma once
#import "Transport.h"
#import "PhraseView.h"
#include "Live.h"

namespace jade::studio {
struct Tone {
    const char* key;
    int preset;
};

inline constexpr Tone kTones[] = {{"tone.qudi", 6}, {"tone.bangdi", 7}};
struct Piece {
    Sequence seq;
    bool unsaved = false;
    Sound patch = {};
    std::shared_ptr<const MidiMap> map = {};
};
} // namespace jade::studio

@interface JadeApp : NSObject <NSApplicationDelegate, NSWindowDelegate, NSMenuDelegate> {
    std::shared_ptr<jade::Live> _live;
    NSWindow* _window;
    NSMenu* _outputs;
    AudioDeviceID _device;
    JadeDiziPanel* _panel;
    JadeActionButton *_play, *_rec, *_export, *_open;
    NSPopUpButton *_songs, *_source, *_section;
    JadePhraseView* _strip;
    std::vector<double> _cues;
    double _base;
    float _priorRoom;
    NSTextField* _position;
    NSTimer* _timer;
    std::deque<jade::studio::Piece> _items;
    jade::Sequence _take;
    jade::Settings _takeSound;
    NSInteger _index;
    BOOL _recording, _finishing, _saving, _ready, _exitApproved;
    int _serial;
}
- (void)buildWindow;
- (void)updateUI;
- (void)selectSong:(id)sender;
- (void)toggle:(id)sender;
- (NSPopUpButton*)venueChooser;
- (NSString*)importMidi:(NSURL*)url channel:(int)channel;
- (NSString*)tr:(NSString*)key;
- (OSStatus)openAudio;
@end
