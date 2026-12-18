import { uiSpec, type ThemeSpec } from '../generated/uiSpec';

export interface ThemeColors {
  id: string;
  name: string;
  bg0: string;
  bg1: string;
  accent: string;
  accent2: string;
  text: string;
  muted: string;
  track: string;
  success: string;
  warning: string;
  danger: string;
}

export const themes: ThemeColors[] = uiSpec.themes.map((t) => ({ ...t }));

export function getTheme(id: string): ThemeColors {
  return themes.find((t) => t.id === id) ?? themes[0];
}

export function resolveTheme(id: string, accentOverride?: string): ThemeColors {
  const base = getTheme(id);
  if (accentOverride && /^#[0-9a-fA-F]{6}$/.test(accentOverride)) {
    return { ...base, accent: accentOverride.toUpperCase(), success: base.success };
  }
  return base;
}

export function hexToRgb(hex: string): [number, number, number] {
  const v = hex.replace('#', '');
  const full = v.length === 3 ? v.split('').map((c) => c + c).join('') : v;
  const n = parseInt(full, 16);
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}

export function rgba(hex: string, alpha: number): string {
  const [r, g, b] = hexToRgb(hex);
  return `rgba(${r}, ${g}, ${b}, ${alpha})`;
}

export const accentPresets = [
  '#2BD1A7',
  '#22D3EE',
  '#A78BFA',
  '#F472B6',
  '#FB923C',
  '#FACC15',
  '#34D399',
  '#F4F4F5',
];

export const defaultSpecTheme = uiSpec.defaultTheme as string;
export type { ThemeSpec };
