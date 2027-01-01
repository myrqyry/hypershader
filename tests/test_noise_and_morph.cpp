// SPDX-License-Identifier: GPL-2.0-or-later

#include "runtime/bc1-glitch-synth.hpp"
#include "runtime/field-morph.hpp"
#include "runtime/noise-field-cache.hpp"
#include "runtime/noise-fields.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <set>
#include <vector>

using namespace hypershader;

#define CHECK(expr)                                                            \
	do {                                                                   \
		if (!(expr)) {                                                 \
			std::cerr << "FAIL " << __LINE__ << ": " << #expr      \
				  << "\n";                                     \
			return 1;                                              \
		}                                                              \
	} while (false)

static bool is_non_constant(const NoiseFieldPixels &px)
{
	if (px.empty())
		return false;
	const uint8_t first = px[0];
	for (uint8_t v : px) {
		if (v != first)
			return true;
	}
	return false;
}

static double mean_edge_abs_diff_x(const NoiseFieldPixels &px, int w, int h)
{
	double sum = 0.0;
	for (int y = 0; y < h; ++y) {
		const int left = px[static_cast<std::size_t>(y * w)];
		const int right = px[static_cast<std::size_t>(y * w + (w - 1))];
		sum += std::abs(left - right);
	}
	return sum / static_cast<double>(h);
}

static double mean_edge_abs_diff_y(const NoiseFieldPixels &px, int w, int h)
{
	double sum = 0.0;
	for (int x = 0; x < w; ++x) {
		const int top = px[static_cast<std::size_t>(x)];
		const int bot = px[static_cast<std::size_t>((h - 1) * w + x)];
		sum += std::abs(top - bot);
	}
	return sum / static_cast<double>(w);
}

static double mean_interior_abs_diff_x(const NoiseFieldPixels &px, int w, int h)
{
	double sum = 0.0;
	std::size_t count = 0;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x + 1 < w; ++x) {
			const int a = px[static_cast<std::size_t>(y * w + x)];
			const int b =
				px[static_cast<std::size_t>(y * w + x + 1)];
			sum += std::abs(a - b);
			++count;
		}
	}
	return count ? sum / static_cast<double>(count) : 0.0;
}

static double mean_interior_abs_diff_y(const NoiseFieldPixels &px, int w, int h)
{
	double sum = 0.0;
	std::size_t count = 0;
	for (int y = 0; y + 1 < h; ++y) {
		for (int x = 0; x < w; ++x) {
			const int a = px[static_cast<std::size_t>(y * w + x)];
			const int b =
				px[static_cast<std::size_t>((y + 1) * w + x)];
			sum += std::abs(a - b);
			++count;
		}
	}
	return count ? sum / static_cast<double>(count) : 0.0;
}

static int test_dev02_noise_fields()
{
	const NoiseFieldKind kinds[] = {
		NoiseFieldKind::ValueFbm,
		NoiseFieldKind::RidgedTurbulence,
		NoiseFieldKind::WorleyF2MinusF1,
	};

	const int w = 128;
	const int h = 128;
	const int period = 4;

	for (auto kind : kinds) {
		const auto key =
			TileableNoiseFieldPack::make_key(kind, w, h, 42, 3, period);
		CHECK(TileableNoiseFieldPack::is_valid_key(key));
		CHECK(key[0] == ((0x4E53 << 16) | static_cast<int>(kind)));

		const auto f1 = TileableNoiseFieldPack::generate(key);
		const auto f2 = TileableNoiseFieldPack::generate(
			kind, w, h, 42, 3, period);
		const auto f3 = TileableNoiseFieldPack::generate(
			kind, w, h, 99, 3, period);

		CHECK(f1.size() == static_cast<std::size_t>(w * h));
		CHECK(is_non_constant(f1));
		CHECK(f1 == f2); // deterministic
		CHECK(f1 != f3); // seed changes output

		// Toroidal tileability: wrap-around edge delta stays close to
		// normal adjacent-pixel delta (no hard seam jump).
		const double edge_x = mean_edge_abs_diff_x(f1, w, h);
		const double edge_y = mean_edge_abs_diff_y(f1, w, h);
		const double step_x = mean_interior_abs_diff_x(f1, w, h);
		const double step_y = mean_interior_abs_diff_y(f1, w, h);
		CHECK(edge_x <= step_x * 2.5 + 4.0);
		CHECK(edge_y <= step_y * 2.5 + 4.0);
	}

	// Clamped bounds checks
	const auto low_key = TileableNoiseFieldPack::make_key(
		NoiseFieldKind::ValueFbm, -10, 0, 1, 0, 0);
	CHECK(low_key[1] == 4);
	CHECK(low_key[2] == 4);
	CHECK(low_key[4] == 1);
	CHECK(low_key[5] == 1);
	const auto low_field = TileableNoiseFieldPack::generate(low_key);
	CHECK(low_field.size() == 16u);

	const auto high_key = TileableNoiseFieldPack::make_key(
		NoiseFieldKind::RidgedTurbulence, 9999, 4096, 1, 99, 8);
	CHECK(high_key[1] == 2048);
	CHECK(high_key[2] == 2048);
	CHECK(high_key[4] == 6);

	// Cache integration via NoiseFieldCache::get(key, generate)
	NoiseFieldCache cache(1024 * 1024, 8);
	int gen_calls = 0;
	const auto cache_key = TileableNoiseFieldPack::make_key(
		NoiseFieldKind::WorleyF2MinusF1, 64, 64, 7, 2, 4);
	auto gen = [&] {
		++gen_calls;
		return TileableNoiseFieldPack::generate(cache_key);
	};
	auto c1 = cache.get(cache_key, gen);
	auto c2 = cache.get(cache_key, gen);
	CHECK(c1 && c2 && c1 == c2);
	CHECK(gen_calls == 1);
	CHECK(c1->size() == 64u * 64u);

	auto c3 = TileableNoiseFieldPack::get_or_generate(
		cache, NoiseFieldKind::ValueFbm, 64, 64, 7, 2, 4);
	CHECK(c3 && c3->size() == 64u * 64u);

	std::cout << "DEV-02 PASS\n";
	return 0;
}

