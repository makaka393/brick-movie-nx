/**
 * @file    gpu/d3d/title_addresses.h
 * @brief   Guest addresses of Direct3D's own data in this title (The LEGO Movie Videogame, TU2, XDK D3D9 2.0.21256).
 *
 * The renderer reads a few of the XDK library's tables from the game's image. Watch Dogs (the port this tree comes
 * from) links the same library, but every title places it elsewhere, so the numbers are the title's.
 */
#pragma once

#include <rex/types.h>

namespace renut::gpu::title {

// InitializeApiState's state tables, {getter, setter, default} per state (Watch Dogs 0x84082708 and 0x84082BC8).
inline constexpr rex::u32 kRenderStateTable = 0x8346BA28;
inline constexpr rex::u32 kSamplerStateTable = 0x8346BEE8;
// Per D3DFORMAT (low 6 bits): bits per pixel in the low byte, flags in the high one (Watch Dogs 0x8200C7D0).
inline constexpr rex::u32 kFormatTable = 0x822569F0;
// CreateDevice copies this pair to the device's +11008 (Watch Dogs 0x84082700).
inline constexpr rex::u32 kGlobalQword = 0x8346C0B0;
// D3DVIEWPORT9 {0, 0, 0xFFFF, 0xFFFF, 0.0f, 1.0f}: the whole surface (Watch Dogs 0x82000C84).
inline constexpr rex::u32 kFullViewport = 0x822581D4;
// Import slot holding the address of the kernel's VdGlobalDevice (xboxkrnl ordinal 0x1BE; Watch Dogs 0x82000A68).
inline constexpr rex::u32 kVdGlobalDeviceImportSlot = 0x82000610;

} // namespace renut::gpu::title
