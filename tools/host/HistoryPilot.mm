#include "PointerMac.h"
#include "engine/Display.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <cstdlib>

namespace cumulus {
// Diagnostic bundle only. Consume numbered actions on the message thread.
// AppKit delivers them to the embedded view, never to another window.
void historyPilot(void* platform,const Display& d,const char* hint,const char* status) {
    auto path=std::getenv("CUMULUS_HISTORY_PILOT");
    if(!path || !platform) return;
    NSView* view=(__bridge NSView*)platform;
    NSString* root=[NSString stringWithUTF8String:path];
    auto data=[NSData dataWithContentsOfFile:[root stringByAppendingPathComponent:@"action.json"]];
    if(!data) return;
    NSDictionary* request=[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    static int serial=0;
    static double peak=0;
    int next=[request[@"serial"] intValue];
    if(next<1) return;
    const std::string previousStatus(status);
    if(next>serial) {
        serial=next;
        NSString* action=request[@"action"];
        std::fprintf(stderr,"ACTION %d %s\n",serial,action.UTF8String);
        if([action isEqualToString:@"horizontal"]) {
            auto it=std::max_element(d.bins.begin()+110,d.bins.begin()+390);
            peak=36+828.*(it-d.bins.begin())/512;
            pointer(view,NSEventTypeLeftMouseDown,710,236);
            pointer(view,NSEventTypeLeftMouseDragged,peak,236);
            pointer(view,NSEventTypeLeftMouseUp,peak,236);
        } else if([action isEqualToString:@"vertical"]) {
            pointer(view,NSEventTypeLeftMouseDown,peak,236);
            pointer(view,NSEventTypeLeftMouseDragged,peak,208);
            pointer(view,NSEventTypeLeftMouseUp,peak,208);
        } else if([action isEqualToString:@"diagonal"]) {
            pointer(view,NSEventTypeLeftMouseDown,674,242);
            pointer(view,NSEventTypeLeftMouseDragged,484,200);
            pointer(view,NSEventTypeLeftMouseUp,484,200);
        } else if([action isEqualToString:@"press"] || [action isEqualToString:@"release"]) {
            pointer(view,[action isEqualToString:@"press"]?NSEventTypeLeftMouseDown:NSEventTypeLeftMouseUp,
                    [request[@"x"] doubleValue],[request[@"y"] doubleValue]);
        } else if([action isEqualToString:@"drag"] || [action isEqualToString:@"lower"]) {
            // Raise or lower a dial by a fifth of its range with a vertical drag.
            double x=[request[@"x"] doubleValue],y=[request[@"y"] doubleValue];
            double step=[action isEqualToString:@"drag"]?-20:20;
            pointer(view,NSEventTypeLeftMouseDown,x,y);
            pointer(view,NSEventTypeLeftMouseDragged,x,y+step);
            pointer(view,NSEventTypeLeftMouseDragged,x,y+2*step);
            pointer(view,NSEventTypeLeftMouseUp,x,y+2*step);
        } else if([action isEqualToString:@"click"]) {
            clickEditor(view,[request[@"x"] doubleValue],[request[@"y"] doubleValue]);
        } else if([action isEqualToString:@"snapshot"]) {
            std::fprintf(stderr,"VIEW %d %d %d %d %u %u %u %u %.9g\n",serial,d.quality,d.mode,
                d.frozen,d.valid,d.capacity,d.tap,d.sweep,d.output);
            auto rep=[view bitmapImageRepForCachingDisplayInRect:view.bounds];
            [view cacheDisplayInRect:view.bounds toBitmapImageRep:rep];
            NSString* name=[NSString stringWithFormat:@"editor-%d.png",serial];
            [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}]
                writeToFile:[root stringByAppendingPathComponent:name] atomically:YES];
        }
    }
    std::fprintf(stderr,"UI %d %llu %llu %u %u %d %d %.8f %.8f %.8f %.8f %.8f %u %.8f %.8f %.8f | %s | %s\n",
        serial,d.captured,d.marked,d.head,d.valid,d.frozen,d.point,d.values[0],d.values[1],
        d.start,d.width,d.duration,d.count,d.output,(peak-36)/828,d.values[2],hint,previousStatus.c_str());
}
}
