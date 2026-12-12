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

    class DriftView extends View {
        static final int IDLE = 0, DRIFT = 1, GRACE = 2, BANK = 3, CRASH = 4;
        static final float GRACE_T = 1.6f, STEP_T = 2.5f, MIN_ANGLE = 11f, MIN_KMH = 30f;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        final RectF rf = new RectF();
        final float[] in = new float[4];
        final java.text.NumberFormat nf = java.text.NumberFormat.getIntegerInstance(java.util.Locale.US);
        boolean enabled = true, newBest;
        int state = IDLE, mult = 1, trans, side, best;
        float score, shown, chain, graceT, msgT, popT, showA, angle, lastKmh, flashT;
        long lastNs;

        DriftView(android.content.Context ctx) { super(ctx); best = ((MainActivity) getContext()).sp.getInt("drift_best", 0); }

        void setEnabled2(boolean on) { enabled = on; if (!on) reset(); }
        void reset() { state = IDLE; score = shown = 0; chain = 0; mult = 1; trans = 0; lastKmh = 0; lastNs = 0; msgT = 0; showA = 0; invalidate(); }

        void start(int sg) { state = DRIFT; score = shown = 0; chain = 0; mult = 1; trans = 0; side = sg; graceT = GRACE_T; newBest = false; popT = 1; }

        void tick() {
            final long now = System.nanoTime();
            float dt = lastNs == 0 ? 0f : (now - lastNs) / 1e9f; lastNs = now;
            if (dt > 0.1f) dt = 0.1f;
            if (((MainActivity) getContext()).settingsLayer != null || !enabled) return;                      // settings open = game paused
            ((MainActivity) getContext()).nDrift(in);
            final float kmh = in[1], ang = in[2], absA = Math.abs(ang);
            angle = absA;
            final boolean drifting = kmh > MIN_KMH && absA > MIN_ANGLE && in[0] > 0.3f;
            final int sg = ang >= 0 ? 1 : -1;
            // a sudden big loss of speed (wall, house, tree, fence) while a chain is alive = crash, the chain is lost
            if ((state == DRIFT || state == GRACE) && dt > 0 && dt < 0.1f && lastKmh - kmh > Math.max(10f, lastKmh * 0.25f)) {
                state = CRASH; msgT = 1.5f; flashT = 0.35f; mult = 1;
            }
            lastKmh = kmh;
            switch (state) {
                case IDLE: case BANK: case CRASH:
                    if (state != IDLE) { msgT -= dt; if (msgT <= 0) state = IDLE; }
                    if (drifting && (state == IDLE || msgT < 1.2f || state == BANK)) start(sg);
                    break;
                case DRIFT: case GRACE:
                    if (drifting) {
                        state = DRIFT; graceT = GRACE_T; chain += dt;
                        if (sg != side) { side = sg; trans++; flashT = 0.3f; }              // direction switch = combo up
                        final int nm = Math.min(10, 1 + (int) (chain / STEP_T) + trans);
                        if (nm > mult) { mult = nm; popT = 1f; }
                        score += kmh * absA * 0.12f * mult * dt;
                    } else {
                        state = GRACE; graceT -= dt;
                        if (graceT <= 0) {
                            if (score < 100f) { state = IDLE; }
                            else {
                                final int v = (int) score; newBest = v > best;
                                if (newBest) { best = v; ((MainActivity) getContext()).pi("drift_best", best); }
                                state = BANK; msgT = 2.0f; popT = 1f;
                            }
                        }
                    }
                    break;
            }
            shown += (score - shown) * Math.min(1f, dt * 12f);
            if (popT > 0) popT = Math.max(0, popT - dt * 3.5f);
            if (flashT > 0) flashT = Math.max(0, flashT - dt);
            final float tgt = state == IDLE ? 0f : 1f;
            showA += (tgt - showA) * Math.min(1f, dt * (tgt > showA ? 14f : 6f));
            if (showA < 0.01f && tgt == 0f) showA = 0f;
            if (showA > 0f || state != IDLE) invalidate();
        }

        int tier(int m) { return m <= 1 ? 0xFF38BDF8 : m <= 3 ? 0xFF2EE59D : m <= 5 ? 0xFFFFD600 : m <= 7 ? 0xFFFF9F1C : 0xFFFF3D6E; }
        int al(int col) { return ((int) ((col >>> 24) * showA) << 24) | (col & 0xFFFFFF); }
        String fmt(float v) { return nf.format((long) v); }

        @Override protected void onDraw(Canvas c) {
            if (showA <= 0.01f) return;
            final float w = getWidth(), h = getHeight();
            final int acc = state == BANK ? 0xFF2EE59D : state == CRASH ? 0xFFFF3D3D : tier(mult);
            c.save();
            final float sc = 0.9f + 0.1f * showA; c.scale(sc, sc, w / 2, h / 2);
            if (state == CRASH) c.translate((float) Math.sin(msgT * 60) * ((MainActivity) getContext()).dp(5) * Math.min(1f, (msgT - 1.1f) * 3f + 0.2f), 0);
            // glass panel
            p.setShader(null); p.setStyle(Paint.Style.FILL); p.setColor(al(0x99101318)); rf.set(0, 0, w, h); c.drawRoundRect(rf, ((MainActivity) getContext()).dp(18), ((MainActivity) getContext()).dp(18), p);
            if (flashT > 0) { p.setColor(al((acc & 0xFFFFFF) | ((int) (70 * flashT / 0.35f) << 24))); c.drawRoundRect(rf, ((MainActivity) getContext()).dp(18), ((MainActivity) getContext()).dp(18), p); }
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.5f)); p.setColor(al((acc & 0xFFFFFF) | 0x66000000)); rf.set(1, 1, w - 1, h - 1); c.drawRoundRect(rf, ((MainActivity) getContext()).dp(18), ((MainActivity) getContext()).dp(18), p);
            // label row
            p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.LEFT);
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(((MainActivity) getContext()).dp(12)); p.setLetterSpacing(0.18f);
            p.setColor(al(acc)); final String lab = state == BANK ? "BANKED" : state == CRASH ? "CRASHED" : "DRIFT";
            c.drawText(lab, ((MainActivity) getContext()).dp(16), ((MainActivity) getContext()).dp(24), p);
            p.setLetterSpacing(0f);
            if (state == DRIFT || state == GRACE) {
                p.setColor(al(state == DRIFT ? 0xCCFFFFFF : 0x66FFFFFF)); p.setTextSize(((MainActivity) getContext()).dp(12));
                c.drawText(Math.round(angle) + "\u00B0", ((MainActivity) getContext()).dp(16) + p.measureText("DRIFT") + ((MainActivity) getContext()).dp(22), ((MainActivity) getContext()).dp(24), p);
            }
            // score
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD_ITALIC)); p.setTextSize(((MainActivity) getContext()).dp(38));
            p.setColor(al(state == BANK ? 0xFF2EE59D : state == CRASH ? 0xFFFF6B6B : 0xFFFFFFFF));
            p.setStrikeThruText(state == CRASH);
            final float shownV = state == BANK ? score : shown;
            c.drawText(fmt(shownV), ((MainActivity) getContext()).dp(16), ((MainActivity) getContext()).dp(61), p);
            p.setStrikeThruText(false);
            // multiplier badge
            final float bw = ((MainActivity) getContext()).dp(62), bh = ((MainActivity) getContext()).dp(38), bx = w - ((MainActivity) getContext()).dp(14) - bw, by = ((MainActivity) getContext()).dp(14);
            if (state == DRIFT || state == GRACE) {
                c.save(); final float k = 1f + 0.35f * popT; c.scale(k, k, bx + bw / 2, by + bh / 2);
                p.setStyle(Paint.Style.FILL); p.setColor(al((acc & 0xFFFFFF) | 0x38000000)); rf.set(bx, by, bx + bw, by + bh); c.drawRoundRect(rf, ((MainActivity) getContext()).dp(12), ((MainActivity) getContext()).dp(12), p);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.6f)); p.setColor(al(acc)); c.drawRoundRect(rf, ((MainActivity) getContext()).dp(12), ((MainActivity) getContext()).dp(12), p);
                p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(((MainActivity) getContext()).dp(26)); p.setColor(al(0xFFFFFFFF));
                c.drawText("x" + mult, bx + bw / 2, by + bh / 2 + ((MainActivity) getContext()).dp(9), p);
                c.restore();
            } else if (state == BANK && newBest) {
                p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.RIGHT); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(((MainActivity) getContext()).dp(12)); p.setLetterSpacing(0.1f);
                p.setColor(al(0xFFFFD600)); c.drawText("NEW BEST!", w - ((MainActivity) getContext()).dp(16), ((MainActivity) getContext()).dp(24), p); p.setLetterSpacing(0f);
            }
            // bar: progress to the next multiplier, drains while the chain is about to be banked / lost
            final float bx0 = ((MainActivity) getContext()).dp(16), bx1 = w - ((MainActivity) getContext()).dp(16), by0 = ((MainActivity) getContext()).dp(72), bh2 = ((MainActivity) getContext()).dp(5);
            p.setStyle(Paint.Style.FILL); p.setColor(al(0x33FFFFFF)); rf.set(bx0, by0, bx1, by0 + bh2); c.drawRoundRect(rf, bh2, bh2, p);
            float f; int bc = acc;
            if (state == DRIFT) f = mult >= 10 ? 1f : (chain % STEP_T) / STEP_T;
            else if (state == GRACE) { f = Math.max(0f, graceT / GRACE_T); bc = 0xFFFF9F1C; }
            else f = Math.max(0f, msgT / (state == BANK ? 2.0f : 1.5f));
            if (f > 0.01f) { p.setColor(al(bc)); rf.set(bx0, by0, bx0 + (bx1 - bx0) * f, by0 + bh2); c.drawRoundRect(rf, bh2, bh2, p); }
            // best
            p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(((MainActivity) getContext()).dp(10)); p.setLetterSpacing(0.12f);
            p.setColor(al(0x88FFFFFF)); c.drawText("BEST  " + fmt(best), w / 2, ((MainActivity) getContext()).dp(88), p); p.setLetterSpacing(0f);
            c.restore();
        }
    }
