// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "block-dds.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace hypershader {

// CPU worker lane only. Synthesizes valid BC1 BlockImage payloads directly at
// the 8-byte block level, exercising both 4-color ramp (c0 > c1) and 3-color +
// knockout alpha (c0 <= c1) modes with deterministic seed/scanline/glitch
// patterns matching block-dds.hpp invariants.
// No graphics/OBS calls and no audio-thread use.
class ProceduralBC1GlitchSynth {
public:
	static constexpr uint32_t kMinDim = 4u;
	static constexpr uint32_t kMaxDim = 8192u;
	static constexpr uint64_t kMaxPixels = 16777216ULL;
	static constexpr std::size_t kBytesPerBlock = 8u;

	enum class Mode : uint8_t {
		FourColorRamp = 0, // Always emits c0 > c1
		KnockoutAlpha = 1, // Always emits c0 <= c1
		HybridGlitch = 2,  // Mixes both modes deterministically
	};

	static constexpr std::pair<uint32_t, uint32_t>
	normalize_dimensions(uint32_t width, uint32_t height) noexcept
	{
		uint32_t w = round_clamp_dim(width);
		uint32_t h = round_clamp_dim(height);
		if (uint64_t(w) * uint64_t(h) > kMaxPixels) {
			uint64_t max_h = kMaxPixels / uint64_t(w);
			max_h = (max_h / 4ULL) * 4ULL;
			if (max_h < kMinDim)
				max_h = kMinDim;
			if (max_h > kMaxDim)
				max_h = kMaxDim;
			h = static_cast<uint32_t>(max_h);
		}
		return {w, h};
	}

	static bool validate(const BlockImage &img) noexcept
	{
		if (img.format != BlockFormat::BC1)
			return false;
		if (img.width < kMinDim || img.height < kMinDim ||
		    img.width > kMaxDim || img.height > kMaxDim)
			return false;
		if ((img.width % 4u) != 0u || (img.height % 4u) != 0u)
			return false;
		const uint64_t pixels =
			uint64_t(img.width) * uint64_t(img.height);
		if (pixels > kMaxPixels)
			return false;
		return static_cast<uint64_t>(img.blocks.size()) ==
		       (pixels / 2ULL);
	}

	static BlockImage synthesize(uint32_t width, uint32_t height,
				     uint32_t seed = 0xB16B00B5u,
				     Mode mode = Mode::HybridGlitch,
				     float glitch_amount = 0.35f)
	{
		const auto [w, h] = normalize_dimensions(width, height);
		const uint64_t byte_count =
			(uint64_t(w) * uint64_t(h)) / 2ULL;

		BlockImage image;
		image.format = BlockFormat::BC1;
		image.width = w;
		image.height = h;
		image.blocks.resize(static_cast<std::size_t>(byte_count));

		const uint32_t bx_count = w / 4u;
		const uint32_t by_count = h / 4u;
		const float g = std::clamp(glitch_amount, 0.0f, 1.0f);
		const uint32_t knockout_threshold =
			static_cast<uint32_t>(g * 65535.0f);

		for (uint32_t by = 0; by < by_count; ++by) {
			const uint32_t scan_hash = mix32(by * 0x9E3779B1u ^ seed);
			const bool scan_glitch =
				(scan_hash & 0xFFFFu) < knockout_threshold;
			const uint32_t scan_shift =
				scan_glitch ? (scan_hash >> 24) : 0u;

			for (uint32_t bx = 0; bx < bx_count; ++bx) {
				const uint32_t h0 = mix32(
					(bx + scan_shift) * 0x85EBCA77u ^
					by * 0xC2B2AE3Du ^ seed);
				const uint32_t h1 =
					mix32(h0 ^ 0x27D4EB2Fu ^ (bx << 7));

				uint16_t c0 = pack_rgb565(
					static_cast<uint8_t>((h0 >> 0) & 0xFFu),
					static_cast<uint8_t>((h0 >> 8) & 0xFFu),
					static_cast<uint8_t>((h0 >> 16) & 0xFFu));
				uint16_t c1 = pack_rgb565(
					static_cast<uint8_t>((h1 >> 0) & 0xFFu),
					static_cast<uint8_t>((h1 >> 8) & 0xFFu),
					static_cast<uint8_t>((h1 >> 16) & 0xFFu));

				bool use_knockout = false;
				switch (mode) {
				case Mode::FourColorRamp:
					use_knockout = false;
					break;
				case Mode::KnockoutAlpha:
					use_knockout = true;
					break;
				case Mode::HybridGlitch:
					use_knockout =
						scan_glitch &&
						((h0 & 0xFFu) <
						 static_cast<uint32_t>(
							 g * 255.0f));
					break;
				}

				if (use_knockout) {
					// 3-color + transparent knockout mode requires c0 <= c1.
					if (c0 > c1)
						std::swap(c0, c1);
				} else {
					// 4-color ramp mode requires c0 > c1.
					if (c0 < c1) {
						std::swap(c0, c1);
					} else if (c0 == c1) {
						if (c0 < 0xFFFFu)
							c0 = static_cast<uint16_t>(
								c0 + 1u);
						else
							c1 = static_cast<uint16_t>(
								c1 - 1u);
					}
				}

				const uint32_t indices =
					build_indices(bx, by, h1, use_knockout);
				const std::size_t offset =
					(static_cast<std::size_t>(by) *
						 static_cast<std::size_t>(
							 bx_count) +
					 static_cast<std::size_t>(bx)) *
					kBytesPerBlock;
				write_block(image.blocks.data() + offset, c0,
					    c1, indices);
			}
		}

		return image;
	}

