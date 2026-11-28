#pragma once

#include <stdint.h>

namespace mishmesh::mathgame {

// Mixed practice from faroit/gehirnjogging src/game-core.js (7cf64fc).
enum Bank : uint8_t { SmallAdd, SmallSub, SmallMul, LargeAdd, LargeSub };
constexpr int RoundSize = 20;
constexpr uint32_t PenaltyMs = 5000;

struct Problem {
  uint8_t a, b;
  Bank bank;
  char op() const { return bank == SmallMul ? 'x' : bank == SmallSub || bank == LargeSub ? '-' : '+'; }
  int answer() const {
    switch (op()) {
      case 'x': return a * b;
      case '-': return a - b;
      default: return a + b;
    }
  }
};

// Mulberry32, with the same integer rounding as floor(random() * range) in JS.
constexpr uint32_t RandomStep = 0x6d2b79f5;
inline unsigned randomIndex(uint32_t state, unsigned range) {
  uint32_t value = (state ^ (state >> 15)) * (state | 1);
  value ^= value + (value ^ (value >> 7)) * (value | 61);
  return (uint64_t(value ^ (value >> 14)) * range) >> 32;
}

// Resolve an index in the original row-major exercise bank without storing it.
inline Problem problemAt(Bank bank, unsigned index) {
  const int first = bank >= LargeAdd ? 10 : 0;
  for (int a = first;; ++a) {
    int last;
    switch (bank) {
      case SmallSub: last = a; break;
      case SmallMul: last = a == 10 ? 9 : 10; break;
      case LargeAdd: last = 99 - a; break;
      case LargeSub: last = a; break;
      default: last = 10; break;
    }
    const unsigned width = last - first + 1;
    if (index < width) return {uint8_t(a), uint8_t(first + index), bank};
    index -= width;
  }
}

inline void createRound(uint32_t state, Problem (&round)[RoundSize]) {
  static constexpr uint16_t bankSizes[] = {121, 66, 120, 3240, 4095};
  int written = 0;
  for (unsigned bank = 0; bank < 5; ++bank) {
    uint16_t positions[] = {0, 1, 2, 3};
    // Trace the selected positions backward through Fisher-Yates. Mulberry32's
    // additive state lets us replay the swaps in reverse without storing them.
    state += (bankSizes[bank] - 1) * RandomStep;
    uint32_t reverseState = state;
    for (unsigned i = 1; i < bankSizes[bank]; ++i, reverseState -= RandomStep) {
      const unsigned j = randomIndex(reverseState, i + 1);
      for (auto& position : positions) {
        if (position == i) position = j;
        else if (position == j) position = i;
      }
    }
    for (const auto position : positions) round[written++] = problemAt(Bank(bank), position);
  }
  for (int i = RoundSize - 1; i > 0; --i) {
    const unsigned j = randomIndex(state += RandomStep, i + 1);
    const Problem tmp = round[i];
    round[i] = round[j];
    round[j] = tmp;
  }
}

}  // namespace mishmesh::mathgame
