#include "EchoParser.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#include <zstd.h>

namespace {
	FrameAction makeEchoAction(int frame, bool isHold, bool isPlayer2, int button = 1) {
		FrameAction act;
		act.frame = frame;
		act.shouldDraw = false;
		act.frameWindow = 1.0;
		act.isWindowEmpty = true;
		act.isPlayer2 = isPlayer2;
		act.ifCount = 1;
		act.isHold = isHold;
		act.button = std::clamp(button, 1, 3);
		act.frameOffset = 0.0;
		return act;
	}

	uint32_t readU32LE(const uint8_t* p) {
		return static_cast<uint32_t>(p[0])
			| (static_cast<uint32_t>(p[1]) << 8)
			| (static_cast<uint32_t>(p[2]) << 16)
			| (static_cast<uint32_t>(p[3]) << 24);
	}

	uint64_t readU64LE(const uint8_t* p) {
		return static_cast<uint64_t>(readU32LE(p))
			| (static_cast<uint64_t>(readU32LE(p + 4)) << 32);
	}

	float readF32LE(const uint8_t* p) {
		uint32_t bits = readU32LE(p);
		float val = 0.f;
		std::memcpy(&val, &bits, sizeof(float));
		return val;
	}

	double readF64LE(const uint8_t* p) {
		uint64_t bits = readU64LE(p);
		double val = 0.0;
		std::memcpy(&val, &bits, sizeof(double));
		return val;
	}

	// ==================== ECH2 / EC21 v3-v6 区间解码 + 上下文神经混合器 ====================

	constexpr std::array<int32_t, 33> kSqTable = {
		1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047,
		2549, 2994, 3348, 3607, 3785, 3901, 3975, 4022, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094
	};

	inline int32_t squash(int32_t x) {
		if (x > 2047) return 4095;
		if (x < -2047) return 1;
		int32_t shifted = x + 2048; // 范围 [1, 4095]，等价于 (x >> 7) + 16 与 x & 127
		int32_t i = shifted >> 7;
		int32_t f = shifted & 127;
		int32_t v = (kSqTable[static_cast<size_t>(i)] * (128 - f)
			+ kSqTable[static_cast<size_t>(i + 1)] * f + 64) >> 7;
		return std::clamp(v, 1, 4095);
	}

	const std::array<int16_t, 4096>& getStretchTable() {
		static const std::array<int16_t, 4096> table = []() {
			std::array<int16_t, 4096> t{};
			size_t len = 0;
			for (int32_t x = -2047; x <= 2047; ++x) {
				int32_t v = squash(x);
				size_t target = static_cast<size_t>(v + 1);
				while (len < target && len < t.size()) {
					t[len++] = static_cast<int16_t>(x);
				}
			}
			while (len < t.size()) {
				t[len++] = 2047;
			}
			return t;
			}();
		return table;
	}

	inline uint32_t bucket(uint64_t v) {
		if (v < 4) return static_cast<uint32_t>(v);
		if ((v >> 20) != 0) return 39u;
		uint32_t n = 0;
		uint64_t tmp = v;
		while (tmp != 0) {
			tmp >>= 1;
			++n;
		}
		return static_cast<uint32_t>(((v >> (n - 2)) & 1ULL) + 2ULL * (n - 1));
	}

	class Ech2RangeModel {
	public:
		struct Counter {
			uint32_t prob = 0x80000000u;
			uint32_t count = 0u;
		};

		static constexpr size_t kCounterSlots = 4320080u / 8u; // 540,010 项（约 4.3 MB）
		static constexpr size_t kMixerSlots = 19u;             // 5(group) + 2(down) + 12(delta)

		Ech2RangeModel(const uint8_t* body, size_t len)
			: m_data(body), m_len(len), m_pos(4), m_range(0xFFFFFFFFu),
			m_counters(kCounterSlots), m_stretch(getStretchTable()) {
			uint32_t c = 0;
			for (size_t i = 0; i < 4; ++i) {
				uint8_t b = (i < m_len) ? m_data[i] : 0;
				c = (c << 8) | b;
			}
			m_code = c;
			for (auto& w : m_mixers) {
				w = { 21845, 21845, 21845, 0 };
			}
		}

