/* SPDX-License-Identifier: MPL-2.0 */
/* The window on macOS (VST3 and AU): an NSView showing panel.c's picture, handing it the mouse. */
#include "panel.h"
#import <Cocoa/Cocoa.h>

#if CPLUG_WANT_GUI

static void tick(CFRunLoopTimerRef timer, void *info);

@interface Subtract101View : NSView
{
@public
    Plugin *plugin;
    Panel *panel;
    CFRunLoopTimerRef timer;
    CGColorSpaceRef space;
}
@end

@implementation Subtract101View

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)isOpaque { return YES; }

- (void)viewDidMoveToSuperview
{
    if ([self superview] && !timer) {
        CFRunLoopTimerContext ctx;
        memset(&ctx, 0, sizeof ctx);
        ctx.info = self;
        timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 0.016, 0.016, 0, 0, tick, &ctx);
        CFRunLoopAddTimer(CFRunLoopGetCurrent(), timer, kCFRunLoopCommonModes);
    }
    [super viewDidMoveToSuperview];
}

- (void)stop
{
    if (timer) {
        CFRunLoopTimerInvalidate(timer);
        CFRelease(timer);
        timer = NULL;
    }
    if (panel) {
        panel_free(panel);
        panel = NULL;
    }
    if (plugin)
        plugin->gui = NULL;
    if (space) {
        CGColorSpaceRelease(space);
        space = NULL;
    }
}

- (void)removeFromSuperview
{
    /* (AU hosts never call cplug_destroyGUI: everything ends here) */
    [self stop];
    [super removeFromSuperview];
}

- (void)drawRect:(NSRect)dirty
{
    CGContextRef cg;
    CGDataProviderRef data;
    CGImageRef img;
    const size_t w = PANEL_W * PANEL_PX, h = PANEL_H * PANEL_PX;
    if (!panel)
        return;
    panel_draw(panel);
    if (!space)
        space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    cg = [[NSGraphicsContext currentContext] CGContext];
    data = CGDataProviderCreateWithData(NULL, panel_pixels(panel), w * h * 4, NULL);
    img = CGImageCreate(w, h, 8, 32, w * 4, space, (CGBitmapInfo)kCGImageAlphaNoneSkipLast | kCGBitmapByteOrderDefault,
                        data, NULL, false, kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(cg, kCGInterpolationHigh);
    CGContextDrawImage(cg, NSRectToCGRect(self.bounds), img);
    CGImageRelease(img);
    CGDataProviderRelease(data);
}

- (NSPoint)at:(NSEvent *)e
{
    NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];
    NSSize s = self.bounds.size;
    p.x = p.x * PANEL_W / (s.width > 0 ? s.width : PANEL_W);
    p.y = (s.height - p.y) * PANEL_H / (s.height > 0 ? s.height : PANEL_H);
    return p;
}

- (void)mouseDown:(NSEvent *)e { NSPoint p = [self at:e]; if (panel) panel_mouse_down(panel, p.x, p.y); [self setNeedsDisplay:YES]; }
- (void)mouseDragged:(NSEvent *)e { NSPoint p = [self at:e]; if (panel) panel_mouse_move(panel, p.x, p.y); }
- (void)mouseUp:(NSEvent *)e { if (panel) panel_mouse_up(panel); [self setNeedsDisplay:YES]; }
- (void)scrollWheel:(NSEvent *)e
{
    NSPoint p = [self at:e];
    CGFloat dy = [e scrollingDeltaY];
    if ([e isDirectionInvertedFromDevice])
        dy = -dy;
    if (panel && fabs(dy) > 0.01)
        panel_wheel(panel, p.x, p.y, (float)dy);
}

@end

static void tick(CFRunLoopTimerRef timer, void *info)
{
    Subtract101View *v = (Subtract101View *)info;
    (void)timer;
    if (v->panel && panel_tick(v->panel, 16))
        [v setNeedsDisplay:YES];
}

void *cplug_createGUI(void *userPlugin)
{
    Subtract101View *v = [[Subtract101View alloc] initWithFrame:NSMakeRect(0, 0, PANEL_W, PANEL_H)];
    if (!v)
        return NULL;
    v->plugin = (Plugin *)userPlugin;
    v->panel = panel_new(v->plugin);
    v->plugin->gui = v;
    return v;
}

void cplug_destroyGUI(void *userGUI)
{
    Subtract101View *v = (Subtract101View *)userGUI;
    if (v.superview)
        [v removeFromSuperview];
    [v stop];
    [v release];
}

void cplug_setParent(void *userGUI, void *view)
{
    Subtract101View *v = (Subtract101View *)userGUI;
    if (v.superview)
        [v removeFromSuperview];
    if (view) {
        if (!v->panel)
            v->panel = panel_new(v->plugin);
        [(NSView *)view addSubview:v];
    }
}

void cplug_setVisible(void *userGUI, bool visible) { [(Subtract101View *)userGUI setHidden:(visible ? NO : YES)]; }
void cplug_setScaleFactor(void *userGUI, float scale) { (void)userGUI; (void)scale; }
void cplug_getSize(void *userGUI, uint32_t *width, uint32_t *height)
{
    (void)userGUI;
    *width = PANEL_W;
    *height = PANEL_H;
}
void cplug_checkSize(void *userGUI, uint32_t *width, uint32_t *height)
{
    (void)userGUI;
    *width = PANEL_W;
    *height = PANEL_H;
}
bool cplug_setSize(void *userGUI, uint32_t width, uint32_t height)
{
    [(Subtract101View *)userGUI setFrameSize:NSMakeSize(width, height)];
    return true;
}

#ifdef CPLUG_BUILD_AUV2
#include <AudioToolbox/AUCocoaUIView.h>
#include <AudioToolbox/AudioUnit.h>

@interface CPLUG_AUV2_VIEW_CLASS : NSObject <AUCocoaUIBase>
- (NSView *)uiViewForAudioUnit:(AudioUnit)audioUnit withSize:(NSSize)preferredSize;
- (unsigned)interfaceVersion;
@end

@implementation CPLUG_AUV2_VIEW_CLASS
- (NSView *)uiViewForAudioUnit:(AudioUnit)unit withSize:(NSSize)size
{
    void *userPlugin = NULL;
    UInt32 n = sizeof userPlugin;
    AudioUnitGetProperty(unit, kAudioUnitProperty_UserPlugin, kAudioUnitScope_Global, 0, &userPlugin, &n);
    return userPlugin ? (NSView *)cplug_createGUI(userPlugin) : nil;
}
- (unsigned)interfaceVersion { return 0; }
@end
#endif
#endif