static int test_dev05_field_morph()
{
	const uint32_t w = 128;
	const uint32_t h = 128;
	const auto a = TileableNoiseFieldPack::generate(
		NoiseFieldKind::ValueFbm, static_cast<int>(w),
		static_cast<int>(h), 11, 3, 4);
	const auto b = TileableNoiseFieldPack::generate(
		NoiseFieldKind::WorleyF2MinusF1, static_cast<int>(w),
		static_cast<int>(h), 22, 3, 4);

	// Exact endpoints & clamping
	CHECK(FieldMorphInterpolator::morph_fields(a, w, h, b, w, h, 0.0f) == a);
	CHECK(FieldMorphInterpolator::morph_fields(a, w, h, b, w, h, -0.5f) == a);
	CHECK(FieldMorphInterpolator::morph_fields(a, w, h, b, w, h, 1.0f) == b);
	CHECK(FieldMorphInterpolator::morph_fields(a, w, h, b, w, h, 1.5f) == b);

	// Convenience overload
	CHECK(FieldMorphInterpolator::morph_fields(a, b, 0.0f) == a);
	CHECK(FieldMorphInterpolator::morph_fields(a, b, 1.0f) == b);

	// Mid-transition bounded between a[i] and b[i]
	const auto mid =
		FieldMorphInterpolator::morph_fields(a, w, h, b, w, h, 0.5f);
	const auto mid_conv = FieldMorphInterpolator::morph_fields(a, b, 0.5f);
	CHECK(mid == mid_conv);
	CHECK(mid.size() == a.size());
	for (std::size_t i = 0; i < mid.size(); ++i) {
		const uint8_t lo = std::min(a[i], b[i]);
		const uint8_t hi = std::max(a[i], b[i]);
		CHECK(mid[i] >= lo && mid[i] <= hi);
	}
	CHECK(mid != a && mid != b);

	// Incoming luminance gradient drives wipe order:
	// Pixel with b=0 (edge=0) completes wipe earlier at t=0.25 than b=255 (edge=1).
	const NoiseFieldPixels ga = {0, 0};
	const NoiseFieldPixels gb = {20, 240};
	const auto wipe = FieldMorphInterpolator::morph_fields(
		ga, 2, 1, gb, 2, 1, 0.25f);
	CHECK(wipe.size() == 2u);
	// Pixel 0: edge ~= 0.078 -> smoothstep(-0.072, 0.228, 0.25) = 1.0 -> value 20
	CHECK(wipe[0] == 20u);
	// Pixel 1: edge ~= 0.941 -> smoothstep(0.791, 1.091, 0.25) = 0.0 -> value 0
	CHECK(wipe[1] == 0u);

	// Mismatched dimensions (128x128 -> 256x256) bilinear fallback
	const uint32_t wb = 256;
	const uint32_t hb = 256;
	const auto b_big = TileableNoiseFieldPack::generate(
		NoiseFieldKind::RidgedTurbulence, static_cast<int>(wb),
		static_cast<int>(hb), 33, 3, 4);
	const auto m0 = FieldMorphInterpolator::morph_fields(
		a, w, h, b_big, wb, hb, 0.0f);
	const auto m1 = FieldMorphInterpolator::morph_fields(
		a, w, h, b_big, wb, hb, 1.0f);
	const auto mm = FieldMorphInterpolator::morph_fields(
		a, w, h, b_big, wb, hb, 0.5f);
	CHECK(m0.size() == static_cast<std::size_t>(wb * hb));
	CHECK(m1 == b_big);
	CHECK(mm.size() == static_cast<std::size_t>(wb * hb));
	CHECK(mm != m0 && mm != m1);
	CHECK(m0 == FieldMorphInterpolator::resample_bilinear(a, w, h, wb, hb));

	// Invalid / empty inputs
	const NoiseFieldPixels empty;
	CHECK(FieldMorphInterpolator::morph_fields(empty, 0, 0, b, w, h, 0.5f)
		      .empty());
	CHECK(FieldMorphInterpolator::morph_fields(a, w, h, empty, 0, 0, 0.5f)
		      .empty());
	CHECK(FieldMorphInterpolator::morph_fields(a, 10, 10, b, w, h, 0.5f)
		      .empty());
	CHECK(FieldMorphInterpolator::morph_fields(a, b_big, 0.5f).empty());

	std::cout << "DEV-05 PASS\n";
	return 0;
}