		uint32_t decode(uint32_t p0) {
			uint32_t bound = (m_range >> 16) * p0;
			uint32_t r;
			if (m_code < bound) {
				m_range = bound;
				r = 0;
			}
			else {
				m_range -= bound;
				m_code -= bound;
				r = 1;
			}
			while (m_range < (1u << 24)) {
				uint8_t n = (m_pos < m_len) ? m_data[m_pos] : 0;
				++m_pos;
				m_range <<= 8;
				m_code = (m_code << 8) | n;
			}
			return r;
		}

		uint64_t readBits(int n) {
			uint64_t v = 0;
			for (int i = 0; i < n; ++i) {
				v = (v << 1) | decode(0x8000u);
			}
			return v;
		}

		uint64_t readUint() {
			uint32_t n = static_cast<uint32_t>(readBits(7));
			if (n > 64) throw std::runtime_error("Invalid ECH2 uint bit width");
			if (n <= 1) return n;
			return (1ULL << (n - 1)) | readBits(static_cast<int>(n - 1));
		}

		float readF32() {
			uint32_t bits = static_cast<uint32_t>(readFp(32, 6));
			float val = 0.f;
			std::memcpy(&val, &bits, sizeof(float));
			return val;
		}

		double readF64() {
			uint64_t bits = readFp(64, 7);
			double val = 0.0;
			std::memcpy(&val, &bits, sizeof(double));
			return val;
		}

		Counter& counterAtByteOffset(uint32_t byteOff) {
			size_t idx = static_cast<size_t>(byteOff >> 3);
			if (idx >= m_counters.size()) {
				throw std::runtime_error("ECH2 model offset out of range");
			}
			return m_counters[idx];
		}

		static void adapt(Counter& m, uint32_t bit, uint32_t limit) {
			int64_t d = (bit ? 0xFFFFFFFFLL : 0LL) - static_cast<int64_t>(m.prob);
			int64_t q = d / static_cast<int64_t>(m.count + 2); // 向零取整
			m.prob = static_cast<uint32_t>(static_cast<int64_t>(m.prob) + q);
			if (m.count < limit) ++m.count;
		}

		uint32_t mixed(uint32_t off0, uint32_t off1, uint32_t off2, size_t mixerIdx, int32_t rate) {
			Counter& m0 = counterAtByteOffset(off0);
			Counter& m1 = counterAtByteOffset(off1);
			Counter& m2 = counterAtByteOffset(off2);
			auto& w = m_mixers[mixerIdx];

			int32_t st0 = m_stretch[m0.prob >> 20];
			int32_t st1 = m_stretch[m1.prob >> 20];
			int32_t st2 = m_stretch[m2.prob >> 20];

			int64_t sum = static_cast<int64_t>(w[0]) * st0
				+ static_cast<int64_t>(w[1]) * st1
				+ static_cast<int64_t>(w[2]) * st2
				+ static_cast<int64_t>(w[3]) * 256;
			int32_t dot = static_cast<int32_t>(sum >> 16);
			int32_t pr = squash(dot);

			uint32_t bit = decode(65536u - static_cast<uint32_t>(pr) * 16u);
			int32_t err = ((static_cast<int32_t>(bit) << 12) - pr) * rate;

			auto updateWeight = [err](int32_t& wi, int32_t sti) {
				int32_t prod = static_cast<int32_t>(
					static_cast<uint32_t>(static_cast<int64_t>(err) * sti)
					);
				wi = static_cast<int32_t>(
					static_cast<uint32_t>(wi) + static_cast<uint32_t>(prod >> 10)
					);
				};
			updateWeight(w[0], st0);
			updateWeight(w[1], st1);
			updateWeight(w[2], st2);
			w[3] = static_cast<int32_t>(
				static_cast<uint32_t>(w[3]) + static_cast<uint32_t>(err >> 2)
				);

			adapt(m0, bit, 30u);
			adapt(m1, bit, 30u);
			adapt(m2, bit, 30u);
			return bit;
		}

	private:
		uint64_t readFp(int total, int lenBits) {
			uint32_t k = static_cast<uint32_t>(readBits(lenBits));
			if (k >= static_cast<uint32_t>(total)) {
				if (k > static_cast<uint32_t>(total)) {
					throw std::runtime_error("Invalid ECH2 float encoding");
				}
				return 0ULL;
			}
			uint64_t m = readBits(total - 1 - static_cast<int>(k));
			return ((m << 1) | 1ULL) << k;
		}

