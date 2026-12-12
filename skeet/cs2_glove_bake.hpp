#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Cs2Glove {
	struct Params_t {
		double sx = 1, sy = 1, cx = 0.5, cy = 0.5;
		bool paint = false, respects = false;
		double emboss = 0;
		double color[8][4] = {};
		bool pattern[8] = {};
	};

	struct Inputs_t {
		unsigned size = 0, patternW = 0, patternH = 0;
		const std::uint8_t* raw = nullptr;
		const std::uint8_t* corr = nullptr;
		const std::uint8_t* pattern = nullptr;
		const std::uint8_t* normal = nullptr;
	};

	inline double Linear(double c) {
		return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
	}

	inline double Srgb(double c) {
		c = std::clamp(c, 0.0, 1.0);
		return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055;
	}

	inline void Recolour(const double a[3], const double tint[3], double t, double out[3]) {
		static constexpr double LUM[3] = { 0.2125, 0.7154, 0.0721 };
		const double lt = tint[0] * LUM[0] + tint[1] * LUM[1] + tint[2] * LUM[2];
		if (!(lt > 0)) {
			for (int c = 0; c < 3; ++c) {
				out[c] = a[c];
			}
			return;
		}
		const double mx = std::max({ tint[0], tint[1], tint[2] }), mn = std::min({ tint[0], tint[1], tint[2] });
		const double sat = mx > 0 ? (mx - mn) / std::max(mx, 1e-6) : 0;
		const double y = std::max(a[0] * 0.3 + a[1] * 0.59 + a[2] * 0.11, 0.001);
		const double k = std::min(std::max(1 + 4 * (lt - 0.5), 0.03 / y), 0.9 / y);
		const double len = std::max(std::sqrt(tint[0] * tint[0] + tint[1] * tint[1] + tint[2] * tint[2]), 1e-6);
		double d[3], hue[3], dd = 0, dsum = 0;
		for (int c = 0; c < 3; ++c) {
			d[c] = tint[c] / len - 0.577;
			dd += d[c] * d[c];
			dsum += d[c] * 0.577;
		}
		const double dlen = std::max(std::sqrt(dd), 1e-6);
		double hl = 0;
		for (int c = 0; c < 3; ++c) {
			hue[c] = std::clamp(d[c] / dlen * 2 + 1, 0.0, 1.0);
			hl += hue[c] * LUM[c];
		}
		const double amount = std::clamp(sat * std::pow(std::abs(dsum), 0.2), 0.0, 1.0) * t;
		for (int c = 0; c < 3; ++c) {
			out[c] = (1 - amount) * (a[c] * (1 + (k - 1) * t)) + amount * hue[c] * lt / std::max(hl, 1e-6);
		}
	}

	inline void Bake(const Inputs_t& in, const Params_t& p, double offsetX, double offsetY, double rotation,
		std::vector<std::uint8_t>& albedo, std::vector<std::uint8_t>& normal) {
		static double lut[256];
		static const bool lutReady = [] {
			for (int i = 0; i < 256; ++i) {
				lut[i] = Linear(i / 255.0);
			}
			return true;
		}();
		static_cast<void>(lutReady);
		const unsigned n = in.size;
		const double r = rotation * 3.14159265358979323846 / 180, cr = std::cos(r), sr = std::sin(r);
		albedo.assign(static_cast<std::size_t>(n) * n * 4, 255);
		std::vector<float> height(in.normal && p.emboss > 0 ? static_cast<std::size_t>(n) * n : 0);
		std::vector<float> coverMap(height.size());
		double tintLin[8][3];
		for (int i = 0; i < 8; ++i) {
			for (int c = 0; c < 3; ++c) {
				tintLin[i][c] = Linear(p.color[i][c]);
			}
		}

		for (unsigned row = 0; row < n; ++row) {
			const double v = (row + 0.5) / n, qy = v * p.sy - p.cy;
			for (unsigned col = 0; col < n; ++col) {
				const std::size_t i = (static_cast<std::size_t>(row) * n + col) * 4;
				const double u = (col + 0.5) / n, qx = u * p.sx - p.cx;
				const double pu = cr * qx - sr * qy + p.cx + offsetX, pv = sr * qx + cr * qy + p.cy + offsetY;
				const auto wrap = [](double x, unsigned size) {
					const long long t = static_cast<long long>(std::floor(x * size)) % static_cast<long long>(size);
					return static_cast<std::size_t>(t < 0 ? t + size : t);
				};
				const std::uint8_t* px = in.pattern + (wrap(pv, in.patternH) * in.patternW + wrap(pu, in.patternW)) * 4;
				const int id = std::clamp(in.corr[i + 3] / 32, 0, 7);
				const double pa = px[3] / 255.0, cover = p.pattern[id] ? pa : 0;
				const double prgb[3] = { lut[px[2]], lut[px[1]], lut[px[0]] };
				const double raw[3] = { lut[in.raw[i + 2]], lut[in.raw[i + 1]], lut[in.raw[i]] };
				const double corr[3] = { lut[in.corr[i + 2]], lut[in.corr[i + 1]], lut[in.corr[i]] };
				const double tintMask = in.raw[i + 3] / 255.0;
				double tint[3] = { tintLin[id][0], tintLin[id][1], tintLin[id][2] }, strength = p.color[id][3];
				if (!p.paint) {
					const double f = strength > 0 ? std::clamp(pa / std::max(strength, 1e-6), 0.0, 1.0) : 1.0;
					for (int c = 0; c < 3; ++c) {
						tint[c] += (prgb[c] - tint[c]) * (f * cover);
					}
					strength = std::max(strength, pa * cover);
				}
				double out[3];
				Recolour(corr, tint, strength, out);
				const double mask = p.respects || p.paint ? tintMask : std::max(tintMask, cover);
				const double amount = p.paint ? cover * (p.respects ? tintMask : 1.0) : 0.0;
				for (int c = 0; c < 3; ++c) {
					double a = raw[c] + (out[c] - raw[c]) * mask;
					a += (prgb[c] - a) * amount;
					albedo[i + 2 - c] = static_cast<std::uint8_t>(Srgb(a) * 255 + 0.5);
				}
				if (!height.empty()) {
					height[i / 4] = static_cast<float>(pa);
					coverMap[i / 4] = static_cast<float>(cover);
				}
			}
		}

		normal.clear();
		if (height.empty())
			return;
		constexpr double SLOPE = 24.0, ROOT_HALF = 0.70710678118654752;
		normal.assign(albedo.size(), 255);
		const auto h = [&](unsigned row, unsigned col) {
			return static_cast<double>(height[static_cast<std::size_t>(row) * n + col]);
		};
		for (unsigned row = 0; row < n; ++row) {
			for (unsigned col = 0; col < n; ++col) {
				const std::size_t i = static_cast<std::size_t>(row) * n + col;
				const double hx = col == 0 ? h(row, 1) - h(row, 0)
					: col == n - 1         ? h(row, col) - h(row, col - 1)
										   : (h(row, col + 1) - h(row, col - 1)) / 2;
				const double hy = row == 0 ? h(1, col) - h(0, col)
					: row == n - 1         ? h(row, col) - h(row - 1, col)
										   : (h(row + 1, col) - h(row - 1, col)) / 2;
				const double w = std::clamp(p.emboss * coverMap[i], 0.0, 1.0);
				const double dx = -hx * SLOPE * w, dy = -hy * SLOPE * w;
				const std::uint8_t* s = in.normal + i * 4;
				double x = s[2] / 255.0 * 2 - 1 + (dx + dy) * ROOT_HALF;
				double y = s[1] / 255.0 * 2 - 1 + (dy - dx) * ROOT_HALF;
				double z = s[0] / 255.0 * 2 - 1;
				const double len = std::max(std::sqrt(x * x + y * y + z * z), 1e-6);
				normal[i * 4 + 2] = static_cast<std::uint8_t>((x / len * 0.5 + 0.5) * 255 + 0.5);
				normal[i * 4 + 1] = static_cast<std::uint8_t>((y / len * 0.5 + 0.5) * 255 + 0.5);
				normal[i * 4 + 0] = static_cast<std::uint8_t>((z / len * 0.5 + 0.5) * 255 + 0.5);
			}
		}
	}
}
