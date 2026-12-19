"use client";
// One canvas drawn from a requestAnimationFrame loop. It reads the engine store directly, so frames never
// cause a React render. It redraws only when a new frame arrived (or the size changed).
import { useEffect, useRef } from "react";
import { EngineStore } from "@/lib/engine";
import { readTheme, type Theme } from "@/lib/draw";

type DrawFn = (ctx: CanvasRenderingContext2D, w: number, h: number, s: EngineStore, th: Theme) => void;

export function CanvasPanel({ store, draw, label }: { store: EngineStore; draw: DrawFn; label: string }) {
  const ref = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const canvas = ref.current!;
    const ctx = canvas.getContext("2d")!;
    let raf = 0;
    let w = 0, h = 0, dpr = 1;
    let drawnFrames = -1, dirty = true;
    let theme = readTheme();

    const resize = () => {
      const r = canvas.getBoundingClientRect();
      dpr = window.devicePixelRatio || 1;
      w = Math.max(1, Math.floor(r.width));
      h = Math.max(1, Math.floor(r.height));
      canvas.width = Math.floor(w * dpr);
      canvas.height = Math.floor(h * dpr);
      dirty = true;
    };
    const ro = new ResizeObserver(resize);
    ro.observe(canvas);
    resize();

    const mq = window.matchMedia("(prefers-color-scheme: light)");
    const onTheme = () => {
      theme = readTheme();
      dirty = true;
    };
    mq.addEventListener("change", onTheme);

    const loop = () => {
      raf = requestAnimationFrame(loop);
      if (!dirty && drawnFrames === store.frames) return;
      drawnFrames = store.frames;
      dirty = false;
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.clearRect(0, 0, w, h);
      ctx.fillStyle = theme.panel;
      ctx.fillRect(0, 0, w, h);
      draw(ctx, w, h, store, theme);
    };
    raf = requestAnimationFrame(loop);
    return () => {
      cancelAnimationFrame(raf);
      ro.disconnect();
      mq.removeEventListener("change", onTheme);
    };
  }, [store, draw]);

  return <canvas ref={ref} role="img" aria-label={label} />;
}
