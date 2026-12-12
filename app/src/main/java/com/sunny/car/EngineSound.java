package com.sunny.car;
import android.app.Activity;
import android.content.res.AssetManager;
import android.graphics.Color;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import android.os.Handler;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.LinearGradient;
import android.graphics.Matrix;
import android.graphics.RadialGradient;
import android.graphics.SweepGradient;
import android.graphics.BitmapShader;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.drawable.GradientDrawable;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import android.widget.FrameLayout;
import java.nio.ByteBuffer;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

    class EngineSound implements Runnable {
        volatile float master = 0.8f, eng = 1f, skid = 0.8f, brake = 0.8f; volatile boolean run; volatile int gen; Thread th; android.content.res.AssetManager am;
        static final float MAIN_REF = 3500f, IDLE_REF = 1300f;
        void start() { if (run) return; run = true; final int my = ++gen; th = new Thread(new Runnable() { public void run() { EngineSound.this.run(my); } }, "engine-sound"); th.setDaemon(true); th.start(); }
        volatile AudioTrack cur;
        void stop() { run = false; gen++; th = null; final AudioTrack t = cur; if (t != null) { try { t.setVolume(0f); t.pause(); t.flush(); } catch (Throwable e) { } } }   // silence at once: the queued audio is dropped now, not after the thread notices
        static float[] load(android.content.res.AssetManager am, String name) {
            try {
                java.io.InputStream in = am.open(name); java.io.ByteArrayOutputStream o = new java.io.ByteArrayOutputStream(); byte[] b = new byte[16384]; int n;
                while ((n = in.read(b)) > 0) o.write(b, 0, n); in.close();
                final byte[] d = o.toByteArray(); final float[] f = new float[d.length / 2];
                for (int i = 0; i < f.length; i++) f[i] = (short) ((d[2 * i] & 255) | (d[2 * i + 1] << 8)) / 32768f;
                return f;
            } catch (Throwable t) { return null; }
        }
        public void run() { }
        void run(final int my) {
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_AUDIO);
            final int sr = 22050; AudioTrack at;
            final float[] mainL = load(am, "eng_main.pcm"), idleL = load(am, "eng_idle.pcm"), driftL = load(am, "drift_loop.pcm");   // driftL: the real drift / tyre-screech recording (6 s seamless loop); null = synthesized squeal only
            if (mainL == null || idleL == null) { if (my == gen) run = false; return; }
            if (!run || my != gen) return;
            try {
                final int minB = AudioTrack.getMinBufferSize(sr, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
                at = new AudioTrack.Builder()
                    .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
                    .setAudioFormat(new AudioFormat.Builder().setEncoding(AudioFormat.ENCODING_PCM_16BIT).setSampleRate(sr).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
                    .setBufferSizeInBytes(Math.max(minB, 4096)).setTransferMode(AudioTrack.MODE_STREAM).build();
                at.play(); cur = at;
            } catch (Throwable t) { if (my == gen) run = false; return; }
            final short[] buf = new short[512]; final float[] st = new float[14]; float popE = 0, popLast = 0, popLp = 0;
            double pm = 0, pi = 0; float cI = 1, cM = 0, rpm = 900, thr = 0, sk = 0, wind = 0, wt = 0, lp = 0, l1 = 0, l2 = 0, w1 = 0, w2 = 0, gx = 0, gy = 0, chop = 1, eg = 0; int seed = 12345, tick = 0;
            // v323 tyre squeal / scrub / gravel synthesis state
            double dp = 0; float dgS = 0; double ph1 = 0, ph2 = 0, ph3 = 0; float brk = 0, bsq = 0, bsqE = 0, bb1 = 0, bb2 = 0, bgr = 0, ab = 0, abE = 0, bjd = 0, spkS = 0; double bph = 0, abph = 0, jph = 0; float skF = 0, skS = 0, wob = 0, wobN = 0, amd = 0, amdN = 0, sv1 = 0, sv2 = 0, rum = 0, grv = 0, gate = 0, gnoise = 0, dr = 0, lo = 0, we = 0, ch = 0; int amT = 0;
            final double LN1 = Math.log(1400), LN2 = Math.log(2800);
            while (run && my == gen) {
                MainActivity.nSound(st); final float rT = st[0], tT = st[1], sT = st[2], kmh = st[3], limT = st[7], wtT = st[8], drT = st[9], loT = st[10], weT = st[11], bkT = st[4], absT = st[12];
                if (st[13] != popLast) { popLast = st[13]; popE = 1f; }   // backfire pop from the physics
                final float windT = Math.min(kmh / 115f, 1f) * 0.10f;
                final float egT = (Math.abs(kmh) > 1.5f || tT > 0.05f) ? 1f : 0f;   // car stopped and no throttle: the engine goes completely silent
                {   // the idle / main cross-fade only needs updating once per buffer (23 ms), not per sample: no log / sin / cos in the inner loop
                    final double x = Math.min(Math.max((Math.log(Math.max(rpm, 1f)) - LN1) / (LN2 - LN1), 0), 1);
                    cI = (float) Math.cos(x * Math.PI / 2); cM = (float) Math.sin(x * Math.PI / 2);
                }
                for (int i = 0; i < buf.length; i++) {
                    rpm += (rT - rpm) * 0.0016f; thr += (tT - thr) * 0.0016f; sk += (sT - sk) * 0.0016f; wind += (windT - wind) * 0.0004f; wt += (wtT - wt) * 0.0025f; eg += (egT - eg) * 0.0006f;
                    // re-pitched loops (linear interpolation) cross-faded by log rpm
                    pm += Math.min(Math.max(rpm / MAIN_REF, 0.3f), 2.6f); if (pm >= mainL.length) pm -= mainL.length;
                    pi += Math.min(Math.max(rpm / IDLE_REF, 0.5f), 2.2f); if (pi >= idleL.length) pi -= idleL.length;
                    final int m0 = (int) pm, m1 = m0 + 1 < mainL.length ? m0 + 1 : 0, i0 = (int) pi, i1 = i0 + 1 < idleL.length ? i0 + 1 : 0;
                    final float sm = mainL[m0] + (mainL[m1] - mainL[m0]) * (float) (pm - m0), si = idleL[i0] + (idleL[i1] - idleL[i0]) * (float) (pi - i0);
                    float s = si * cI + sm * cM;
                    lp += (s - lp) * Math.min(1f, (3000f + rpm * 0.6f + thr * 7000f) * (5.5f / 22050f));           // brighter on throttle, duller off throttle
                    if ((++tick & 511) == 0) chop = ((limT > 0.5f || rpm > 6850) && thr > 0.5f && ((System.nanoTime() / 55000000L) & 1) == 1) ? 0.3f : 1f;   // rev limiter chop
                    final float gain = (0.34f + thr * 0.66f) * (0.75f + 0.25f * rpm / 7000f) * 1.25f * 0.45f;
                    seed = seed * 1664525 + 1013904223; final float n = ((seed >>> 8) / 8388608f) - 1f;
                    l1 += (n - l1) * 0.35f; l2 += (l1 - l2) * 0.35f;                                             // band-passed noise = tyre squeal
                    w1 += (n - w1) * 0.12f; w2 += (w1 - w2) * 0.12f;                                              // low rumble = wind
                    // ---- v323 realistic tyre noise: stick-slip squeal (3 detuned resonances, chirps on break-away, chatter), rubber scrub + roar, gravel crunch ----
                    skF += (sT - skF) * (sT > skF ? 0.0030f : 0.0007f); skS += (skF - skS) * 0.0004f; dr += (drT - dr) * 0.0015f; lo += (loT - lo) * 0.0008f; we += (weT - we) * 0.0008f;
                    float tyre = 0f;
                    if (skF > 0.005f) {
                        if ((tick & 63) == 0) { wobN = n; amdN = n; }                                                 // slow random drift of pitch + irregular grip chatter
                        wob += (wobN - wob) * 0.0009f; amd += (amdN - amd) * 0.012f;
                        final float chirp = Math.max(0f, skF - skS) * 1.6f;                                            // break-away: pitch starts high and falls as the slide settles
                        final float spK = Math.min(Math.abs(kmh) / 140f, 1f);
                        final double f0 = (700f + 420f * Math.min(1f, skF) + 260f * spK + 80f * dr) * (1f + 0.035f * wob + 0.22f * chirp) * (1f - 0.12f * we);
                        ph1 += f0 * 6.283185307 / 22050.0; ph2 += f0 * 1.503 * 6.283185307 / 22050.0; ph3 += f0 * 2.012 * 6.283185307 / 22050.0;
                        if (ph1 > 6.283185307) ph1 -= 6.283185307; if (ph2 > 6.283185307) ph2 -= 6.283185307; if (ph3 > 6.283185307) ph3 -= 6.283185307;
                        final float chat = 0.72f + 0.28f * (float) Math.sin((tick * 0.0021f) * (1f + 3f * skF)) + 0.30f * amd;      // stick-slip amplitude flutter
                        float tone = (float) Math.sin(ph1) + 0.55f * (float) Math.sin(ph2) + 0.35f * (float) Math.sin(ph3);
                        tone = tone / (1f + Math.abs(tone) * 1.4f);                                                    // harsh, harmonically rich squeal
                        final float edge = Math.min(1f, Math.max(0f, (skF - 0.12f) / 0.38f)); final float toneG = edge * edge * (3f - 2f * edge) * (1f - 0.40f * Math.min(1f, Math.max(0f, (skF - 0.75f) / 0.25f)));
                        // scrub: noise band-passed around 2.2 kHz (state-variable filter) + low rubber roar
                        sv2 += 0.33f * sv1; final float hp = n - sv2 - 0.55f * sv1; sv1 += 0.33f * hp;
                        rum += (n - rum) * 0.035f;
                        final float scrub = (float) Math.pow(Math.min(1f, skF), 1.3) * (0.4f + 0.6f * spK);
                        // loose ground: sparse gravel / dirt pops through a gate instead of a clean squeal
                        if ((tick & 31) == 0) gate = (n > 0.35f) ? 1f : 0f; grv += (gate - grv) * 0.08f; gnoise += (n - gnoise) * 0.22f;
                        final float loose = Math.min(1f, lo * 1.15f);
                        final float sq = toneG * chat * (1f - 0.88f * loose) * (1f - 0.35f * we);
                        tyre = sq * tone * 1.05f + hp * scrub * (0.55f - 0.15f * loose + 0.25f * we) + rum * scrub * 0.9f * (0.5f + 0.5f * spK) + gnoise * grv * scrub * loose * 1.6f;
                        if (driftL != null) {   // real recording of a car drifting: loops while the tyres slide; volume follows the slide, pitch follows speed + slide; the synth keeps only the gravel + a little scrub
                            final float dgT = (float) Math.pow(Math.min(1f, Math.max(0f, (skF - 0.05f) / 0.55f)), 0.75) * (1f - 0.85f * loose) * (1f - 0.25f * we);
                            dgS += (dgT - dgS) * 0.0012f;                                                              // ~40 ms fade in / out, no clicks
                            dp += (0.92f + 0.22f * spK + 0.10f * Math.min(1f, skF)); if (dp >= driftL.length) dp -= driftL.length;
                            final int d0 = (int) dp, d1 = d0 + 1 < driftL.length ? d0 + 1 : 0; final float ds = driftL[d0] + (driftL[d1] - driftL[d0]) * (float) (dp - d0);
                            tyre = ds * dgS * 1.45f + (tyre - sq * tone * 1.05f) * (0.30f + 0.70f * loose) ;
                        }
                    }
                    // ---- v323 realistic brakes: pad-on-disc rub (band noise), low groan + judder at the wheel's rotation rate, high disc squeal at low speed (comes and goes, stops with the car), ABS pedal pulses ----
                    brk += (bkT - brk) * (bkT > brk ? 0.0040f : 0.0012f); ab += (absT - ab) * 0.003f;
                    float brakeS = 0f;
                    if (brk > 0.01f || ab > 0.01f) {
                        final float spd = Math.abs(kmh), moving = Math.min(1f, Math.max(0f, (spd - 1.5f) / 5f));       // pads only make noise while the disc turns
                        final float low = 1f - Math.min(1f, spd / 60f);
                        bb1 += (n - bb1) * 0.18f; bb2 += ((n - bb1) - bb2) * 0.5f; bgr += (n - bgr) * 0.02f;
                        final float press = brk * brk * (3f - 2f * brk) ;
                        final float pad = bb2 * press * moving * (0.35f + 0.65f * low) * 0.9f;                          // rub / grind, louder at low speed
                        jph += (spd / 3.6f) / 2.07f * 6.2831853 / 22050.0; if (jph > 6.2831853) jph -= 6.2831853;      // wheel rotation (R ~ 0.33 m)
                        final float judder = 1f + 0.35f * (float) Math.sin(jph) * Math.min(1f, spd / 40f);              // disc run-out: a faint pulse once per wheel turn
                        final float groan = bgr * press * moving * (0.5f + 0.5f * Math.min(1f, spd / 50f)) * 3.2f * judder;   // low rotor rumble
                        // squeal: slow random events, only with light-to-medium pedal at low speed, glides down as the car slows
                        if ((tick & 1023) == 0) bsq = (n > 0.1f && brk > 0.12f && brk < 0.75f && spd < 38f && spd > 4f) ? 1f : 0f;
                        bsqE += (bsq - bsqE) * (bsq > bsqE ? 0.0009f : 0.0004f);
                        final float stopCut = Math.min(1f, Math.max(0f, (spd - 3.0f) / 3.0f));
                        final double fq = (3400.0 + 900.0 * Math.min(1f, spd / 35f)) * (1.0 + 0.004 * (bb1 * 8f));
                        bph += fq * 6.2831853 / 22050.0; if (bph > 6.2831853) bph -= 6.2831853;
                        final float sqT = ((float) Math.sin(bph) + 0.25f * (float) Math.sin(bph * 2.0 + 0.7)) * bsqE * stopCut * Math.min(1f, brk * 3f) * 0.32f * (1f - 0.5f * we);
                        // ABS: the pedal pulses ~14 Hz: dull thumps + chatter
                        abph += 14.0 * 6.2831853 / 22050.0; if (abph > 6.2831853) abph -= 6.2831853;
                        final float pulse = Math.max(0f, (float) Math.sin(abph)); final float absN = (bgr * 3.5f + bb2 * 0.6f) * pulse * pulse * ab * 1.4f * Math.min(1f, spd / 15f);
                        brakeS = 0f;   // braking now uses the drift / tyre sound (same sound as drifting); the separate pad / disc noise is off
                    }
                    float pop = 0f;
                    if (popE > 0.003f) { popLp += (n - popLp) * 0.22f; pop = (popLp * 1.5f + n * 0.5f) * popE * popE; popE *= 0.9962f; }   // short noise bang, ~40 ms
                    float out = (lp * gain * chop * eng * eg + pop * eng * 0.9f + tyre * skid + brakeS * brake + w2 * wind * 2.2f + ((n - w1) * 0.30f + (l1 - l2) * 0.9f + w2 * 0.6f) * wt * 0.55f) * master;   // + the hiss / rush of water thrown by the tyres in a puddle
                    out = out / (1f + Math.abs(out) * 0.6f);                                                      // soft clip
                    buf[i] = (short) (out * 30000f);
                }
                if (at.write(buf, 0, buf.length) < 0) break;
            }
            if (cur == at) cur = null;
            try { at.pause(); at.flush(); at.stop(); } catch (Throwable t) { }
            try { at.release(); } catch (Throwable t) { }
        }
    }
