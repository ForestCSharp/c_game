#pragma once

#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#include <sys/resource.h>


i64 app_get_memory_usage()
{
	struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) != 0)
	{
		return -1;
    }
    return usage.ru_maxrss; 
}

// FCS TODO: make per-window (move into window struct)
bool global_key_states[KEY_MAX_VALUE];
bool global_lmb_pressed = false;
bool global_lmb_pressed_with_ctrl = false;
char global_typed_chars[32];
u32 global_typed_chars_len = 0;

static void mac_push_typed_char(char c)
{
    if (global_typed_chars_len < (u32)sizeof(global_typed_chars))
    {
        global_typed_chars[global_typed_chars_len++] = c;
    }
}

KeyCode translate_macos_key_code(unsigned short key_code)
{
    switch (key_code)
    {
    case kVK_ANSI_0: return '0';
    case kVK_ANSI_1: return '1';
    case kVK_ANSI_2: return '2';
    case kVK_ANSI_3: return '3';
    case kVK_ANSI_4: return '4';
    case kVK_ANSI_5: return '5';
    case kVK_ANSI_6: return '6';
    case kVK_ANSI_7: return '7';
    case kVK_ANSI_8: return '8';
    case kVK_ANSI_9: return '9';
    case kVK_ANSI_Period: return '.';
    case kVK_ANSI_Minus: return '-';
    case kVK_ANSI_A:
        return 'A';
    case kVK_ANSI_B:
        return 'B';
    case kVK_ANSI_C:
        return 'C';
    case kVK_ANSI_D:
        return 'D';
    case kVK_ANSI_E:
        return 'E';
    case kVK_ANSI_F:
        return 'F';
    case kVK_ANSI_G:
        return 'G';
    case kVK_ANSI_H:
        return 'H';
    case kVK_ANSI_I:
        return 'I';
    case kVK_ANSI_J:
        return 'J';
    case kVK_ANSI_K:
        return 'K';
    case kVK_ANSI_L:
        return 'L';
    case kVK_ANSI_M:
        return 'M';
    case kVK_ANSI_N:
        return 'N';
    case kVK_ANSI_O:
        return 'O';
    case kVK_ANSI_P:
        return 'P';
    case kVK_ANSI_Q:
        return 'Q';
    case kVK_ANSI_R:
        return 'R';
    case kVK_ANSI_S:
        return 'S';
    case kVK_ANSI_T:
        return 'T';
    case kVK_ANSI_U:
        return 'U';
    case kVK_ANSI_V:
        return 'V';
    case kVK_ANSI_W:
        return 'W';
    case kVK_ANSI_X:
        return 'X';
    case kVK_ANSI_Y:
        return 'Y';
    case kVK_ANSI_Z:
        return 'Z';
    // FCS TODO: the rest of the kVK_ANSI_... values
    case kVK_Escape:
        return KEY_ESCAPE;
    case kVK_Space:
        return KEY_SPACE;
    case kVK_Return:
    case kVK_ANSI_KeypadEnter:
        return KEY_ENTER;
    case kVK_Delete:
        return KEY_BACKSPACE;
	case kVK_Control:
		return KEY_LEFT_CONTROL;
        // FCS TODO: the rest of the kVK_... values
    }

    return KEY_MAX_VALUE;
}

@interface WindowView : NSView
{
    NSTrackingArea* tracking_area;
	@public
    i32 cached_mouse_x;
	@public
    i32 cached_mouse_y;
}
@end

@implementation WindowView

- (instancetype)init
{
    if ((self = [super init])) // 'super' used to access methods from parent class
    {
        const NSTrackingAreaOptions options = NSTrackingMouseEnteredAndExited
                                            | NSTrackingMouseMoved
                                            | NSEventMaskLeftMouseDragged
                                            | NSEventMaskRightMouseDragged
                                            | NSEventMaskOtherMouseDragged
                                            | NSTrackingActiveInKeyWindow
                                            | NSTrackingEnabledDuringMouseDrag
                                            | NSTrackingCursorUpdate
                                            | NSTrackingInVisibleRect
                                            | NSTrackingAssumeInside;

        tracking_area = [[NSTrackingArea alloc] initWithRect:[self bounds] options:options owner:self userInfo:nil];

        [self addTrackingArea:tracking_area];
        [super updateTrackingAreas];
    }
    return self;
}