		const uint8_t* m_data;
		size_t m_len;
		size_t m_pos;
		uint32_t m_range;
		uint32_t m_code;
		std::vector<Counter> m_counters;
		std::array<std::array<int32_t, 4>, kMixerSlots> m_mixers{};
		const std::array<int16_t, 4096>& m_stretch;
	};

	void parseEch2V3ToV6(
		const uint8_t* body,
		size_t bodyLen,
		double& parsedFps,
		bool& updateFps,
		std::vector<FrameAction>& outActions
	) {
		Ech2RangeModel d(body, bodyLen);

		float tps = d.readF32();
		(void)d.readF32();  // endX
		(void)d.readF64();  // recordingSeconds
		(void)d.readUint(); // attempts
		uint64_t inputCount = d.readUint();

		if (std::isfinite(tps) && tps > 0.f) {
			parsedFps = static_cast<double>(tps);
			updateFps = true;
		}
		if (inputCount == 0) return;
		if (inputCount > 50'000'000ULL) {
			throw std::runtime_error("ECH2 input count exceeds safety limit");
		}

		std::vector<uint64_t> codes;
		codes.reserve(static_cast<size_t>(inputCount));
		std::vector<uint32_t> matchTable(1u << 18, 0u); // 2^18 项匹配表
		std::array<uint64_t, 16> lastDelta{};
		std::array<uint32_t, 6> state{};

		uint32_t matchLen = 0;
		uint32_t matchPtr = 0;
		uint32_t misses = 0;

		for (uint64_t idxInput = 0; idxInput < inputCount; ++idxInput) {
			uint32_t k1 = codes.empty() ? 0u : static_cast<uint32_t>(codes.back() & 15ULL);
			uint32_t k2 = (codes.size() > 1) ? static_cast<uint32_t>(codes[codes.size() - 2] & 15ULL) : 0u;
			uint64_t d1 = codes.empty() ? 0ULL : (codes.back() >> 4);

			bool hasCode = false;
			uint64_t code = 0;

			// 1) 匹配预测
			if (matchLen > 0 && matchPtr < codes.size()) {
				uint64_t pred = codes[matchPtr];
				uint32_t predD = static_cast<uint32_t>(std::min<uint64_t>(pred >> 4, 2ULL));
				uint32_t ctx = bucket(matchLen) * 48u + (std::min<uint32_t>(misses, 1u) + 2u * predD) * 8u;
				auto& cm = d.counterAtByteOffset(ctx);
				uint32_t p1Hi = std::max<uint32_t>(cm.prob, 65536u) >> 16;
				uint32_t hit = d.decode(65536u - p1Hi);
				Ech2RangeModel::adapt(cm, hit, 4000u);
				if (hit) {
					code = pred;
					hasCode = true;
					misses = 0;
				}
				else {
					++misses;
				}
			}

			if (!hasCode) {
				// 2) 按键组 0..5
				uint32_t h = ((state[4] * 3u + state[3]) * 3u + state[1]) * 3u + state[0];
				uint32_t set0 = 1920u + (k1 * 12u + k2) * 40u;
				uint32_t set1 = 7680u + k1 * 40u;
				uint32_t set2 = 8160u + (h * 12u + k1) * 40u;
				auto treeBit = [&](uint32_t slot) -> uint32_t {
					uint32_t off = slot * 8u;
					return d.mixed(set0 + off, set1 + off, set2 + off, slot, 2);
					};

				uint32_t b0 = treeBit(0);
				uint32_t group = treeBit(1u + b0) ? (b0 * 3u + 2u) : (b0 * 3u + treeBit(3u + b0));

				// 3) 按下/松开
				uint32_t hs = state[group];
				uint32_t same = (group == (k1 >> 1)) ? 1u : 0u;
				uint32_t c = (hs << 2) + ((k1 & 1u) << 1) + same;
				uint32_t d1Cap = static_cast<uint32_t>(std::min<uint64_t>(d1, 5ULL));
				uint32_t down = d.mixed(
					47120u + (c * 6u + d1Cap) * 8u,
					47696u + c * 8u,
					47792u + (bucket(d1) + (hs == 1u ? 40u : 0u)) * 8u,
					5u + same,
					2
				);

				// 4) 帧差位宽与尾数
				uint32_t q = same + 2u * down;
				uint32_t base0 = 48464u + q * 1648u * 8u;
				uint32_t base1 = 101200u + (bucket(lastDelta[down | (group << 1)]) + 40u * q) * 1648u * 8u;
				uint32_t base2 = 2210640u + (bucket(d1) + 40u * q) * 1648u * 8u;
				auto deltaBit = [&](uint32_t node, uint32_t j) -> uint32_t {
					uint32_t off = node * 8u;
					return d.mixed(base0 + off, base1 + off, base2 + off, 7u + q * 3u + j, 1);
					};

				uint32_t node = 1u;
				for (int i = 0; i < 6; ++i) {
					node = (node << 1) | deltaBit(node, 0u);
				}
				uint32_t nBits = node - 64u;
				if (nBits > 32u) {
					throw std::runtime_error("Invalid ECH2 frame delta bit width");
				}

				uint64_t delta = nBits;
				if (nBits >= 2u) {
					delta = 1ULL;
					uint32_t bitCount = nBits - 1u;
					for (uint32_t i = 0; i < bitCount; ++i) {
						uint32_t shift = (nBits - 2u) - i;
						uint32_t b = (i < 4u)
							? deltaBit(16u * nBits + 64u + static_cast<uint32_t>(delta), 1u)
							: deltaBit(32u * nBits + 592u + shift, 2u);
						delta = (delta << 1) | b;
					}
				}

				code = (delta << 4) | (static_cast<uint64_t>(group) << 1) | down;
			}

			// 5) 更新匹配状态与历史表
			if (matchLen > 0) {
				if (matchPtr < codes.size() && codes[matchPtr] == code) {
					++matchLen;
					++matchPtr;
				}
				else {
					matchLen = 0;
				}
			}

			codes.push_back(code);
			uint32_t grp = static_cast<uint32_t>((code >> 1) & 7ULL);
			if (grp < 6u) {
				state[grp] = 2u - static_cast<uint32_t>(code & 1ULL);
			}
			lastDelta[code & 15ULL] = code >> 4;

			size_t n = codes.size();
			if (n >= 4) {
				constexpr uint64_t kMul = 0x9E3779B97F4A7C15ULL;
				constexpr uint64_t kAdd = 0x632BE59BD9B4E019ULL;
				uint64_t hv = codes[n - 4] ^ 0x9517D2453DB37474ULL;
				hv = hv * kMul + kAdd;
				for (size_t i = n - 3; i < n; ++i) {
					hv = (hv ^ codes[i]) * kMul + kAdd;
				}
				uint32_t slot = static_cast<uint32_t>(hv >> 46);
				uint32_t cand = matchTable[slot];
				if (matchLen == 0 && cand > 0 && cand < n) {
					uint32_t maxL = std::min<uint32_t>(cand, 64u);
					uint32_t L = 0;
					while (L < maxL && codes[cand - 1 - L] == codes[n - 1 - L]) {
						++L;
					}
					if (L >= 4u) {
						matchLen = L;
						matchPtr = cand;
					}
				}
				matchTable[slot] = static_cast<uint32_t>(n);
			}
		}

		// 还原累计帧号并写入 FrameAction
		outActions.reserve(outActions.size() + codes.size());
		uint64_t curFrame = 0;
		for (uint64_t code : codes) {
			curFrame += (code >> 4);
			if (curFrame > static_cast<uint64_t>(std::numeric_limits<int>::max())) {
				throw std::runtime_error("ECH2 frame number exceeds 32-bit int limit");
			}
			uint32_t grp = static_cast<uint32_t>((code >> 1) & 7ULL);
			bool down = (code & 1ULL) != 0;
			bool p2 = (grp >= 3u);
			int button = static_cast<int>(grp % 3u) + 1; // 1=Jump, 2=Left, 3=Right
			outActions.push_back(makeEchoAction(static_cast<int>(curFrame), down, p2, button));
		}
	}

