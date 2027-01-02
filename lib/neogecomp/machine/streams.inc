// SPDX-License-Identifier: GPL-3.0-only
// Diagnostic/display state only. Kept out of the emulated machine and its saves.
namespace ms3edge {
constexpr int B=128, W=320+2*B, H=224;
struct Ring {
    // A complete set of 32 consecutive sprite strips repeats every 512 pixels.
    // Track how many different slots support each origin, not how many pixels.
    unsigned votes[512]{};
    int world=0;
    int phase=-1, lo=0, hi=319;
    bool live=false;
    uint32_t color[H][W]{};
    uint32_t tail[H][B+32]{};
    uint32_t head[H][B+32]{};
    int saved=0,ahead=0;
    void step();
};
struct Streams {
    Ring ring[2];
    uint16_t plane[2][512]{};
    uint16_t fore[512]{};
    uint16_t debris[512]{};
    bool overlay[H][W]{};
    bool active=false;
    void open(bool first){
        if(first)for(auto& r:ring)std::fill_n(r.votes,512,0u);
        for(auto& a:plane)std::fill_n(a,512,0);
        std::fill_n(fore,512,0);
        std::fill_n(debris,512,0);
    }
    static int layer(int n){
        if(n>=1&&n<=32)return 0;
        if((n>=33&&n<=64)||(n>=285&&n<=316))return 1;
        return -1;
    }
    int mark(int n,int x,int zoom){
        int side=layer(n);
        if(side>=0&&zoom==15){
            int i=n-(n>=285?285:side?33:1);
            ring[side].votes[(x-16*i)&511]|=1u<<i;
        }
        return side;
    }
    void dot(int side,int x,uint16_t color) {
        x&=511;
        if(side>=0)plane[side][x]=color;
        // Beach props use independent sprite slots. They share the shore's
        // exact scroll velocity and palette 31. Bound them in world space
        // before admitting these pixels to the shore, never by slot alone.
        if(side<0&&(color>>4)==31)debris[x]=color;
        fore[x]=(side<0);
    }
    void finish();
};
static thread_local Streams streams;
static void publish(Streams&);
static int right(Ring&,int,int);
}
