// Opt-in native signed diffusion tensor texture (not color pixels).
#ifndef HS_SD_LATENT_H
#define HS_SD_LATENT_H
uniform texture2d hs_sd_latent; // RGBA32F, channels 0..3 at each latent cell
uniform float hs_sd_latent_present;
uniform float4 hs_sd_latent_resolution; // width, height, inverse width, inverse height
#endif