	// ==================== ECH2 / EC21 v7-v8 (Zstd) ====================

	class ByteReader {
	public:
		ByteReader(const uint8_t* data, size_t len) : m_data(data), m_len(len), m_pos(0) {}

		const uint8_t* take(size_t n) {
			if (n > m_len - m_pos) throw std::runtime_error("Unexpected EOF in ECH2 v7/v8 body");
			const uint8_t* p = m_data + m_pos;
			m_pos += n;
			return p;
		}

		uint8_t u8() { return take(1)[0]; }
		uint32_t u32() { return readU32LE(take(4)); }
		uint64_t u64() { return readU64LE(take(8)); }
		float f32() { return readF32LE(take(4)); }
		double f64() { return readF64LE(take(8)); }

		uint64_t leb() {
			uint64_t v = 0;
			unsigned int sh = 0;
			while (true) {
				uint8_t c = u8();
				v |= static_cast<uint64_t>(c & 0x7Fu) << sh;
				if (c < 0x80u) return v;
				sh += 7;
				if (sh > 63) throw std::runtime_error("LEB128 overflow in ECH2 v7/v8");
			}
		}

	private:
		const uint8_t* m_data;
		size_t m_len;
		size_t m_pos;
	};

	int decodeV7Button(uint8_t bits) {
		switch ((bits >> 2) & 3u) {
		case 1: return 2; // Left
		case 2: return 3; // Right
		default: return 1; // Jump
		}
	}

