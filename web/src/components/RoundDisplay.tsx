import { useEffect, useRef, useState } from 'react';
import { drawRoundDisplay, onDisplayLogoReady } from './drawDisplay';
import type { ScreenModel } from '../lib/types';
import type { ThemeColors } from '../lib/themes';

interface RoundDisplayProps {
  model: ScreenModel;
  theme: ThemeColors;
  /** CSS pixel size of the square display. */
  size?: number;
  /** Animation frame rate cap (mini previews use a lower rate). */
  fps?: number;
  gifSrc?: string | null;
  /** Native GIF dimensions so smaller GIFs are not stretched (device draws 1:1). */
  gifDims?: { w: number; h: number } | null;
  /** Print-job preview thumbnail (device: /api/thumbnail.png?rev=N), drawn dimmed behind the ring. */
  thumbSrc?: string | null;
  /** Latest live-camera still (device: /api/camera.jpg?rev=N), alternated with the preview. */
  camSrc?: string | null;
  className?: string;
  title?: string;
}

/**
 * Renders the 240x240 round display in a canvas, mirroring the LVGL UI of the
 * firmware. If a custom GIF reaction is currently shown, the GIF is overlaid
 * on a black display background just like on the device.
 */
export function RoundDisplay({ model, theme, size = 280, fps = 30, gifSrc, gifDims, thumbSrc, camSrc, className, title }: RoundDisplayProps) {
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const modelRef = useRef(model);
  const themeRef = useRef(theme);
  const gifRef = useRef<string | null>(null);
  const thumbRef = useRef<HTMLImageElement | null>(null);
  const camRef = useRef<HTMLImageElement | null>(null);
  const [fontsReady, setFontsReady] = useState(false);
  const [gifError, setGifError] = useState(false);
  const [thumbTick, setThumbTick] = useState(0);
  const [camTick, setCamTick] = useState(0);

  modelRef.current = model;
  themeRef.current = theme;

  const showGif = Boolean(gifSrc && model.gif && !gifError);
  gifRef.current = showGif ? gifSrc ?? null : null;

  useEffect(() => {
    setGifError(false);
  }, [gifSrc]);

  useEffect(() => {
    onDisplayLogoReady(() => setFontsReady((v) => !v));
  }, []);

  useEffect(() => {
    if (!thumbSrc) {
      thumbRef.current = null;
      setThumbTick((v) => v + 1);
      return;
    }
    let alive = true;
    const img = new Image();
    img.onload = () => {
      if (!alive) return;
      thumbRef.current = img;
      setThumbTick((v) => v + 1);
    };
    img.onerror = () => {
      if (!alive) return;
      thumbRef.current = null;
      setThumbTick((v) => v + 1);
    };
    img.src = thumbSrc;
    return () => {
      alive = false;
    };
  }, [thumbSrc]);

  useEffect(() => {
    if (!camSrc) {
      camRef.current = null;
      setCamTick((v) => v + 1);
      return;
    }
    let alive = true;
    const img = new Image();
    img.onload = () => {
      if (!alive) return;
      camRef.current = img;
      setCamTick((v) => v + 1);
    };
    img.onerror = () => {
      if (!alive) return;
      // keep the previous camera frame on transient load errors
      setCamTick((v) => v + 1);
    };
    img.src = camSrc;
    return () => {
      alive = false;
    };
  }, [camSrc]);

  useEffect(() => {
    let alive = true;
    const fonts = (document as Document & { fonts?: FontFaceSet }).fonts;
    if (fonts?.load) {
      Promise.all([fonts.load('600 44px Poppins'), fonts.load('600 12px Poppins'), fonts.load('500 12px Poppins')])
        .then(() => alive && setFontsReady(true))
        .catch(() => alive && setFontsReady(true));
    } else {
      setFontsReady(true);
    }
    return () => {
      alive = false;
    };
  }, []);

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    const dpr = Math.min(window.devicePixelRatio || 1, 2.5);
    const px = Math.max(1, Math.round(size * dpr));
    canvas.width = px;
    canvas.height = px;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;
    const scale = px / 240;
    let raf = 0;
    let last = 0;
    let stopped = false;

    const frame = (ts: number) => {
      if (stopped) return;
      raf = requestAnimationFrame(frame);
      if (ts - last < 1000 / fps) return;
      last = ts;
      ctx.setTransform(scale, 0, 0, scale, 0, 0);
      if (gifRef.current) {
        ctx.clearRect(0, 0, 240, 240);
        ctx.fillStyle = '#000';
        ctx.beginPath();
        ctx.arc(120, 120, 120, 0, Math.PI * 2);
        ctx.fill();
      } else {
        drawRoundDisplay(ctx, modelRef.current, themeRef.current, performance.now(), thumbRef.current, camRef.current);
      }
    };
    raf = requestAnimationFrame(frame);
    return () => {
      stopped = true;
      cancelAnimationFrame(raf);
    };
  }, [size, fps, fontsReady, thumbTick, camTick]);

  const gifStyle =
    gifDims && gifDims.w > 0 && gifDims.h > 0
      ? { width: `${Math.min(100, (gifDims.w / 240) * 100)}%`, height: `${Math.min(100, (gifDims.h / 240) * 100)}%`, objectFit: 'contain' as const }
      : undefined;

  return (
    <div
      className={`round-display ${className ?? ''}`}
      style={{ width: size, height: size }}
      title={title}
      data-state={model.state}
      data-gif={showGif ? 'true' : 'false'}
    >
      <canvas ref={canvasRef} style={{ width: '100%', height: '100%' }} aria-label={`Display: ${model.status || model.state}`} />
      {showGif && <img className="round-gif" src={gifSrc ?? undefined} alt="" style={gifStyle} onError={() => setGifError(true)} draggable={false} />}
      <div className="round-glass" aria-hidden="true" />
    </div>
  );
}
