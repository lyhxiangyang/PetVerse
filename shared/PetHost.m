#import <AppKit/AppKit.h>
#import "PetHost.h"
#import "PetPack.h"

static NSString *argument(NSString *name) {
    NSArray *args = NSProcessInfo.processInfo.arguments;
    NSUInteger i = [args indexOfObject:name];
    return i != NSNotFound && i + 1 < args.count ? args[i + 1] : nil;
}

static NSNumber *now(void) {
    return @((long long)(NSDate.date.timeIntervalSince1970 * 1000));
}

static id parseJSON(const char *s) {
    return [NSJSONSerialization JSONObjectWithData:[NSData dataWithBytes:s length:strlen(s)]
                                          options:0 error:NULL];
}

// The clear input view never paints. Both renderers keep their own backing surfaces.
@interface PetInput : NSView
@property(nonatomic) PetAction action;
@property(nonatomic) NSPoint startPoint, startOrigin;
@property(nonatomic) BOOL dragged, checking, controlClick;
@property(nonatomic) NSInteger selection;
@property(nonatomic, copy) NSString *directory;
@property(nonatomic, strong) NSMutableArray *windows, *actions;
@property(nonatomic, strong) NSDictionary *options, *pack;
@property(nonatomic, copy) NSString *config;
- (void)observe;
- (void)exercise;
@end

static PetInput *input;

@implementation PetInput
- (BOOL)isOpaque { return NO; }
- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)shouldDelayWindowOrderingForEvent:(NSEvent *)event { return YES; }
- (void)resetCursorRects { [self addCursorRect:self.bounds cursor:NSCursor.openHandCursor]; }

- (void)send:(NSInteger)code {
    if (code >= 0) self.selection = code;
    if (self.directory) [self.actions addObject:@[now(), @(code)]];
    self.action((int)code);
}
- (BOOL)accessibilityPerformPress { [self send:-1]; return YES; }
- (void)choose:(NSMenuItem *)item { [self send:item.tag]; }

- (NSMenu *)petMenu {
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"星月龙猫"];
    NSArray *actions = self.pack[@"actions"];
    NSInteger count = actions.count;
    for (NSInteger row = 0; row < count + 2; row++) {
        if (row >= count) [menu addItem:NSMenuItem.separatorItem];
        NSInteger code = row < count ? row : count - row - 1;
        NSString *title = code == -2 ? [@"退出 " stringByAppendingString:self.window.title] :
                          code == -1 ? @"玩一次" : actions[row][@"title"];
        NSMenuItem *item = [menu addItemWithTitle:title action:@selector(choose:)
                                    keyEquivalent:code == -2 ? @"q" : @""];
        item.tag = code;
        item.target = self;
        item.state = code == self.selection ? NSControlStateValueOn : NSControlStateValueOff;
    }
    return menu;
}
- (void)rightMouseDown:(NSEvent *)event {
    [NSMenu popUpContextMenu:[self petMenu] withEvent:event forView:self];
}
- (void)mouseDown:(NSEvent *)event {
    self.controlClick = (event.modifierFlags & NSEventModifierFlagControl) != 0;
    if (self.controlClick) { [self rightMouseDown:event]; return; }
    [NSApp preventWindowOrdering];
    self.startPoint = [self.window convertPointToScreen:event.locationInWindow];
    self.startOrigin = self.window.frame.origin;
    self.dragged = NO;
}
- (void)mouseDragged:(NSEvent *)event {
    if (self.controlClick) return;
    NSPoint pos = [self.window convertPointToScreen:event.locationInWindow];
    CGFloat dx = pos.x - self.startPoint.x, dy = pos.y - self.startPoint.y;
    if (!self.dragged && hypot(dx, dy) < 4) return;
    if (!self.dragged) [NSCursor.closedHandCursor push];
    self.dragged = YES;
    NSPoint origin = NSMakePoint(round(self.startOrigin.x + dx), round(self.startOrigin.y + dy));
    for (NSScreen *screen in NSScreen.screens) {
        if (!NSPointInRect(pos, screen.frame)) continue;
        NSRect r = screen.visibleFrame;
        origin.x = MAX(NSMinX(r), MIN(NSMaxX(r) - self.bounds.size.width, origin.x));
        origin.y = MAX(NSMinY(r), MIN(NSMaxY(r) - self.bounds.size.height, origin.y));
        [self.window setFrameOrigin:origin];
        return;
    }
}
- (void)mouseUp:(NSEvent *)event {
    if (self.controlClick) return;
    if (self.dragged) [NSCursor pop];
    else [self send:-1];
    self.dragged = NO;
}
- (NSDictionary *)state {
    NSWindow *w = self.window;
    NSRect r = w.frame;
    return @{
        @"ms":now(), @"points":@[@(r.size.width), @(r.size.height)],
        @"scale":@(w.backingScaleFactor), @"visible":@(w.visible), @"passThrough":@(w.ignoresMouseEvents),
        @"inset":@[@(NSMaxX(w.screen.visibleFrame) - NSMaxX(r)), @(NSMinY(r) - NSMinY(w.screen.visibleFrame))],
        @"onSpace":@(w.onActiveSpace), @"unoccluded":(w.occlusionState & NSWindowOcclusionStateVisible) ? @YES : @NO,
        @"onScreen":(w.screen && NSContainsRect(w.screen.visibleFrame, r)) ? @YES : @NO,
        @"alpha":@(w.alphaValue), @"opaque":@(w.opaque),
        @"borderless":(w.styleMask & NSWindowStyleMaskTitled) ? @NO : @YES, @"key":@(w.keyWindow),
        @"hidden":(NSApp.hidden || w.miniaturized) ? @YES : @NO, @"active":@(NSApp.active),
        @"thermal":@(NSProcessInfo.processInfo.thermalState),
        @"lowPower":@(NSProcessInfo.processInfo.lowPowerModeEnabled)
    };
}
- (void)observe {
    if (self.directory) [self.windows addObject:[self state]];
}
- (void)changed:(NSNotification *)note { [self observe]; }
- (void)write:(NSDictionary *)value file:(NSString *)name {
    if (!self.directory) return;
    NSData *data = [NSJSONSerialization dataWithJSONObject:value options:0 error:NULL];
    NSString *path = [self.directory stringByAppendingPathComponent:name];
    if (![data writeToFile:path atomically:YES]) NSLog(@"Cannot write %@", name);
}

