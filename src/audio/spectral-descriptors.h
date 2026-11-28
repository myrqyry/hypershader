#ifndef HS_SPECTRAL_DESCRIPTORS_H
#define HS_SPECTRAL_DESCRIPTORS_H
#include <stdbool.h>
#include <math.h>
/* Input: normalized one-sided FFT magnitudes, including Nyquist.
 * Ignore DC; double interior-bin energy for a real-valued signal. */
static inline double hs_spectral_power(float magnitude,unsigned bin,unsigned fft_size)
{
    if(!isfinite(magnitude)||magnitude<=0.f)return 0.;
    return (double)magnitude*magnitude*(bin==fft_size/2?1.:2.);
}
static inline bool hs_spectral_descriptors(const float *magnitudes,unsigned count,
    unsigned rate,unsigned fft_size,float *centroid,float *rolloff)
{
    *centroid=*rolloff=0.f;
    if(!magnitudes||!rate||fft_size<4||count!=fft_size/2+1)return false;
    double total=0.,weighted=0.;
    for(unsigned i=1;i<count;i++){
        double power=hs_spectral_power(magnitudes[i],i,fft_size);
        total+=power;weighted+=power*i;
    }
    if(total<1e-8||!isfinite(total))return false;
    const double bin_hz=(double)rate/fft_size;
    *centroid=(float)(weighted/total*bin_hz);
    double accumulated=0.;
    for(unsigned i=1;i<count;i++){
        accumulated+=hs_spectral_power(magnitudes[i],i,fft_size);
        if(accumulated>=.85*total){*rolloff=(float)(i*bin_hz);break;}
    }
    return true;
}
/* The reused voice-range estimator downsamples to ~8 kHz. A pure high
 * frequency tone can otherwise alias to a false low fundamental. Require
 * meaningful low-frequency power in the original, undecimated spectrum. */
static inline bool hs_spectral_pitch_supported(const float *magnitudes,unsigned count,unsigned rate,unsigned fft_size)
{
    if(!magnitudes||!rate||fft_size<4||count!=fft_size/2+1)return false;
    double total=0.,low=0.;
    for(unsigned i=1;i<count;i++){
        const double power=hs_spectral_power(magnitudes[i],i,fft_size);
        total+=power;
        if((double)i*rate/fft_size<=1200.)low+=power;
    }
    return low>=1e-8&&low>=total*.01;
}
#endif
