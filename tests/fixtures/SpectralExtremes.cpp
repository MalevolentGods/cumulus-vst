// Use only the independent audited analysis code and window. Inspect the raw
// magnitude arena after peak-rail, coherent, zero and impulse inputs.
#include "clouds/dsp/pvoc/stft.h"
#include "clouds/dsp/pvoc/frame_transformation.h"
#include "clouds/dsp/parameters.h"
#include "clouds/resources.h"
#include "stmlib/utils/random.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <array>
#include <fstream>

static clouds::FFT fft;
static float input[4096],spectrum[4096],scratch[4096],arena[2032*7];
int main(int argc,char** argv) {
    if(argc!=2) return 1;
    fft.Init();
    stmlib::Random::Seed(42);
    double sum=0;
    float peak=0;
    for(int i=0;i<4096;++i) {
        float w=std::abs(clouds::lut_sine_window_4096[i]);
        peak=std::max(peak,w);
        sum+=w;
    }
    std::printf("window max %.9g sum %.12f rail %.2f accumulated %.2f\n",peak,sum,sum*32768,sum*32768*.745/.15);
    if(peak>1 || sum>3000) return 2;
    std::ofstream out(argv[1],std::ios::binary);
    for(int banks:{2,6}) for(int signal=0;signal<7;++signal) {
        clouds::FrameTransformation modifier{};
        std::fill_n(arena,2032*7,0.f);
        modifier.Init(arena,4096,banks+1);
        clouds::Parameters params{};
        params.spectral.refresh_rate=1;
        params.spectral.warp=.5f;
        params.position=signal%2;
        float maximum=0;
        for(int hop=0;hop<160;++hop) {
            for(int i=0;i<4096;++i) {
                double phase=2*std::numbers::pi*(i+hop*1024)/4096.;
                int value=0;
                switch(signal) {
                case 1:value=i==2048?-32768:0;break;
                case 2:value=-32768;break;
                case 3:value=i%2?-32768:32767;break;
                case 4:value=std::sin(128*phase)>0?32767:-32768;break;
                case 5:value=int(32767*std::cos(phase*2000));break;
                case 6:value=std::cos(phase)>0?32767:-32768;break;
                }
                input[i]=clouds::lut_sine_window_4096[i]*value;
            }
            fft.Direct(input,spectrum);
            modifier.Process(params,spectrum,scratch);
            for(int i=0;i<banks*2032;++i) {
                if(!(arena[i]>=0 && arena[i]<=536870912.f)) return 3;
                maximum=std::max(maximum,arena[i]);
            }
        }
        if((signal==0)!=(maximum==0)) return 4;
        std::printf("banks %d signal %d peak %.9g\n",banks,signal,maximum);
        out.write(reinterpret_cast<char*>(arena),2032*(banks+1)*sizeof(float));
    }
    return out.flush()?0:5;
}
