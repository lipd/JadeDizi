#pragma once
#import <Cocoa/Cocoa.h>

enum class ButtonIcon { Play, Stop, Record, Import, Export };
@interface JadeActionButton : NSButton
@property(nonatomic) ButtonIcon icon;
@end
@interface JadePopUp : NSPopUpButton
@end
@interface JadeBackdrop : NSView
@end

namespace jade::studio {
constexpr CGFloat kTransportHeight = 64, kTimelineHeight = 100;
JadeActionButton* button(NSView* owner, CGFloat x, CGFloat width, ButtonIcon icon, id o, SEL action);
} // namespace jade::studio
