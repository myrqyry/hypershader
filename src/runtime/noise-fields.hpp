// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "noise-field-cache.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace hypershader {

enum class NoiseFieldKind : int {
	ValueFbm = 0,
	RidgedTurbulence = 1,
	WorleyF2MinusF1 = 2,
};

// CPU worker lane only. Generates seamlessly toroidal 8-bit scalar noise
// fields with zero sin/cos lattice bottlenecks and a single w*h allocation
// compatible with NoiseFieldCache::get(key, generate).
// No graphics/OBS calls and no audio-thread use.
class TileableNoiseFieldPack {
public:
	static constexpr int kKeyNamespace = 0x4E53;
	static constexpr int kMinSize = 4;
	static constexpr int kMaxSize = 2048;
	static constexpr int kMinOctaves = 1;
	static constexpr int kMaxOctaves = 6;

	static constexpr int clamp_dim(int dim) noexcept
	{
		return std::clamp(dim, kMinSize, kMaxSize);
	}

	static constexpr int clamp_octaves(int octaves) noexcept
	{
		return std::clamp(octaves, kMinOctaves, kMaxOctaves);
	}

	static constexpr int clamp_period(int period) noexcept
	{
		return period < 1 ? 1 : period;
	}

	static constexpr int make_key_tag(NoiseFieldKind kind) noexcept
	{
		return static_cast<int>(
			(static_cast<uint32_t>(kKeyNamespace) << 16) |
			(static_cast<uint32_t>(static_cast<int>(kind)) & 0xFFFFu));
	}

	static constexpr bool is_valid_key(const NoiseFieldKey &key) noexcept
	{
		return ((static_cast<uint32_t>(key[0]) >> 16) & 0xFFFFu) ==
		       static_cast<uint32_t>(kKeyNamespace);
	}

	static NoiseFieldKey make_key(NoiseFieldKind kind, int width, int height,
				      int seed = 1337, int octaves = 4,
				      int period = 8) noexcept
	{
		return NoiseFieldKey{
			make_key_tag(kind),
			clamp_dim(width),
			clamp_dim(height),
			seed,
			clamp_octaves(octaves),
			clamp_period(period),
		};
	}

	static NoiseFieldPixels generate(const NoiseFieldKey &key)
	{
		const int raw_kind = static_cast<int>(
			static_cast<uint32_t>(key[0]) & 0xFFFFu);
		const auto kind = (raw_kind >= 0 && raw_kind <= 2)
					  ? static_cast<NoiseFieldKind>(raw_kind)
					  : NoiseFieldKind::ValueFbm;
		return generate(kind, key[1], key[2], key[3], key[4], key[5]);
	}

	static NoiseFieldPixels generate(NoiseFieldKind kind, int width,
					 int height, int seed = 1337,
					 int octaves = 4, int period = 8)
	{
		const int w = clamp_dim(width);
		const int h = clamp_dim(height);
		const int oct = clamp_octaves(octaves);
		const int base_period = clamp_period(period);
		const auto base_seed = static_cast<uint32_t>(seed);

		NoiseFieldPixels pixels(static_cast<std::size_t>(w) *
					static_cast<std::size_t>(h));

		const float inv_w = 1.0f / static_cast<float>(w);
		const float inv_h = 1.0f / static_cast<float>(h);

		for (int y = 0; y < h; ++y) {
			const float v = static_cast<float>(y) * inv_h;
			const std::size_t row =
				static_cast<std::size_t>(y) *
				static_cast<std::size_t>(w);
			for (int x = 0; x < w; ++x) {
				const float u = static_cast<float>(x) * inv_w;
				float value = 0.0f;
				switch (kind) {
				case NoiseFieldKind::ValueFbm:
					value = eval_value_fbm(u, v, base_period,
							       oct, base_seed);
					break;
				case NoiseFieldKind::RidgedTurbulence:
					value = eval_ridged_turbulence(
						u, v, base_period, oct,
						base_seed);
					break;
				case NoiseFieldKind::WorleyF2MinusF1:
					value = eval_worley_f2_minus_f1(
						u, v, base_period, oct,
						base_seed);
					break;
				}
				const float clamped =
					std::clamp(value, 0.0f, 1.0f);
				pixels[row + static_cast<std::size_t>(x)] =
					static_cast<uint8_t>(
						std::lround(clamped * 255.0f));
			}
		}

		return pixels;
	}

	static NoiseFieldPtr get_or_generate(NoiseFieldCache &cache,
					     NoiseFieldKind kind, int width,
					     int height, int seed = 1337,
					     int octaves = 4, int period = 8)
	{
		const NoiseFieldKey key =
			make_key(kind, width, height, seed, octaves, period);
		return cache.get(key, [key] { return generate(key); });
	}

private:
	static constexpr uint32_t hash2d(int ix, int iy, uint32_t seed) noexcept
	{
		uint32_t h = static_cast<uint32_t>(ix) * 0x9E3779B1u ^
			     static_cast<uint32_t>(iy) * 0x85EBCA77u ^
			     seed * 0xC2B2AE3Du;
		h ^= h >> 16;
		h *= 0x7FEB352Du;
		h ^= h >> 15;
		h *= 0x846CA68Bu;
		h ^= h >> 16;
		return h;
	}