- (void)dealloc
{
    [tracking_area release];
    [super dealloc];
}

- (BOOL)canBecomeKeyView
{
    return YES;
}

- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (void)keyDown:(NSEvent*)event
{
    const unsigned short vk = [event keyCode];
    KeyCode key_code = translate_macos_key_code(vk);
    if (key_code != KEY_MAX_VALUE)
    {
        global_key_states[key_code] = true;
    }

    if (vk == kVK_Delete)
    {
        mac_push_typed_char('\b');
    }
    else if (vk == kVK_Return || vk == kVK_ANSI_KeypadEnter)
    {
        mac_push_typed_char('\n');
    }
    else
    {
        NSString* chars = [event characters];
        const NSUInteger len = [chars length];
        for (NSUInteger i = 0; i < len; ++i)
        {
            const unichar ch = [chars characterAtIndex:i];
            if (ch >= 32 && ch < 127)
            {
                mac_push_typed_char((char)ch);
            }
        }
    }
}

- (void)keyUp:(NSEvent*)event
{
    KeyCode key_code = translate_macos_key_code([event keyCode]);
    if (key_code != KEY_MAX_VALUE)
    {
        global_key_states[key_code] = false;
    }
}

- (void)flagsChanged:(NSEvent*)event
{
    const NSEventModifierFlags flags = [event modifierFlags];
    global_key_states[KEY_SHIFT] = (flags & NSEventModifierFlagShift) != 0;
    global_key_states[KEY_LEFT_CONTROL] = (flags & NSEventModifierFlagControl) != 0;
}

- (void)mouseDown:(NSEvent*)event
{
    [self mouseMoved:event];
    const bool ctrl = (([event modifierFlags] | [NSEvent modifierFlags]) & NSEventModifierFlagControl) != 0;
    global_key_states[KEY_LEFT_CONTROL] = ctrl;
    global_key_states[KEY_LEFT_MOUSE] = true;
    global_lmb_pressed = true;
    if (ctrl)
    {
        global_lmb_pressed_with_ctrl = true;
    }
}

- (void)mouseUp:(NSEvent*)event
{
    global_key_states[KEY_LEFT_MOUSE] = false;
}

- (void)rightMouseDown:(NSEvent*)event
{
    global_key_states[KEY_RIGHT_MOUSE] = true;
}

- (void)rightMouseUp:(NSEvent*)event
{
    global_key_states[KEY_RIGHT_MOUSE] = false;
}

- (void)mouseMoved:(NSEvent*)event
{
    NSPoint mouse_pos = event.locationInWindow;
    NSSize view_size = self.frame.size;
    cached_mouse_x = (i32) mouse_pos.x;
    // Note: In Cocoa, (0,0) is bottom left instead of top left like in Win32
    cached_mouse_y = view_size.height - (i32) mouse_pos.y - 1;
}

- (void)mouseDragged:(NSEvent*)event
{
    [self mouseMoved:event];
}

- (void)rightMouseDragged:(NSEvent*)event
{
    [self mouseMoved:event];
}

- (void)otherMouseDragged:(NSEvent*)event
{
    [self mouseMoved:event];
}
@end

typedef struct Window
{
    NSWindow* ns_window;
    WindowView* ns_view;
    CAMetalLayer* metal_layer;

	i32 mouse_delta_x;
	i32 mouse_delta_y;
} Window;

