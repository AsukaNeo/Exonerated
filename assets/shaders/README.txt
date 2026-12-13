RETROARCH SHADERS

The Shader setting on Exonerated's Graphics tab lists the .slangp presets in this
folder. They run in librashader (librashader.dll beside the game).

  crt-lottes       CRT look, public domain (Timothy Lottes)
  crt-lottes-fast  a lighter CRT look, public domain (Timothy Lottes, CRTS)
  crt-hyllian      CRT look, MIT (Hyllian)
  fsr              AMD FSR 1 upscaling, Unlicense; ffx_a.h and ffx_fsr1.h MIT (AMD)
  crt-hyllian-3d   CRT look tuned for 3D games, MIT (Hyllian)
  crt-nobody       a soft CRT look, MIT (Hyllian)
  crt-beans-fast   CRT look with a shadow mask, MIT (crt-beans)
  crt-newpixie-mini CRT glow and scanlines, MIT or public domain (Mattias Gustavsson)
  scanlines        plain scanlines, public domain (scanlines-sine-abs)
  adaptive-sharpen sharpening that leaves flat areas alone, BSD 2-clause (bacondither)
  nvidia-nis       NVIDIA Image Scaling: upscale and sharpen, MIT (NVIDIA)

The crt, edge-smoothing, scanlines and sharpen folders are unmodified copies from
https://github.com/libretro/slang-shaders at commit
2b0530bac0e8083d9d643c194929dc0a6b69bd35, and each file keeps its licence
header. The four presets at the top are short files, from apexJCL's xboxrecomp
fork, that point at those; crt-lottes and crt-lottes-fast set gentler
curvature than upstream.
The seven added in 2026-12 point at their upstream presets unchanged. Every
file each one uses was checked for a permissive licence; none uses an image.