	std::vector<uint8_t> decompressZstd(const uint8_t* src, size_t srcLen) {
		constexpr size_t kMaxSize = 1u << 28; // 256 MiB
		unsigned long long contentSize = ZSTD_getFrameContentSize(src, srcLen);
		if (contentSize == ZSTD_CONTENTSIZE_ERROR) {
			throw std::runtime_error("Invalid Zstd frame in ECH2 v7/v8 file");
		}
		if (contentSize == ZSTD_CONTENTSIZE_UNKNOWN) {
			throw std::runtime_error("ECH2 v7/v8 Zstd frame missing content size");
		}
		if (contentSize > kMaxSize) {
			throw std::runtime_error("ECH2 v7/v8 decompressed size exceeds 256 MiB limit");
		}

		std::vector<uint8_t> out(static_cast<size_t>(contentSize));
		size_t res = ZSTD_decompress(out.data(), out.size(), src, srcLen);
		if (ZSTD_isError(res) || res != out.size()) {
			throw std::runtime_error("Failed to decompress ECH2 v7/v8 Zstd body");
		}
		return out;
	}

	void parseEch2V7ToV8(
		const uint8_t* body,
		size_t bodyLen,
		uint8_t flags,
		double& parsedFps,
		bool& updateFps,
		std::vector<FrameAction>& outActions
	) {
		std::vector<uint8_t> raw = decompressZstd(body, bodyLen);
		ByteReader r(raw.data(), raw.size());

		float tps = r.f32();
		(void)r.f32(); // endX
		(void)r.f64(); // recordingSeconds
		(void)r.leb(); // attempts

		if (std::isfinite(tps) && tps > 0.f) {
			parsedFps = static_cast<double>(tps);
			updateFps = true;
		}

		uint64_t rateChanges = r.leb();
		for (uint64_t i = 0; i < rateChanges; ++i) {
			(void)r.leb(); // frame delta
			(void)r.u32(); // tps xor
		}
		if (flags & 4u) (void)r.u64(); // seed
		if (flags & 2u) (void)r.leb(); // physics_21_steps
		(void)r.leb();                 // position_unrounding / substeps
		(void)r.leb();                 // object_hz
		for (int i = 0; i < 4; ++i) (void)r.leb(); // recorded_with

		struct PatternEvent {
			uint64_t delta;
			int button;
			bool p2;
			bool down;
			bool swift;
		};
		struct Pattern {
			uint64_t iterGap;
			std::vector<PatternEvent> events;
		};

		uint64_t patCount = r.leb();
		std::vector<Pattern> patterns;
		patterns.reserve(static_cast<size_t>(std::min<uint64_t>(patCount, 1'000'000ULL)));
		for (uint64_t i = 0; i < patCount; ++i) {
			uint64_t nEvents = r.leb();
			uint64_t gap = r.leb();
			Pattern pat;
			pat.iterGap = gap;
			pat.events.reserve(static_cast<size_t>(std::min<uint64_t>(nEvents, 1'000'000ULL)));
			for (uint64_t j = 0; j < nEvents; ++j) {
				uint64_t off = r.leb();
				uint8_t b = r.u8();
				pat.events.push_back({
					off,
					decodeV7Button(b),
					((b >> 1) & 1u) != 0,
					(b & 1u) != 0,
					(b & 16u) != 0
					});
			}
			patterns.push_back(std::move(pat));
		}

		uint64_t count = r.leb();
		int64_t frame = 0;
		constexpr size_t kMaxExpandedActions = 5'000'000u;

		auto pushChecked = [&](int64_t f, bool down, bool p2, int btn) {
			if (outActions.size() >= kMaxExpandedActions) {
				throw std::runtime_error("ECH2 expanded input count exceeds limit");
			}
			if (f < 0 || f > std::numeric_limits<int>::max()) {
				throw std::runtime_error("ECH2 frame number out of 32-bit range");
			}
			outActions.push_back(makeEchoAction(static_cast<int>(f), down, p2, btn));
			};

		for (uint64_t i = 0; i < count; ++i) {
			uint8_t kind = r.u8();
			uint64_t z = r.leb();
			int64_t delta = static_cast<int64_t>((z >> 1) ^ (~(z & 1ULL) + 1ULL));
			frame += delta;

			if (kind == 0) {
				uint8_t b = r.u8();
				pushChecked(frame, (b & 1u) != 0, ((b >> 1) & 1u) != 0, decodeV7Button(b));
			}
			else if (kind == 1) {
				uint8_t b = r.u8();
				uint64_t swiftCount = r.leb();
				bool p2 = ((b >> 1) & 1u) != 0;
				int btn = decodeV7Button(b);
				for (uint64_t s = 0; s < swiftCount; ++s) {
					pushChecked(frame, true, p2, btn);
					pushChecked(frame, false, p2, btn);
				}
			}
			else if (kind == 2) {
				uint64_t patIdx = r.leb();
				uint64_t repeat = r.leb();
				if (patIdx >= patterns.size()) {
					throw std::runtime_error("Invalid pattern index in ECH2 v7/v8");
				}
				const auto& pat = patterns[static_cast<size_t>(patIdx)];
				int64_t cur = frame;
				for (uint64_t rep = 0; rep < repeat; ++rep) {
					for (const auto& ev : pat.events) {
						cur += static_cast<int64_t>(ev.delta);
						if (ev.swift) {
							pushChecked(cur, true, ev.p2, ev.button);
							pushChecked(cur, false, ev.p2, ev.button);
						}
						else {
							pushChecked(cur, ev.down, ev.p2, ev.button);
						}
					}
					cur += static_cast<int64_t>(pat.iterGap);
				}
			}
			else {
				throw std::runtime_error("Unknown ECH2 v7/v8 record type: " + std::to_string(kind));
			}
		}
	}

