#pragma once
#include <cstdint>

namespace sks {
// The worker still checks all face joints every tick. A quiet pose can
// avoid the second read, never the first read or an ownership check.
struct FaceCadence {
    static constexpr uint64_t idleMs=125;
    static constexpr uint64_t drawnMs=48;
    static bool probe(uint64_t now,uint64_t changed,uint64_t drawn,uint64_t due,bool resumed){
        if(resumed||!changed||now<changed||now-changed<350||now>=due)return false;
        const bool idle=now-changed>=1500&&(!drawn||(now>=drawn&&now-drawn>=1500));
        return idle||due-now>idleMs-drawnMs;
    }
    // Limit only mesh work, not facial measurements or draw publication.
    // A missing draw alone is inconclusive (loading, a new route, etc.).
    static bool defer(uint64_t now,uint64_t lastDraw,uint64_t lastSolve,float depth){
        return lastDraw&&now>=lastDraw&&now-lastDraw>=500&&lastSolve&&now>=lastSolve&&
               now-lastSolve<64&&depth< -150.f&&depth> -100000.f;
    }
};
}