// Exercise AppKit responders locally without posting global mouse or keyboard events.
- (void)exercise {
    NSPoint anchor = NSMakePoint(NSMidX(self.bounds), NSMidY(self.bounds));
    NSEvent *(^event)(NSEventType, NSPoint) = ^NSEvent *(NSEventType kind, NSPoint at) {
        return [NSEvent mouseEventWithType:kind location:at modifierFlags:0
                                 timestamp:NSProcessInfo.processInfo.systemUptime
                              windowNumber:self.window.windowNumber context:nil
                               eventNumber:1 clickCount:1 pressure:1];
    };
    if ([self.window.contentView hitTest:anchor] != self) {
        PetError("The input surface is below the renderer"); return;
    }
    [self mouseDown:event(NSEventTypeLeftMouseDown, anchor)];
    [self mouseUp:event(NSEventTypeLeftMouseUp, anchor)];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2300 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        NSPoint before = self.window.frame.origin;
        [self mouseDown:event(NSEventTypeLeftMouseDown, anchor)];
        [self mouseDragged:event(NSEventTypeLeftMouseDragged, NSMakePoint(anchor.x - 24, anchor.y + 14))];
        [self mouseUp:event(NSEventTypeLeftMouseUp, anchor)];
        NSPoint after = self.window.frame.origin;
        [self.actions addObject:@[now(), @"drag", @(after.x - before.x), @(after.y - before.y)]];
        [self.window setFrameOrigin:before];
        [[self petMenu] performActionForItemAtIndex:PetResolve(self.pack, @"still")];
    });
    NSArray *requests = @[@"active", @"xingyue/test-spark", @"foreign/test-spark", @"no-such-action"];
    NSArray *delays = @[@3100, @4250, @5650, @6550];
    for (NSUInteger i = 0; i < requests.count; i++) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, [delays[i] longLongValue] * NSEC_PER_MSEC),
                       dispatch_get_main_queue(), ^{
            NSString *key = requests[i];
            NSInteger index = PetResolve(self.pack, key);
            [self.actions addObject:@[now(), @"resolve", key, self.pack[@"actions"][index][@"key"]]];
            [[self petMenu] performActionForItemAtIndex:index];
        });
    }
}
@end