Window window_create(const char* name, int width, int height)
{
    @autoreleasepool
    {
        // FCS TODO: Only create app once
        NSApplication* app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];

        NSRect frame = NSMakeRect(0, 0, width, height);
        const NSUInteger window_style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        NSWindow* window = [[[NSWindow alloc] initWithContentRect:frame styleMask:window_style backing:NSBackingStoreBuffered defer:NO] autorelease];
        [window setBackgroundColor:[NSColor blueColor]];
        [window makeKeyAndOrderFront:window];

        NSString* ns_string_name = [[NSString alloc] initWithUTF8String:name];
        [window setTitle:ns_string_name];

        WindowView* view = [[[WindowView alloc] init] autorelease];
        [window setContentView:view];

        CAMetalLayer* metal_layer = [[CAMetalLayer alloc] init];
        [view setWantsLayer:YES];
        [view setLayer:metal_layer];
        // A layer-hosting view doesn't inherit the display's scale, so without this Retina renders at 1x and gets upscaled
        metal_layer.contentsScale = window.backingScaleFactor;
        metal_layer.drawableSize = [view convertSizeToBacking:view.frame.size];

        [NSApp activateIgnoringOtherApps:YES];

        NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantFuture] inMode:NSDefaultRunLoopMode dequeue:YES];
        [NSApp sendEvent:event];

        return (Window){
            .ns_window = window,
            .ns_view = view,
            .metal_layer = metal_layer,
        };
    }
}

bool window_handle_messages(Window* window)
{
    global_typed_chars_len = 0;
    global_lmb_pressed = false;
    global_lmb_pressed_with_ctrl = false;
    @autoreleasepool
    {
        NSEvent* ev;
        do
        {
            ev = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES];
            if (ev)
            {
                // handle events here
                [NSApp sendEvent:ev];
            }
        } while (ev);
    }
    return true; // FCS TODO: return false on quit event
}

void window_show_mouse_cursor(Window* window, bool in_show_mouse_cursor)
{
	if (in_show_mouse_cursor)
	{
		CGDisplayShowCursor(CGMainDisplayID());
	}
	else
	{
		CGDisplayHideCursor(CGMainDisplayID());
	}
}

void window_get_position(const Window* const window, int* out_x, int* out_y)
{
	*out_x = (int) window->ns_view.frame.origin.x;
	*out_y = (int) window->ns_view.frame.origin.y;
}

void window_get_dimensions(const Window* const window, int* out_width, int* out_height)
{
    @autoreleasepool
    {
        NSSize ns_size = [[window->ns_window contentView] frame].size;
        *out_width = ns_size.width;
        *out_height = ns_size.height;
    }
}

void window_get_framebuffer_dimensions(const Window* const window, int* out_width, int* out_height)
{
    @autoreleasepool
    {
        NSView* view = [window->ns_window contentView];
        NSSize ns_size = [view convertSizeToBacking:view.frame.size];
        *out_width = ns_size.width;
        *out_height = ns_size.height;
    }
}

void window_get_mouse_pos(const Window* const window, i32* out_mouse_x, i32* out_mouse_y)
{
    *out_mouse_x = window->ns_view->cached_mouse_x;
    *out_mouse_y = window->ns_view->cached_mouse_y;
}

void window_set_mouse_pos(const Window* const window, i32 in_mouse_x, i32 in_mouse_y)
{
	if ([window->ns_window isKeyWindow])
	{
		CGDisplayMoveCursorToPoint(CGMainDisplayID(), CGPointMake(in_mouse_x, in_mouse_y));
	}
}

void window_get_mouse_delta(const Window* const window, i32* out_mouse_delta_x, i32* out_mouse_delta_y)
{
	CGGetLastMouseDelta(out_mouse_delta_x, out_mouse_delta_y);
}

bool window_input_pressed(const Window* const window, int key_code)
{
    (void)window;
    if (key_code == KEY_LEFT_CONTROL)
    {
        return global_key_states[KEY_LEFT_CONTROL] || (([NSEvent modifierFlags] & NSEventModifierFlagControl) != 0);
    }
    return global_key_states[key_code];
}

bool window_mouse_left_pressed(const Window* const window, bool* out_with_ctrl)
{
    (void)window;
    if (out_with_ctrl) { *out_with_ctrl = global_lmb_pressed_with_ctrl; }
    return global_lmb_pressed;
}

u32 window_get_typed_chars(const Window* const window, char* out_buf, u32 max_len)
{
    (void)window;
    const u32 n = global_typed_chars_len < max_len ? global_typed_chars_len : max_len;
    if (n > 0 && out_buf)
    {
        memcpy(out_buf, global_typed_chars, n);
    }
    return n;
}

