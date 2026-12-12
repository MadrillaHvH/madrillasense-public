#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace SharedEsp {
	constexpr std::uint32_t CIPHER_KEY = 0xC8EAC742u;
	constexpr std::uint32_t MAGIC = 0x2424u;
	constexpr std::uint32_t NO_ANGLE = 0x1FFu;
	constexpr int MAX_COORDINATE = 16383;

	namespace Detail {
		constexpr std::uint32_t Ror32(std::uint32_t v, unsigned n) noexcept {
			return (v >> (n & 31)) | (v << ((32 - n) & 31));
		}

		constexpr std::uint32_t Rol32(std::uint32_t v, unsigned n) noexcept {
			return Ror32(v, 32 - (n & 31));
		}

		constexpr std::uint16_t Rol16(std::uint16_t v, unsigned n) noexcept {
			n &= 15;
			return static_cast<std::uint16_t>((v << n) | (v >> ((16 - n) & 15)) | (n == 0 ? v : 0));
		}

		constexpr std::uint16_t Ror16(std::uint16_t v, unsigned n) noexcept {
			return Rol16(v, 16 - (n & 15));
		}

		inline void EncryptPair(std::uint16_t& a, std::uint16_t& b, std::uint16_t prevA, std::uint16_t prevB) noexcept {
			std::uint32_t k = Ror32(CIPHER_KEY, 1);
			std::uint16_t x = static_cast<std::uint16_t>((a ^ prevA) + CIPHER_KEY);
			std::uint16_t y = static_cast<std::uint16_t>((b ^ prevB) + k);
			k = Ror32(k, 1);
			for (int round = 0; round < 15; ++round) {
				x = static_cast<std::uint16_t>(Rol16(static_cast<std::uint16_t>(x ^ y), y & 15) + k);
				k = Ror32(k, 1);
				y = static_cast<std::uint16_t>(Rol16(static_cast<std::uint16_t>(y ^ x), x & 15) + k);
				k = Ror32(k, 1);
			}
			a = x;
			b = y;
		}

		inline void DecryptPair(std::uint16_t& d, std::uint16_t& a, std::uint16_t prevD, std::uint16_t prevA) noexcept {
			std::uint32_t k = Rol32(CIPHER_KEY, 1);
			for (int round = 0; round < 15; ++round) {
				a = static_cast<std::uint16_t>(Ror16(static_cast<std::uint16_t>(a - k), d & 15) ^ d);
				k = Rol32(k, 1);
				d = static_cast<std::uint16_t>(Ror16(static_cast<std::uint16_t>(d - k), a & 15) ^ a);
				k = Rol32(k, 1);
			}
			d = static_cast<std::uint16_t>((d - Rol32(k, 1)) ^ prevD);
			a = static_cast<std::uint16_t>((a - k) ^ prevA);
		}

		inline bool Code(float value, std::uint32_t& code) noexcept {
			if (!std::isfinite(value))
				return false;
			const double rounded = std::round(std::fabs(static_cast<double>(value)));
			if (rounded > MAX_COORDINATE)
				return false;
			const auto n = static_cast<std::uint32_t>(rounded);
			code = n == 0 ? 0u : 1u | ((n - 1) << 3) | (value < 0.0f ? 4u : 0u);
			return true;
		}
	}

	struct Identity_t {
		std::uint32_t xuidLow;
		std::uint32_t userid;
		std::uint32_t index;
	};

	inline bool Build(std::array<std::uint32_t, 5>& wire, const Identity_t& id, int target, float x, float y, float z, std::uint32_t tick,
		std::uint16_t salt, std::uint32_t angle9 = NO_ANGLE) noexcept {
		std::uint32_t cx, cy, cz;
		if (target < 1 || target > 64 || angle9 > 0x1FF || !Detail::Code(x, cx) || !Detail::Code(y, cy) || !Detail::Code(z, cz))
			return false;
		const std::uint16_t s16 = static_cast<std::uint16_t>(id.index);

		for (std::uint32_t filler = 0; filler < 32; ++filler) {
			const std::uint32_t yCode = cy | (filler << 17);
			std::array<std::uint32_t, 5> d{ (salt | (MAGIC << 16)) ^ id.xuidLow, tick ^ id.userid,
				(static_cast<std::uint32_t>(target) | angle9 << 7 | (cx & 0xFFFFu) << 16) ^ id.index,
				(cx >> 16 & 0x3Fu) | yCode << 6 | (cz & 0xFu) << 28, cz >> 4 & 0x3FFFFu };
			std::array<std::uint16_t, 10> w{};
			for (int i = 0; i < 5; ++i) {
				w[2 * i] = static_cast<std::uint16_t>(d[i]);
				w[2 * i + 1] = static_cast<std::uint16_t>(d[i] >> 16);
			}
			std::uint16_t prevA = 0, prevB = 0;
			for (int i = 0; i < 8; i += 2) {
				Detail::EncryptPair(w[i + 1], w[i + 2], prevA, prevB);
				prevA = w[i + 1];
				prevB = w[i + 2];
			}
			bool found = false;
			for (std::uint32_t candidate = 0; candidate < 0x10000 && !found; ++candidate) {
				std::uint16_t dd = static_cast<std::uint16_t>(candidate), aa = s16;
				Detail::DecryptPair(dd, aa, prevA, prevB);
				if (aa == s16) {
					w[9] = static_cast<std::uint16_t>(candidate);
					found = true;
				}
			}
			if (!found)
				continue;
			for (int i = 0; i < 5; ++i) {
				wire[i] = w[2 * i] | static_cast<std::uint32_t>(w[2 * i + 1]) << 16;
			}
			return true;
		}
		return false;
	}

	struct Decoded_t {
		int target;
		std::uint32_t tick, angle9;
		float x, y, z;
	};

	inline bool Decode(const std::array<std::uint32_t, 5>& wire, const Identity_t& id, Decoded_t& out) noexcept {
		std::array<std::uint16_t, 11> w{};
		for (int i = 0; i < 5; ++i) {
			w[2 * i] = static_cast<std::uint16_t>(wire[i]);
			w[2 * i + 1] = static_cast<std::uint16_t>(wire[i] >> 16);
		}
		w[10] = static_cast<std::uint16_t>(id.index);
		std::uint16_t prevD = 0, prevA = 0;
		for (int i = 0; i < 9; i += 2) {
			const std::uint16_t cipherD = w[i + 1], cipherA = w[i + 2];
			Detail::DecryptPair(w[i + 1], w[i + 2], prevD, prevA);
			prevD = cipherD;
			prevA = cipherA;
		}
		std::array<std::uint32_t, 5> d;
		for (int i = 0; i < 5; ++i) {
			d[i] = w[2 * i] | static_cast<std::uint32_t>(w[2 * i + 1]) << 16;
		}
		d[0] ^= id.xuidLow;
		d[1] ^= id.userid;
		d[2] ^= w[10];
		if ((d[0] >> 16) != MAGIC)
			return false;
		const std::uint32_t cx = (d[2] >> 16) | (d[3] & 0x3Fu) << 16;
		const std::uint32_t cy = d[3] >> 6 & 0x3FFFFFu;
		const std::uint32_t cz = (d[3] >> 28) | (d[4] & 0x3FFFFu) << 4;
		const auto coordinate = [](std::uint32_t c) {
			const bool b0 = c & 1, b1 = c >> 1 & 1;
			double v = 0;
			if (b0 || b1) {
				const std::uint32_t i = b0 ? (c >> 3 & 0x3FFFu) + 1 : 0;
				v = (b1 ? (c >> 17 & 0x1Fu) : i) + b1 * (1.0 / 32.0);
			}
			return static_cast<float>(c & 4 ? -v : v);
		};
		out.target = static_cast<int>(d[2] & 0x7F);
		out.angle9 = d[2] >> 7 & 0x1FF;
		out.tick = d[1];
		out.x = coordinate(cx);
		out.y = coordinate(cy);
		out.z = coordinate(cz);
		return true;
	}
}
