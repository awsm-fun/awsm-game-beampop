// progress.js — how full the loading line is. Pure: tested in dom/test/.
//
// Nobody knows how many steps a start has, so each one closes a part of what
// is left. The download's bytes are known, and count for nearly half.

const STEP = 0.16;
const DOWNLOAD_SHARE = 0.45;

export class LoadingProgress {
  #left = 1;
  #download = null;
  #shown = 0;

  // One more thing done.
  step() {
    this.#left *= 1 - STEP;
    return this.value;
  }

  // Bytes so far; `stopped`: no more news from this download.
  download(loaded, total, stopped = false) {
    if (stopped) this.#download = null;
    else if (total > 0) this.#download = Math.min(loaded / total, 1);
    return this.value;
  }

  // 0..0.96: the rest is for the first picture. Never goes back.
  get value() {
    const steps = 1 - this.#left;
    const value =
      this.#download === null ? steps : steps * (1 - DOWNLOAD_SHARE) + this.#download * DOWNLOAD_SHARE;
    this.#shown = Math.max(this.#shown, value * 0.96);
    return this.#shown;
  }
}
