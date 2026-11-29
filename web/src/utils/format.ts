// Small text helpers.
import { NOISE_LOUD_FROM, NOISE_QUIET_BELOW } from '../config/constants';

export function initials(name: string): string {
  return name
    .split(/\s+/)
    .filter(Boolean)
    .slice(0, 2)
    .map((w) => w[0]!.toUpperCase())
    .join('');
}

export type NoiseWord = 'quiet' | 'normal' | 'loud';

export function noiseWord(noise: number | null | undefined): NoiseWord | null {
  if (noise === null || noise === undefined) return null;
  if (noise < NOISE_QUIET_BELOW) return 'quiet';
  if (noise >= NOISE_LOUD_FROM) return 'loud';
  return 'normal';
}

export function signed(n: number): string {
  return n > 0 ? `+${n}` : String(n);
}