int PetInstall(void *handle, PetAction action) {
    NSWindow *window = (__bridge NSWindow *)handle;
    NSCAssert(NSThread.isMainThread, @"Window setup requires the AppKit main thread");
    window.opaque = NO;
    window.backgroundColor = NSColor.clearColor;
    window.hasShadow = NO;
    window.level = NSFloatingWindowLevel;
    window.hidesOnDeactivate = NO;
    window.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                                NSWindowCollectionBehaviorFullScreenAuxiliary |
                                NSWindowCollectionBehaviorIgnoresCycle;
    input = [[PetInput alloc] initWithFrame:window.contentView.bounds];
    input.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    input.action = action;
    input.directory = argument(@"--pet-log");
    input.checking = input.directory && [NSProcessInfo.processInfo.arguments containsObject:@"--pet-check"];
    input.windows = [NSMutableArray array];
    input.actions = [NSMutableArray array];
    NSURL *manifest = [NSBundle.mainBundle.resourceURL URLByAppendingPathComponent:@"frames/manifest.json"];
    NSURL *extra = input.checking ? [NSURL fileURLWithPath:[input.directory stringByAppendingPathComponent:@"fixture.json"]] : nil;
    input.pack = PetReadPack(manifest, extra);
    if (!input.pack) { PetError("Invalid local action pack"); return 0; }
    CGFloat edge = [input.pack[@"points"] doubleValue];
    [window setContentSize:NSMakeSize(edge, edge)];
    input.frame = window.contentView.bounds;
    // The user may keep working under the benchmark. Normal launches stay interactive.
    window.ignoresMouseEvents = input.directory && !input.checking;
    NSRect screen = NSScreen.screens.firstObject.visibleFrame;
    BOOL beside = !input.directory && [NSProcessInfo.processInfo.arguments containsObject:@"--pet-beside"];
    CGFloat right = 32 + (beside ? edge + 12 : 0);
    [window setFrameOrigin:NSMakePoint(NSMaxX(screen) - window.frame.size.width - right, NSMinY(screen) + 24)];
    NSString *mode = argument(@"--pet-scene");
    if (!mode) mode = NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion ? @"still" : @"idle";
    input.selection = PetResolve(input.pack, mode);
    input.options = @{@"scene":input.pack[@"actions"][input.selection][@"key"], @"pack":input.pack,
                      @"record":input.directory ? @YES : @NO, @"check":@(input.checking)};
    input.config = [[NSString alloc] initWithData:[NSJSONSerialization dataWithJSONObject:input.options
                                                            options:0 error:NULL] encoding:NSUTF8StringEncoding];
    [input setAccessibilityElement:YES];
    [input setAccessibilityRole:NSAccessibilityButtonRole];
    [input setAccessibilityLabel:@"星月龙猫"];
    [input setAccessibilityHelp:@"点击追星，拖动换位置，右键切换状态或退出。"];
    [window.contentView addSubview:input positioned:NSWindowAbove relativeTo:nil];

    if (input.directory) {
        for (NSString *note in @[NSWindowDidChangeOcclusionStateNotification, NSWindowDidChangeScreenNotification,
                                 NSWindowDidChangeBackingPropertiesNotification, NSWindowDidMoveNotification,
                                 NSWindowDidBecomeKeyNotification, NSWindowDidResignKeyNotification,
                                 NSWindowDidMiniaturizeNotification, NSWindowDidDeminiaturizeNotification]) {
            [NSNotificationCenter.defaultCenter addObserver:input selector:@selector(changed:) name:note object:window];
        }
        for (NSString *note in @[NSApplicationDidHideNotification, NSApplicationDidUnhideNotification,
                                 NSApplicationDidBecomeActiveNotification, NSApplicationDidResignActiveNotification,
                                 NSProcessInfoThermalStateDidChangeNotification, NSProcessInfoPowerStateDidChangeNotification]) {
            [NSNotificationCenter.defaultCenter addObserver:input selector:@selector(changed:) name:note object:nil];
        }
    }
    [window orderFrontRegardless];
    return 1;
}

const char *PetOptions(void) { return input.config.UTF8String; }

void PetReady(const char *json) {
    if (!input.directory) return;
    [input observe];
    [input write:@{@"pid":@(getpid()), @"options":input.options, @"window":[input state],
                   @"renderer":parseJSON(json)} file:@"ready.json"];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        [input observe];
    });
    if (input.checking) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 3250 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
            [input exercise];
        });
    }
    double duration = argument(@"--pet-seconds").doubleValue;
    if (duration > 0) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(duration * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            input.action(-3);
        });
    }
}

void PetProof(int tile, const char *s) {
    NSInteger n = [input.pack[@"columns"] integerValue];
    if (!input.checking || tile < 0 || tile >= n * n) return;
    NSData *png = [[NSData alloc] initWithBase64EncodedString:@(s) options:0];
    NSString *leaf = [NSString stringWithFormat:@"tile-%02d.png", tile];
    [png writeToFile:[input.directory stringByAppendingPathComponent:leaf] atomically:YES];
}

void PetFinish(const char *json) {
    [input observe];
    [input write:@{@"pid":@(getpid()), @"windows":input.windows, @"actions":input.actions,
                   @"timeline":parseJSON(json)} file:@"end.json"];
    dispatch_async(dispatch_get_main_queue(), ^{
        NSMenu *menu = [input petMenu];
        [menu performActionForItemAtIndex:menu.numberOfItems - 1];
    });
}

void PetError(const char *message) {
    NSLog(@"PetVerse: %s", message);
    [input write:@{@"error":@(message)} file:@"error.json"];
    dispatch_async(dispatch_get_main_queue(), ^{ input.action(-2); });
}