	static constexpr float hash_to_unit(uint32_t h) noexcept
	{
		return static_cast<float>(h >> 8) * (1.0f / 16777216.0f);
	}

	static constexpr float quintic(float t) noexcept
	{
		return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
	}

	static constexpr int wrap_period(int v, int period) noexcept
	{
		const int m = v % period;
		return m < 0 ? m + period : m;
	}

	static float sample_value_periodic(float fx, float fy, int period,
					   uint32_t seed) noexcept
	{
		const float flx = std::floor(fx);
		const float fly = std::floor(fy);
		const int ix0 = wrap_period(static_cast<int>(flx), period);
		const int iy0 = wrap_period(static_cast<int>(fly), period);
		const int ix1 = wrap_period(ix0 + 1, period);
		const int iy1 = wrap_period(iy0 + 1, period);

		const float tx = quintic(fx - flx);
		const float ty = quintic(fy - fly);

		const float v00 = hash_to_unit(hash2d(ix0, iy0, seed));
		const float v10 = hash_to_unit(hash2d(ix1, iy0, seed));
		const float v01 = hash_to_unit(hash2d(ix0, iy1, seed));
		const float v11 = hash_to_unit(hash2d(ix1, iy1, seed));

		const float a = v00 + (v10 - v00) * tx;
		const float b = v01 + (v11 - v01) * tx;
		return a + (b - a) * ty;
	}

	static float sample_worley_f2_minus_f1_periodic(float fx, float fy,
							int period,
							uint32_t seed) noexcept
	{
		const int cx = static_cast<int>(std::floor(fx));
		const int cy = static_cast<int>(std::floor(fy));

		float d1 = 1e9f;
		float d2 = 1e9f;
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				const int nx = wrap_period(cx + dx, period);
				const int ny = wrap_period(cy + dy, period);
				const float px =
					static_cast<float>(cx + dx) +
					hash_to_unit(hash2d(nx, ny, seed));
				const float py =
					static_cast<float>(cy + dy) +
					hash_to_unit(hash2d(
						nx, ny, seed ^ 0xA5A5A5A5u));
				const float rx = px - fx;
				const float ry = py - fy;
				const float dist_sq = rx * rx + ry * ry;
				if (dist_sq < d1) {
					d2 = d1;
					d1 = dist_sq;
				} else if (dist_sq < d2) {
					d2 = dist_sq;
				}
			}
		}
		return std::clamp(std::sqrt(d2) - std::sqrt(d1), 0.0f, 1.0f);
	}

	static int octave_period(int base_period, int octave) noexcept
	{
		// Keep octave doubling safe from signed 32-bit overflow.
		const int shift = std::min(octave, 14);
		return std::max(1, base_period << shift);
	}

	static float eval_value_fbm(float u, float v, int base_period,
				    int octaves, uint32_t seed) noexcept
	{
		float sum = 0.0f;
		float amp = 1.0f;
		float norm = 0.0f;
		for (int i = 0; i < octaves; ++i) {
			const int p = octave_period(base_period, i);
			const float fp = static_cast<float>(p);
			sum += amp * sample_value_periodic(
					     u * fp, v * fp, p,
					     seed + static_cast<uint32_t>(i) *
							    1013u);
			norm += amp;
			amp *= 0.5f;
		}
		return norm > 0.0f ? (sum / norm) : 0.0f;
	}

	static float eval_ridged_turbulence(float u, float v, int base_period,
					    int octaves, uint32_t seed) noexcept
	{
		float sum = 0.0f;
		float amp = 1.0f;
		float norm = 0.0f;
		for (int i = 0; i < octaves; ++i) {
			const int p = octave_period(base_period, i);
			const float fp = static_cast<float>(p);
			const float n = sample_value_periodic(
				u * fp, v * fp, p,
				seed + static_cast<uint32_t>(i) * 2029u);
			const float ridge = 1.0f - std::fabs(n * 2.0f - 1.0f);
			sum += amp * (ridge * ridge);
			norm += amp;
			amp *= 0.5f;
		}
		return norm > 0.0f ? (sum / norm) : 0.0f;
	}

	static float eval_worley_f2_minus_f1(float u, float v, int base_period,
					     int octaves, uint32_t seed) noexcept
	{
		float sum = 0.0f;
		float amp = 1.0f;
		float norm = 0.0f;
		for (int i = 0; i < octaves; ++i) {
			const int p = octave_period(base_period, i);
			const float fp = static_cast<float>(p);
			sum += amp * sample_worley_f2_minus_f1_periodic(
					     u * fp, v * fp, p,
					     seed + static_cast<uint32_t>(i) *
							    4099u);
			norm += amp;
			amp *= 0.5f;
		}
		return norm > 0.0f ? (sum / norm) : 0.0f;
	}
};

} // namespace hypershader