static int test_dev06_bc1_glitch_synth()
{
	// Invariants and dimension normalization
	const auto tiny = ProceduralBC1GlitchSynth::synthesize(1, 2, 123);
	CHECK(ProceduralBC1GlitchSynth::validate(tiny));
	CHECK(tiny.width == 4u && tiny.height == 4u);
	CHECK(tiny.blocks.size() == 8u);

	const auto odd = ProceduralBC1GlitchSynth::synthesize(13, 29, 123);
	CHECK(ProceduralBC1GlitchSynth::validate(odd));
	CHECK((odd.width % 4u) == 0u && (odd.height % 4u) == 0u);
	CHECK(odd.blocks.size() ==
	      (static_cast<std::size_t>(odd.width) * odd.height) / 2u);

	const auto [cw, ch] =
		ProceduralBC1GlitchSynth::normalize_dimensions(8192, 8192);
	CHECK(cw == 8192u && ch == 2048u);
	CHECK(uint64_t(cw) * ch <= ProceduralBC1GlitchSynth::kMaxPixels);

	// Determinism
	const auto g1 = ProceduralBC1GlitchSynth::synthesize(
		64, 64, 0x12345678u, ProceduralBC1GlitchSynth::Mode::HybridGlitch,
		0.5f);
	const auto g2 = ProceduralBC1GlitchSynth::synthesize(
		64, 64, 0x12345678u, ProceduralBC1GlitchSynth::Mode::HybridGlitch,
		0.5f);
	const auto g3 = ProceduralBC1GlitchSynth::synthesize(
		64, 64, 0x87654321u, ProceduralBC1GlitchSynth::Mode::HybridGlitch,
		0.5f);
	CHECK(ProceduralBC1GlitchSynth::validate(g1));
	CHECK(g1.blocks == g2.blocks);
	CHECK(g1.blocks != g3.blocks);

	// Explicit 4-color ramp mode: every block has c0 > c1
	const auto ramp = ProceduralBC1GlitchSynth::synthesize(
		64, 64, 777u, ProceduralBC1GlitchSynth::Mode::FourColorRamp);
	CHECK(ProceduralBC1GlitchSynth::validate(ramp));
	for (std::size_t off = 0; off < ramp.blocks.size(); off += 8) {
		const uint16_t c0 = ProceduralBC1GlitchSynth::read_u16_le(
			ramp.blocks.data() + off);
		const uint16_t c1 = ProceduralBC1GlitchSynth::read_u16_le(
			ramp.blocks.data() + off + 2);
		CHECK(c0 > c1);
	}

	// Explicit 3-color + knockout alpha mode: every block has c0 <= c1
	const auto ko = ProceduralBC1GlitchSynth::synthesize(
		64, 64, 777u, ProceduralBC1GlitchSynth::Mode::KnockoutAlpha);
	CHECK(ProceduralBC1GlitchSynth::validate(ko));
	for (std::size_t off = 0; off < ko.blocks.size(); off += 8) {
		const uint16_t c0 = ProceduralBC1GlitchSynth::read_u16_le(
			ko.blocks.data() + off);
		const uint16_t c1 = ProceduralBC1GlitchSynth::read_u16_le(
			ko.blocks.data() + off + 2);
		CHECK(c0 <= c1);
	}

	// Hybrid mode emits BOTH c0 > c1 and c0 <= c1 blocks
	std::size_t count_4color = 0;
	std::size_t count_knockout = 0;
	for (std::size_t off = 0; off < g1.blocks.size(); off += 8) {
		const uint16_t c0 = ProceduralBC1GlitchSynth::read_u16_le(
			g1.blocks.data() + off);
		const uint16_t c1 = ProceduralBC1GlitchSynth::read_u16_le(
			g1.blocks.data() + off + 2);
		if (c0 > c1)
			++count_4color;
		else
			++count_knockout;
	}
	CHECK(count_4color > 0 && count_knockout > 0);

	std::cout << "DEV-06 PASS (4-color blocks=" << count_4color
		  << ", knockout blocks=" << count_knockout << ")\n";
	return 0;
}

int main()
{
	if (test_dev02_noise_fields() != 0)
		return 1;
	if (test_dev05_field_morph() != 0)
		return 1;
	if (test_dev06_bc1_glitch_synth() != 0)
		return 1;
	std::cout << "ALL TESTS PASS\n";
	return 0;
}