	void parseEch2Container(
		const std::vector<uint8_t>& data,
		double& parsedFps,
		bool& updateFps,
		std::vector<FrameAction>& outActions
	) {
		if (data.size() == 4) return; // 空回放
		if (data.size() < 6) throw std::runtime_error("ECH2 file is too short");

		uint8_t ver = data[4];
		uint8_t flags = data[5];

		const uint8_t* bodyPtr = data.data() + 6;
		size_t bodyLen = data.size() - 6;

		// 剥离尾部可选的 ECSTART1 块
		if (ver >= 3 && bodyLen >= 12 &&
			std::memcmp(bodyPtr + bodyLen - 8, "ECSTART1", 8) == 0) {
			uint32_t tailLen = readU32LE(bodyPtr + bodyLen - 12);
			if (static_cast<size_t>(tailLen) <= bodyLen - 12) {
				bodyLen -= static_cast<size_t>(tailLen) + 12;
			}
		}

		if (ver >= 3 && ver <= 6) {
			parseEch2V3ToV6(bodyPtr, bodyLen, parsedFps, updateFps, outActions);
		}
		else if (ver == 7 || ver == 8) {
			parseEch2V7ToV8(bodyPtr, bodyLen, flags, parsedFps, updateFps, outActions);
		}
		else {
			throw std::runtime_error("Unsupported ECH2 version: " + std::to_string(ver));
		}
	}
}

