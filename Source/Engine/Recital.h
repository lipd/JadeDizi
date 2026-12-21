#pragma once
#include <algorithm>
#include <cmath>
namespace jade::radiation {
// Optional recital voicing. The motion of a fingertip and the jet continue to
// excite the instrument normally. This model changes the radiation admittance
// of the already moving air at the open holes, without any independent source.
struct Recital {
    double control[7]{};
    struct Load {
        // Relative power of the projection paths at a fingering. The first
        // path is the near-even dipole. The upper ridge moves with the tube.
        double key;
        double second, third, fourth, fifth, sixth, seventh, eighth, ninth, tenth, eleventh, tail;
        double value(int h) const {
            switch(h) {
                case 2: return second;
                case 3: return third;
                case 4: return fourth;
                case 5: return fifth;
                case 6: return sixth;
                case 7: return seventh;
                case 8: return eighth;
                case 9: return ninth;
                case 10: return tenth;
                case 11: return eleventh;
                default: return tail;
            }
        }
    };
    // Per-register voicing in dB. The two tables have no time axis.
    static constexpr Load longBore[] = {
        {64.5,-2,-3,-5,-2,-5,-2,-1,-2,-4, 3, 3},
        {66.7,-2,-2,-2,-4,-9,-1,-10,0,-2,1,-3},
        {69.7,-1, 8,-9, 3,-10,-7,-13,-1,-6,3,-6},
        {71.9, 8, 5,-8, 2,-9, 1,-7,12, 2,10,-3},
        {73.8, 6, 1,-4, 5,-12,6,-7,11,-8,12,-6},
        {76.8,-10,2,-14,-2,-11,5,-12,5,-12,3,-5},
        {78.7,-7,-2,-14,3,-13,6,-9,-7,-10,1,-4},
        {81.7,-10,-1,-13,-2,-9,-7,-8,-4,-3,2,-6},
        {83.9,-18,-6,-16,-8,-14,-10,-17,-10,-12,-12,-13},
        {85.9,-13,-11,-18,-21,-22,-22,-24,-20,-18,-16,-17},
        {89.0,-12,-3,-10,-7,-10,-12,-12,-12,-12,-12,-12},
        {91.0,-8,5,-3,-1,-2,-10,-10,-10,-10,-10,-10}
    };
    static constexpr Load shortBore[] = {
        {79.0,-2,2,-6,-16,-18,7,-6,-5,-6,-10,-12},
        {80.9,-5,2,-20,-10,-13,6,-10,-1,-19,-21,-22},
        {82.9,-8,-4,-23,-2,-12,5,-14,-12,-20,-22,-22},
        {83.9,-9,-5,-23,-2,-18,2,-21,-9,-21,-22,-22},
        {85.9,-14,-8,-18,9,-12,2,-16,-19,-22,-22,-22},
        {87.9,-3,-11,-13,10,-13,-10,-16,-19,-22,-22,-22},
        {90.9,-10,-1,-8,7,-17,-18,-20,-20,-22,-22,-22},
        {92.9,-12,-5,-12,-5,-19,-19,-20,-20,-22,-22,-22},
        {95.0,-7,-10,-8,-18,-20,-20,-20,-20,-22,-22,-22},
        {95.9,-19,-19,-18,-19,-20,-20,-20,-20,-22,-22,-22}
    };
    const Load* below = nullptr;
    const Load* above = nullptr;
    double mix = 0.;
    void set(const double* target, double dt) {
        if(control[0] == 0. && target[0] == 0.) return;
        for(int j=0;j<7;j++) {
            double tau = j==0 ? .008 : j<4 ? .012 : .017;
            control[j] += (dt/tau)*(target[j]-control[j]);
            if(target[j]==0. && std::abs(control[j])<1.e-7) control[j]=0.;
        }
    }
    template<int N> void tune(const Load (&table)[N], double k) {
        int i = 1;
        while(i<N-1 && k>table[i].key) ++i;
        below = table+i-1;
        above = table+i;
        mix = std::clamp((k-below->key)/(above->key-below->key),0.,1.);
        mix = mix*mix*(3.-2.*mix);
    }
    void prepare(double f, double bright) {
        if(control[0]==0.) return;
        const double k = 69.+12.*std::log2(f/440.);
        if(bright>.5) tune(shortBore,k);
        else tune(longBore,k);
    }
    double dB(int h, double hz) const {
        const double d = (1.-mix)*below->value(h) + mix*above->value(h);
        const double width = (hz-5360.)/1500.;
        const double ridge = 1./(1.+width*width);
        const double air = std::clamp((hz-3100.)/5450.,-.35,1.);
        double adjustment = h==2 ? control[1]*13. : h==3 ? control[2]*13. :
             control[3]*11. + control[4]*11.*ridge + control[5]*10.*air +
             (h%2==0 ? -6. : 5.)*control[6];
        return control[0]*std::clamp(d+adjustment,-28.,17.);
    }
};
}