	static constexpr uint16_t pack_rgb565(uint8_t r, uint8_t g,
					      uint8_t b) noexcept
	{
		return static_cast<uint16_t>(
			((static_cast<uint16_t>(r >> 3) & 0x1Fu) << 11) |
			((static_cast<uint16_t>(g >> 2) & 0x3Fu) << 5) |
			(static_cast<uint16_t>(b >> 3) & 0x1Fu));
	}

	static constexpr uint16_t read_u16_le(const uint8_t *p) noexcept
	{
		return static_cast<uint16_t>(
			static_cast<uint16_t>(p[0]) |
			(static_cast<uint16_t>(p[1]) << 8));
	}

private:
	static constexpr uint32_t round_clamp_dim(uint32_t d) noexcept
	{
		if (d < kMinDim)
			return kMinDim;
		if (d > kMaxDim)
			return kMaxDim;
		const uint32_t rounded = (d + 3u) & ~3u;
		return rounded > kMaxDim ? kMaxDim : rounded;
	}

	static constexpr uint32_t mix32(uint32_t x) noexcept
	{
		x ^= x >> 16;
		x *= 0x7FEB352Du;
		x ^= x >> 15;
		x *= 0x846CA68Bu;
		x ^= x >> 16;
		return x;
	}

	static constexpr uint32_t build_indices(uint32_t bx, uint32_t by,
						uint32_t hash,
						bool knockout) noexcept
	{
		uint32_t bits = 0u;
		const uint32_t mode_sel = (hash >> 28) & 0x3u;
		for (uint32_t py = 0; py < 4u; ++py) {
			for (uint32_t px = 0; px < 4u; ++px) {
				const uint32_t texel = py * 4u + px;
				uint32_t code = 0u;
				if (knockout) {
					// Include index 3 (transparent knockout) on glitch bands.
					const uint32_t pattern =
						(px + py + (hash >> (texel & 7u))) &
						0x3u;
					code = (mode_sel == 0u && (py & 1u))
						       ? 3u
						       : pattern;
				} else {
					code = (px + (py ^ (bx & 1u)) +
						(by & 1u) + mode_sel) &
					       0x3u;
				}
				bits |= (code & 0x3u) << (texel * 2u);
			}
		}
		return bits;
	}

	static constexpr void write_block(uint8_t *dst, uint16_t c0,
					  uint16_t c1, uint32_t indices) noexcept
	{
		dst[0] = static_cast<uint8_t>(c0 & 0xFFu);
		dst[1] = static_cast<uint8_t>((c0 >> 8) & 0xFFu);
		dst[2] = static_cast<uint8_t>(c1 & 0xFFu);
		dst[3] = static_cast<uint8_t>((c1 >> 8) & 0xFFu);
		dst[4] = static_cast<uint8_t>((indices >> 0) & 0xFFu);
		dst[5] = static_cast<uint8_t>((indices >> 8) & 0xFFu);
		dst[6] = static_cast<uint8_t>((indices >> 16) & 0xFFu);
		dst[7] = static_cast<uint8_t>((indices >> 24) & 0xFFu);
	}
};

} // namespace hypershader