namespace EchoParser {
	bool tryParseJson(
		matjson::Value const& root,
		double& parsedFps,
		bool& updateFps,
		std::vector<FrameAction>& outActions
	) {
		if (!root.isObject()) return false;

		// Echo 新版 JSON
		if (root.contains("inputs") && root["inputs"].isArray() && root.contains("fps")) {
			double fpsVal = root["fps"].asDouble().unwrapOr(0.0);
			if (std::isfinite(fpsVal) && fpsVal > 0.0) {
				parsedFps = std::round(fpsVal);
				updateFps = true;
			}

			if (auto arrRes = root["inputs"].asArray()) {
				for (auto const& item : arrRes.unwrap()) {
					if (!item.isObject() || !item.contains("frame") || !item.contains("holding")) continue;
					int frame = static_cast<int>(item["frame"].asInt().unwrapOr(0));
					bool hold = item["holding"].asBool().unwrapOr(false);
					bool p2 = item.contains("player_2") ? item["player_2"].asBool().unwrapOr(false) : false;
					outActions.push_back(makeEchoAction(frame, hold, p2));
				}
			}
			return true;
		}

		// Echo 旧版 JSON
		if (root.contains("Echo Replay") && root["Echo Replay"].isArray() && root.contains("FPS")) {
			double fpsVal = root["FPS"].asDouble().unwrapOr(0.0);
			if (std::isfinite(fpsVal) && fpsVal > 0.0) {
				parsedFps = std::round(fpsVal);
				updateFps = true;
			}
			int startFrame = root.contains("Starting Frame")
				? static_cast<int>(root["Starting Frame"].asInt().unwrapOr(0))
				: 0;

			if (auto arrRes = root["Echo Replay"].asArray()) {
				for (auto const& item : arrRes.unwrap()) {
					if (!item.isObject() || !item.contains("Frame")) continue;
					int frame = static_cast<int>(item["Frame"].asInt().unwrapOr(0)) + startFrame;
					bool hold = item["Hold"].asBool().unwrapOr(false);
					bool p2 = item["Player 2"].asBool().unwrapOr(false);
					outActions.push_back(makeEchoAction(frame, hold, p2));
				}
			}
			return true;
		}

		return false;
	}

	void parseFile(
		const std::filesystem::path& path,
		double& parsedFps,
		bool& updateFps,
		std::vector<FrameAction>& outActions
	) {
		std::ifstream f(path.string(), std::ios::binary);
		if (!f) throw std::runtime_error("Cannot open .echo file");

		f.seekg(0, std::ios::end);
		auto endPos = f.tellg();
		if (endPos <= 0) throw std::runtime_error("Empty Echo file");
		size_t fileSize = static_cast<size_t>(endPos);
		f.seekg(0, std::ios::beg);

		std::vector<uint8_t> data(fileSize);
		if (!f.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(fileSize))) {
			throw std::runtime_error("Failed to read .echo file");
		}

		// 1. ECH2 / EC21 新版 Echo 二进制格式 (v3-v8)
		if (fileSize >= 4 &&
			(std::memcmp(data.data(), "ECH2", 4) == 0 || std::memcmp(data.data(), "EC21", 4) == 0)) {
			parseEch2Container(data, parsedFps, updateFps, outActions);
			return;
		}

		// 2. 旧版 META 二进制格式
		if (fileSize >= 48 && std::memcmp(data.data(), "META", 4) == 0) {
			static constexpr uint8_t kFullHeader[4] = { 0x44, 0x42, 0x47, 0x00 }; // "DBG\0"
			size_t actionSize = (std::memcmp(data.data() + 4, kFullHeader, 4) == 0) ? 34 : 6;

			float fpsF = readF32LE(data.data() + 24);
			if (std::isfinite(fpsF) && fpsF > 0.f) {
				parsedFps = static_cast<double>(fpsF);
				updateFps = true;
			}

			size_t clicksLen = (fileSize - 48) / actionSize;
			outActions.reserve(outActions.size() + clicksLen);

			for (size_t i = 0; i < clicksLen; ++i) {
				const uint8_t* row = data.data() + 48 + i * actionSize;
				uint32_t frame = readU32LE(row);
				bool down = (row[4] != 0);
				bool p2 = (row[5] != 0);
				outActions.push_back(makeEchoAction(static_cast<int>(frame), down, p2));
			}
			return;
		}

		// 3. Echo 新/旧版 JSON 格式
		std::string content(reinterpret_cast<const char*>(data.data()), data.size());
		auto parsed = matjson::parse(content);
		if (!parsed.isOk() || !tryParseJson(parsed.unwrap(), parsedFps, updateFps, outActions)) {
			throw std::runtime_error("Invalid Echo replay file");
		}
	}
}