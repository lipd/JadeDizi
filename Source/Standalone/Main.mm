#import "App.h"

int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        __attribute__((objc_precise_lifetime)) JadeApp* app = [JadeApp new];
        NSApp.delegate = app;
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp run];
        (void)app;
    }
    return 0;
}
