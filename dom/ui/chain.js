// chain.js — several pops in one breath are a chain. Pure: tested in dom/test/.

// Two pops this close (seconds) belong together.
export const CHAIN_GAP = 0.3;
// From this many on it is worth saying.
export const CHAIN_MIN = 3;

export class PopChain {
  count = 0;
  points = 0;
  #last = -Infinity;

  // One pop at `time` (seconds). Returns { count, points } once it is a chain,
  // null while it is not.
  add(time, points) {
    if (time - this.#last > CHAIN_GAP) {
      this.count = 0;
      this.points = 0;
    }
    this.#last = time;
    this.count += 1;
    this.points += points;
    return this.count >= CHAIN_MIN ? { count: this.count, points: this.points } : null;
  }

  reset() {
    this.count = 0;
    this.points = 0;
    this.#last = -Infinity;
  }
}
