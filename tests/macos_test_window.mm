#import <AppKit/AppKit.h>

// ScreenCaptureKit can stop delivering frames on a static desktop. Give the
// integration tests real changes to capture, including after pause/resume.
int main() {
  @autoreleasepool {
    NSApplication *app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
    NSWindow *window = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(100, 100, 64, 64)
                  styleMask:NSWindowStyleMaskBorderless
                    backing:NSBackingStoreBuffered
                      defer:NO];
    window.level = NSFloatingWindowLevel;
    [window orderFrontRegardless];
    __block bool light = false;
    [NSTimer scheduledTimerWithTimeInterval:0.1
        repeats:YES
        block:^(NSTimer *) {
          light = !light;
          window.backgroundColor = light ? NSColor.whiteColor : NSColor.blackColor;
          [window display];
        }];
    [app run];
  }
  return 0;
}
