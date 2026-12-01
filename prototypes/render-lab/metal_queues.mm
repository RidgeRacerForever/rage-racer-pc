#include <backend/platforms/PlatformMetal.h>
#include <backend/platforms/PlatformMetal-ObjC.h>
#import <QuartzCore/CAMediaTiming.h>
#include <atomic>
#include <memory>
#include <cstdio>

extern "C" void* RenderLabMetalCommands(void* cmd);
using namespace filament::backend;

extern "C" void* RenderLabCreateEvent(void* cmd) {
    @autoreleasepool {
        id<MTLCommandBuffer> hud=(__bridge id<MTLCommandBuffer>)RenderLabMetalCommands(cmd);
        return (void*)CFBridgingRetain([hud.device newEvent]);
    }
}

extern "C" void RenderLabReleaseEvent(void* event) {
    CFRelease(event);
}

extern "C" void* RenderLabCreateCompletionEvent(void* cmd) {
    @autoreleasepool {
        id<MTLCommandBuffer> hud=(__bridge id<MTLCommandBuffer>)RenderLabMetalCommands(cmd);
        id<MTLSharedEvent> signal=[hud.device newSharedEvent];
        return (void*)CFBridgingRetain(signal);
    }
}

extern "C" bool RenderLabAwaitCompletion(void* cmd,void* event,uint64_t value) {
    id<MTLCommandBuffer> hud=(__bridge id<MTLCommandBuffer>)RenderLabMetalCommands(cmd);
    id<MTLSharedEvent> ready=(__bridge id<MTLSharedEvent>)event;
    // A newer callback must never release the HUD for an older, unfinished frame.
    if (ready.signaledValue != value-1) return false;
    [hud encodeWaitForEvent:ready value:value];
    return true;
}

extern "C" void RenderLabSignalCompletion(void* event,uint64_t value,std::atomic<uint64_t>* signalTime) {
    id<MTLSharedEvent> ready=(__bridge id<MTLSharedEvent>)event;
    // Filament's swap-chain callback also runs on subsequent frames until
    // replaced. A late callback from the other view can carry an older value.
    @synchronized(ready) {
        if (ready.signaledValue < value) {
            if(signalTime) signalTime->store(uint64_t(CACurrentMediaTime()*1e9));
            ready.signaledValue=value;
        }
    }
}

void RenderLabTraceHandoff(void* cmd,uint64_t frame,std::shared_ptr<std::atomic<uint64_t>> signalTime) {
    id<MTLCommandBuffer> hud=(__bridge id<MTLCommandBuffer>)RenderLabMetalCommands(cmd);
    const double encoded=CACurrentMediaTime();
    [hud addCompletedHandler:^(id<MTLCommandBuffer> completed) {
        const double start=completed.GPUStartTime,end=completed.GPUEndTime;
        const double signal=double(signalTime->load())*1e-9;
        if(start<=0 || end<start || signal<=0 || end-encoded<0.020) return;
        // Split elapsed time at actual Metal timestamps. Some drivers start
        // the HUD after the event is signaled, so the overlap can be zero.
        const double split=signal<start ? start : signal>end ? end : signal;
        std::fprintf(stderr,"filament-handoff frame=%llu gpu_end_ns=%llu encode_to_gpu_ms=%.2f gpu_before_signal_ms=%.2f gpu_after_signal_ms=%.2f\n",
            (unsigned long long)frame,(unsigned long long)(end*1e9),
            (start-encoded)*1000,(split-start)*1000,(end-split)*1000);
    }];
}

extern "C" bool RenderLabWaitForHud(void* platform,void* cmd,void* event,uint64_t value) {
    @autoreleasepool {
        id<MTLCommandBuffer> hud=(__bridge id<MTLCommandBuffer>)RenderLabMetalCommands(cmd);
        id<MTLEvent> timeline=(__bridge id<MTLEvent>)event;
        id<MTLCommandBuffer> previous=[hud.commandQueue commandBuffer];
        if(!previous) return false;
        MetalCommandBuffer marker{};
        static_cast<PlatformMetal*>(platform)->createAndEnqueueCommandBuffer(marker);
        if(!marker.commandBuffer) return false;
        if(marker.commandBuffer.device!=hud.device) {
            [marker.commandBuffer commit];
            return false;
        }
        // This command follows all submitted SDL reads of the shared targets.
        // The current HUD command is still being recorded and has not been enqueued.
        [previous encodeSignalEvent:timeline value:value];
        [previous commit];
        [marker.commandBuffer encodeWaitForEvent:timeline value:value];
        [marker.commandBuffer commit];
        return true;
    }
}
