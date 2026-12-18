#pragma once
#import <Cocoa/Cocoa.h>
// Send AppKit events only to the host's own embedded editor, without moving
// the desktop cursor or posting global input.
inline void pointer(NSView* view,NSEventType type,double x,double y) {
    NSPoint p=NSMakePoint(x,view.isFlipped?y:view.bounds.size.height-y);
    NSEvent* event=[NSEvent mouseEventWithType:type location:[view convertPoint:p toView:nil]
        modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime
        windowNumber:view.window.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1];
    switch(type) {
        case NSEventTypeLeftMouseDown: [view mouseDown:event]; break;
        case NSEventTypeLeftMouseDragged: [view mouseDragged:event]; break;
        case NSEventTypeLeftMouseUp: [view mouseUp:event]; break;
        default: [view mouseMoved:event];
    }
}
inline void clickEditor(NSView* view,double x,double y) {
    pointer(view,NSEventTypeLeftMouseDown,x,y);
    pointer(view,NSEventTypeLeftMouseUp,x,y);
}
