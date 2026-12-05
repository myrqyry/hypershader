// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <vector>

namespace hypershader {
enum class BlockFormat { BC1, BC3 };
struct BlockImage {
    BlockFormat format=BlockFormat::BC1;
    uint32_t width=0,height=0;
    std::vector<uint8_t> blocks;
};
inline uint32_t dds_u32(const uint8_t *p)
{
    return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}
// Conservative libobs-compatible profile: legacy 2D DXT1/DXT5, one level,
// block-aligned dimensions. No DX10, volume, cubemap, or mip generation.
inline std::optional<BlockImage> read_block_dds(const std::filesystem::path &path, uintmax_t file_size, BlockFormat format)
{
    std::ifstream file(path,std::ios::binary);
    uint8_t h[128];
    if(!file.read(reinterpret_cast<char*>(h),sizeof(h)))return {};
    const auto u=[&](size_t offset){return dds_u32(h+offset);};
    const auto w=u(16),height=u(12),flags=u(8);
    if(u(0)!=0x20534444||u(4)!=124||u(76)!=32||u(80)!=4||u(84)!=(format==BlockFormat::BC1?0x31545844u:0x35545844u)||
       (flags&0x81007)!=0x81007||(flags&0x800000)||u(24)>1||u(28)>1||
       u(108)!=0x1000||u(112)||u(116)||u(120)||
       w<4||height<4||w>8192||height>8192||w%4||height%4||
       uint64_t(w)*height>16777216ULL)return {};
    const uint64_t bytes=uint64_t(w)*height/(format==BlockFormat::BC1?2:1);
    if(u(20)!=bytes||file_size!=128+bytes)return {};
    BlockImage image;
    image.format=format;
    image.width=w;image.height=height;
    image.blocks.resize(static_cast<size_t>(bytes));
    if(!file.read(reinterpret_cast<char*>(image.blocks.data()),image.blocks.size())||
       file.peek()!=std::char_traits<char>::eof())return {};
    return image;
}
}
