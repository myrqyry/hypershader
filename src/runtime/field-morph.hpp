// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "noise-field-cache.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace hypershader {

// CPU worker lane only. Morphs between two 8-bit scalar noise fields using
// the incoming field's own luminance gradient for an organic wipe-dissolve,
// with bilinear resampling when input dimensions differ.
// No graphics/OBS calls and no audio-thread use.
class FieldMorphInterpolator {
public:
	static constexpr float kSoftEdgeHalfWidth = 0.15f;

	static constexpr float smoothstep(float edge0, float edge1,
					  float x) noexcept
	{
		if (edge1 <= edge0)
			return x < edge0 ? 0.0f : 1.0f;
		const float u =
			std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
		return u * u * (3.0f - 2.0f * u);
	}

	static NoiseFieldPixels morph_fields(const NoiseFieldPixels &a,
					     uint32_t wa, uint32_t ha,
					     const NoiseFieldPixels &b,
					     uint32_t wb, uint32_t hb, float t)
	{
		if (!is_valid_buffer(a, wa, ha) || !is_valid_buffer(b, wb, hb))
			return {};

		const float tc = std::clamp(t, 0.0f, 1.0f);
		if (tc >= 1.0f)
			return b;

		const bool same_size = (wa == wb && ha == hb);
		if (tc <= 0.0f) {
			if (same_size)
				return a;
			return resample_bilinear(a, wa, ha, wb, hb);
		}

		NoiseFieldPixels resampled_a;
		const NoiseFieldPixels *src_a = &a;
		if (!same_size) {
			resampled_a = resample_bilinear(a, wa, ha, wb, hb);
			src_a = &resampled_a;
		}

		return blend_equal_size(*src_a, b, tc);
	}

	// Convenience overload when both fields already share identical dimensions.
	static NoiseFieldPixels morph_fields(const NoiseFieldPixels &a,
					     const NoiseFieldPixels &b, float t)
	{
		if (a.empty() || b.empty() || a.size() != b.size())
			return {};

		const float tc = std::clamp(t, 0.0f, 1.0f);
		if (tc <= 0.0f)
			return a;
		if (tc >= 1.0f)
			return b;

		return blend_equal_size(a, b, tc);
	}

	static NoiseFieldPixels resample_bilinear(const NoiseFieldPixels &src,
						  uint32_t sw, uint32_t sh,
						  uint32_t dw, uint32_t dh)
	{
		if (!is_valid_buffer(src, sw, sh) || dw == 0 || dh == 0)
			return {};
		if (sw == dw && sh == dh)
			return src;

		const uint64_t dst_count = uint64_t(dw) * uint64_t(dh);
		NoiseFieldPixels out(static_cast<std::size_t>(dst_count));

		const float scale_x =
			(dw > 1 && sw > 1) ? static_cast<float>(sw - 1) /
						     static_cast<float>(dw - 1)
					   : 0.0f;
		const float scale_y =
			(dh > 1 && sh > 1) ? static_cast<float>(sh - 1) /
						     static_cast<float>(dh - 1)
					   : 0.0f;

		for (uint32_t dy = 0; dy < dh; ++dy) {
			const float sy = static_cast<float>(dy) * scale_y;
			const uint32_t y0 = static_cast<uint32_t>(std::floor(sy));
			const uint32_t y1 = std::min(y0 + 1u, sh - 1u);
			const float fy = sy - static_cast<float>(y0);

			const std::size_t row0 =
				static_cast<std::size_t>(y0) *
				static_cast<std::size_t>(sw);
			const std::size_t row1 =
				static_cast<std::size_t>(y1) *
				static_cast<std::size_t>(sw);
			const std::size_t drow =
				static_cast<std::size_t>(dy) *
				static_cast<std::size_t>(dw);

			for (uint32_t dx = 0; dx < dw; ++dx) {
				const float sx = static_cast<float>(dx) * scale_x;
				const uint32_t x0 =
					static_cast<uint32_t>(std::floor(sx));
				const uint32_t x1 = std::min(x0 + 1u, sw - 1u);
				const float fx = sx - static_cast<float>(x0);

				const float p00 = static_cast<float>(src[row0 + x0]);
				const float p10 = static_cast<float>(src[row0 + x1]);
				const float p01 = static_cast<float>(src[row1 + x0]);
				const float p11 = static_cast<float>(src[row1 + x1]);

				const float top = p00 + (p10 - p00) * fx;
				const float bot = p01 + (p11 - p01) * fx;
				const float val = top + (bot - top) * fy;

				out[drow + dx] = static_cast<uint8_t>(
					std::lround(std::clamp(val, 0.0f, 255.0f)));
			}
		}

		return out;
	}

private:
	static bool is_valid_buffer(const NoiseFieldPixels &buf, uint32_t w,
				    uint32_t h) noexcept
	{
		if (w == 0 || h == 0 || buf.empty())
			return false;
		const uint64_t expected = uint64_t(w) * uint64_t(h);
		return expected == static_cast<uint64_t>(buf.size());
	}

	static NoiseFieldPixels blend_equal_size(const NoiseFieldPixels &a,
						 const NoiseFieldPixels &b,
						 float t)
	{
		const std::size_t n = b.size();
		NoiseFieldPixels out(n);
		constexpr float inv_255 = 1.0f / 255.0f;

		for (std::size_t i = 0; i < n; ++i) {
			const float va = static_cast<float>(a[i]);
			const float vb = static_cast<float>(b[i]);
			const float edge = vb * inv_255;
			const float mask = smoothstep(edge - kSoftEdgeHalfWidth,
						      edge + kSoftEdgeHalfWidth,
						      t);
			const float mixed = va + (vb - va) * mask;
			out[i] = static_cast<uint8_t>(
				std::lround(std::clamp(mixed, 0.0f, 255.0f)));
		}

		return out;
	}
};

} // namespace hypershader
