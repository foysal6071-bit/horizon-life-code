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

    class MiniMapView extends View {
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        final Path roads = new Path(), conn = new Path(), river = new Path(), track = new Path(), hill = new Path(), bound = new Path(), cable = new Path();
        final java.util.ArrayList<float[]> huts = new java.util.ArrayList<>(), churches = new java.util.ArrayList<>(), pylons = new java.util.ArrayList<>(), cabSt = new java.util.ArrayList<>();
        float[] pois = new float[0], mts = new float[0];   // pois: [x, z, type]...   mts: [x, z, rx, rz]...
        float lakeX, lakeZ, lakeR; boolean haveLake, loaded;
        final float[] pose = new float[3]; boolean full;
        final Matrix m = new Matrix(); final float[] mv = new float[9];
        final Path clip = new Path(), arrow = new Path(), cone = new Path(); final RectF sqR = new RectF();
        Path bridge;
        final Path[] laneP = new Path[10];                               // roads grouped by number of lanes (kind 30 + lanes): more lanes = thicker line
        final Paint gp = new Paint(Paint.ANTI_ALIAS_FLAG);              // car glow (unit radial gradient, scaled on the canvas)
        Shader bgSh, vigSh, glassSh, ringSh;                              // cached in onSizeChanged
        static final float ZOOM_R = 230f, FULL_R = 1480f;      // metres shown from the centre to the edge

        final java.util.ArrayList<float[]> marks = new java.util.ArrayList<>(); float lastTx, lastTy;   // v417: player markers (world x, z), max 20
        float zoom = 1f, panX, panZ, curS = 0.1f, curR = 4300f, downX, downY, lastX, lastY; boolean moved; android.view.ScaleGestureDetector sgd;   // pinch zoom + drag on the open map
        float smallZoom = 1f, lfx, lfy, fvx, fvy; boolean pinched; long flT; android.view.VelocityTracker vt;   // v599: pinch on the small map, focal-point zoom, two-finger pan, fling
        static final float WIDE_CX = 1350f;
        // v599: keep the open map inside the world (small margin), so a swipe can never drag it off into empty space
        void clampPan() {
            float R = 4300f / zoom, m = R * 0.35f;
            float xl = -3000f + R - m, xh = 6100f - R + m, zl = -3000f + R - m, zh = 3000f - R + m;
            float cxW = WIDE_CX + panX; cxW = xl > xh ? WIDE_CX : Math.max(xl, Math.min(xh, cxW)); panX = cxW - WIDE_CX;
            panZ = zl > zh ? 0f : Math.max(zl, Math.min(zh, panZ));
        }
        // v599: zoom the open map round a screen point: the world point that was under (fx0,fy0) ends up under (fx1,fy1) (pinch = zoom + two-finger pan)
        void zoomBig(float nz, float fx0, float fy0, float fx1, float fy1) {
            float cx = getWidth() / 2f, cy = getHeight() / 2f, r = Math.min(getWidth(), getHeight()) / 2f - ((MainActivity) getContext()).dp(4);
            nz = Math.max(1f, Math.min(14f, nz));
            float oS = r / (4300f / zoom), nS = r / (4300f / nz);
            float wx = (WIDE_CX + panX) - (fx0 - cx) / oS, wz = panZ - (fy0 - cy) / oS;
            zoom = nz; panX = wx + (fx1 - cx) / nS - WIDE_CX; panZ = wz + (fy1 - cy) / nS;
            clampPan(); curS = nS; curR = 4300f / nz;
        }
        void stopFling() { removeCallbacks(flingR); fvx = fvy = 0f; }
        final Runnable flingR = new Runnable() { public void run() {
            long n = System.nanoTime(); float dt = Math.min(0.05f, (n - flT) / 1e9f); flT = n;
            panX += fvx * dt / curS; panZ += fvy * dt / curS; clampPan();
            float k = (float) Math.exp(-3.5f * dt); fvx *= k; fvy *= k; invalidate();
            if (big && Math.hypot(fvx, fvy) > ((MainActivity) getContext()).dp(25)) postOnAnimation(this); else { fvx = fvy = 0f; }
        } };
        @Override public boolean onTouchEvent(MotionEvent e) {
            lastTx = e.getX(); lastTy = e.getY();
            if (sgd == null) sgd = new android.view.ScaleGestureDetector(getContext(), new android.view.ScaleGestureDetector.SimpleOnScaleGestureListener() {
                @Override public boolean onScaleBegin(android.view.ScaleGestureDetector d) { lfx = d.getFocusX(); lfy = d.getFocusY(); moved = true; pinched = true; stopFling(); return true; }
                @Override public boolean onScale(android.view.ScaleGestureDetector d) {
                    moved = true;
                    if (big) zoomBig(zoom * d.getScaleFactor(), lfx, lfy, d.getFocusX(), d.getFocusY());
                    else smallZoom = Math.max(0.45f, Math.min(4f, smallZoom * d.getScaleFactor()));
                    lfx = d.getFocusX(); lfy = d.getFocusY(); invalidate(); return true; }
                @Override public void onScaleEnd(android.view.ScaleGestureDetector d) {
                    if (!big) { try { ((MainActivity) getContext()).sp.edit().putFloat("map_small_zoom", smallZoom).apply(); } catch (Throwable t) { } } } });
            int act = e.getActionMasked();
            if (act == MotionEvent.ACTION_DOWN) { if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true); stopFling(); moved = false; pinched = false; downX = lastX = e.getX(); downY = lastY = e.getY(); if (vt != null) vt.recycle(); vt = android.view.VelocityTracker.obtain(); }
            if (vt != null) vt.addMovement(e);
            sgd.onTouchEvent(e);
            if (act == MotionEvent.ACTION_POINTER_DOWN) { moved = true; }
            else if (big && act == MotionEvent.ACTION_MOVE && e.getPointerCount() == 1 && !sgd.isInProgress()) {
                if (moved || Math.hypot(e.getX() - downX, e.getY() - downY) > ((MainActivity) getContext()).dp(8)) {
                    moved = true; panX += (e.getX() - lastX) / curS; panZ += (e.getY() - lastY) / curS; clampPan(); invalidate();
                }
                lastX = e.getX(); lastY = e.getY();
            } else if (act == MotionEvent.ACTION_POINTER_UP) {
                int keep = 1 - e.getActionIndex(); if (keep < e.getPointerCount()) { lastX = e.getX(keep); lastY = e.getY(keep); }
            } else if (act == MotionEvent.ACTION_UP && big && moved && !pinched && vt != null) {   // swipe released with speed = the map keeps gliding
                vt.computeCurrentVelocity(1000); fvx = vt.getXVelocity(); fvy = vt.getYVelocity();
                if (Math.hypot(fvx, fvy) > ((MainActivity) getContext()).dp(200)) { flT = System.nanoTime(); postOnAnimation(flingR); } else { fvx = fvy = 0f; }
            }
            if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) { if (vt != null) { vt.recycle(); vt = null; } }
            return super.onTouchEvent(e);
        }
        // v599: round buttons on the open map: + / - zoom, and "find my car" (k = 0 bottom, 1, 2 above it)
        float bbY(int k) { return getHeight() / 2f + Math.min(getWidth(), getHeight()) / 2f - ((MainActivity) getContext()).dp(4) - ((MainActivity) getContext()).dp(24) - ((MainActivity) getContext()).dp(40) * k; }
        int btnHit() { for (int k = 0; k < 3; k++) if (Math.hypot(lastTx - xbX(), lastTy - bbY(k)) < ((MainActivity) getContext()).dp(22)) return k + 1; return 0; }
        void mapBtn(int b) {
            float cx = getWidth() / 2f, cy = getHeight() / 2f;
            if (b == 3) zoomBig(zoom * 1.7f, cx, cy, cx, cy);
            else if (b == 2) zoomBig(zoom / 1.7f, cx, cy, cx, cy);
            else { zoom = Math.max(zoom, 6f); panX = pose[0] - WIDE_CX; panZ = pose[1]; clampPan(); curR = 4300f / zoom; }
            invalidate();
        }
        void roundBtn(Canvas c, float x, float y, int k) {
            p.setStyle(Paint.Style.FILL); p.setColor(0xCC10130E); c.drawCircle(x, y, ((MainActivity) getContext()).dp(15), p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.2f)); p.setColor(0xFFF2F2EC); c.drawCircle(x, y, ((MainActivity) getContext()).dp(15), p);
            p.setStrokeWidth(((MainActivity) getContext()).dp(2.4f)); p.setStrokeCap(Paint.Cap.ROUND); float o = ((MainActivity) getContext()).dp(5.5f);
            if (k == 0) { c.drawCircle(x, y, ((MainActivity) getContext()).dp(5), p); c.drawLine(x - ((MainActivity) getContext()).dp(9), y, x - ((MainActivity) getContext()).dp(5), y, p); c.drawLine(x + ((MainActivity) getContext()).dp(5), y, x + ((MainActivity) getContext()).dp(9), y, p); c.drawLine(x, y - ((MainActivity) getContext()).dp(9), x, y - ((MainActivity) getContext()).dp(5), p); c.drawLine(x, y + ((MainActivity) getContext()).dp(5), x, y + ((MainActivity) getContext()).dp(9), p); }
            else { c.drawLine(x - o, y, x + o, y, p); if (k == 2) c.drawLine(x, y - o, x, y + o, p); }
        }
        boolean wide;     // v462: 2nd tap on the open map = WIDE view with the sea + Greenland (3rd tap closes)
        boolean big;      // tap: opens the whole map in a large view in the middle of the screen; tap again to close
        // v564: the open map closes ONLY with the X button (top-right corner)
        float xbX() { return getWidth() / 2f + Math.min(getWidth(), getHeight()) / 2f - ((MainActivity) getContext()).dp(4) - ((MainActivity) getContext()).dp(24); }
        float xbY() { return getHeight() / 2f - Math.min(getWidth(), getHeight()) / 2f + ((MainActivity) getContext()).dp(4) + ((MainActivity) getContext()).dp(24); }
        boolean xHit() { return Math.hypot(lastTx - xbX(), lastTy - xbY()) < ((MainActivity) getContext()).dp(28); }
        void closeMap() { stopFling(); big = false; full = false; wide = false; zoom = 1f; panX = panZ = 0f; applySize(); invalidate(); }
        // v560: tap on a pin of the open map -> menu: go there / remove / cancel
        // v600: modern pin card (dark rounded sheet): number, distance + compass direction, Go here / Delete / Close
        void pinCard(final int idx) {
            if (idx < 0 || idx >= marks.size()) return;
            final float[] k = marks.get(idx);
            float dx = k[0] - pose[0], dz = k[1] - pose[1]; int m = (int) Math.hypot(dx, dz);
            String dist = m >= 1000 ? String.format(java.util.Locale.US, "%.1f km", m / 1000f) : m + " m";
            String[] cp = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};   // world +Z = north; the map is drawn mirrored in x (screen right = world -X), so east = -X
            String dir = cp[((int) Math.round(Math.atan2(-dx, dz) / (Math.PI / 4)) + 8) % 8];
            final android.app.Dialog dlg = new android.app.Dialog(((MainActivity) getContext()));
            dlg.requestWindowFeature(android.view.Window.FEATURE_NO_TITLE);
            LinearLayout box = new LinearLayout(((MainActivity) getContext())); box.setOrientation(LinearLayout.VERTICAL); box.setPadding((int) ((MainActivity) getContext()).dp(22), (int) ((MainActivity) getContext()).dp(18), (int) ((MainActivity) getContext()).dp(22), (int) ((MainActivity) getContext()).dp(16));
            android.graphics.drawable.GradientDrawable bg = new android.graphics.drawable.GradientDrawable(); bg.setColor(0xF2141A22); bg.setCornerRadius(((MainActivity) getContext()).dp(22)); bg.setStroke((int) ((MainActivity) getContext()).dp(1), 0x33FFFFFF); box.setBackground(bg);
            TextView t1 = new TextView(((MainActivity) getContext())); t1.setText("Pin " + (idx + 1)); t1.setTextColor(0xFFFFFFFF); t1.setTextSize(20); t1.setTypeface(Typeface.DEFAULT_BOLD); box.addView(t1);
            TextView t2 = new TextView(((MainActivity) getContext())); t2.setText(dist + "  \u00B7  " + dir + " of you"); t2.setTextColor(0xFFFF6B5E); t2.setTextSize(15); t2.setPadding(0, (int) ((MainActivity) getContext()).dp(4), 0, (int) ((MainActivity) getContext()).dp(16)); box.addView(t2);
            LinearLayout row = new LinearLayout(((MainActivity) getContext())); row.setOrientation(LinearLayout.HORIZONTAL);
            String[] names = {"Go here", "Delete", "Close"}; int[] cols = {0xFFFF3B30, 0xFF2A323D, 0xFF2A323D};
            for (int q = 0; q < 3; q++) {
                final int qq = q; TextView bt = new TextView(((MainActivity) getContext())); bt.setText(names[q]); bt.setGravity(Gravity.CENTER); bt.setTextColor(0xFFFFFFFF); bt.setTextSize(14); bt.setTypeface(Typeface.DEFAULT_BOLD);
                android.graphics.drawable.GradientDrawable g = new android.graphics.drawable.GradientDrawable(); g.setColor(cols[q]); g.setCornerRadius(((MainActivity) getContext()).dp(14)); bt.setBackground(g);
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, (int) ((MainActivity) getContext()).dp(44), 1f); lp.setMargins(q == 0 ? 0 : (int) ((MainActivity) getContext()).dp(8), 0, 0, 0); row.addView(bt, lp);
                bt.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                    dlg.dismiss();
                    if (qq == 0) { MainActivity.nTeleport(k[0], k[1]); big = false; full = false; wide = false; zoom = 1f; panX = panZ = 0f; applySize(); invalidate(); }
                    else if (qq == 1) { marks.remove(k); saveMarks(); invalidate(); }
                } });
            }
            box.addView(row);
            dlg.setContentView(box);
            android.view.Window w = dlg.getWindow();
            if (w != null) { w.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(0)); w.setLayout((int) Math.min(((MainActivity) getContext()).dp(340), getResources().getDisplayMetrics().widthPixels - ((MainActivity) getContext()).dp(32)), android.view.ViewGroup.LayoutParams.WRAP_CONTENT); w.setDimAmount(0.45f); }
            dlg.show();
        }
        // pin geometry: tip at the map point, round head dp(20) above it
        int pinAt(float tx, float ty) {
            for (int i = marks.size() - 1; i >= 0; i--) {
                float[] k = marks.get(i);
                float px = mv[0] * k[0] + mv[1] * k[1] + mv[2], py = mv[3] * k[0] + mv[4] * k[1] + mv[5];
                if (Math.hypot(tx - px, ty - (py - ((MainActivity) getContext()).dp(20))) < ((MainActivity) getContext()).dp(20) || Math.hypot(tx - px, ty - py) < ((MainActivity) getContext()).dp(14)) return i;
            }
            return -1;
        }
        boolean pinTap() { int i = pinAt(lastTx, lastTy); if (i < 0) return false; pinCard(i); return true; }
        float[] dropMark; long dropT;
        final Path pinP = new Path(); final RectF pinR = new RectF();
        void drawPin(Canvas c, float x, float y, int n, float lift) {
            float hr = ((MainActivity) getContext()).dp(10.5f), hy = y - lift - ((MainActivity) getContext()).dp(21);
            if (lift > 0) { p.setStyle(Paint.Style.FILL); p.setColor(0x44000000); pinR.set(x - ((MainActivity) getContext()).dp(6), y - ((MainActivity) getContext()).dp(2), x + ((MainActivity) getContext()).dp(6), y + ((MainActivity) getContext()).dp(2)); c.drawOval(pinR, p); }
            else { p.setStyle(Paint.Style.FILL); p.setColor(0x55000000); pinR.set(x - ((MainActivity) getContext()).dp(7), y - ((MainActivity) getContext()).dp(2.5f), x + ((MainActivity) getContext()).dp(7), y + ((MainActivity) getContext()).dp(2.5f)); c.drawOval(pinR, p); }
            pinP.reset(); pinP.addCircle(x, hy, hr, Path.Direction.CW); pinP.moveTo(x - hr * 0.86f, hy + hr * 0.5f); pinP.lineTo(x, y - lift); pinP.lineTo(x + hr * 0.86f, hy + hr * 0.5f); pinP.close();
            p.setStyle(Paint.Style.FILL_AND_STROKE); p.setStrokeJoin(Paint.Join.ROUND); p.setStrokeWidth(((MainActivity) getContext()).dp(3f)); p.setColor(0xFFFFFFFF); c.drawPath(pinP, p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFF3B30); c.drawPath(pinP, p);
            p.setColor(0x33FFFFFF); c.drawCircle(x - hr * 0.25f, hy - hr * 0.3f, hr * 0.55f, p);
            p.setColor(0xFFFFFFFF); c.drawCircle(x, hy, hr * 0.56f, p);
            p.setColor(0xFFD62B20); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(((MainActivity) getContext()).dp(n > 9 ? 7.5f : 9f)); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            c.drawText(String.valueOf(n), x, hy - (p.ascent() + p.descent()) / 2f, p);
        }
        void applySize() {
            FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) getLayoutParams(); if (lp == null) return;
            if (big) {
                android.util.DisplayMetrics dmx = getResources().getDisplayMetrics();
                lp.width = lp.height = Math.min(dmx.widthPixels, dmx.heightPixels) - (int) ((MainActivity) getContext()).dp(16);
                lp.gravity = Gravity.CENTER; lp.setMargins(0, 0, 0, 0);
                setElevation(((MainActivity) getContext()).dp(10)); setAlpha(0.96f);
            } else {
                lp.width = lp.height = (int) ((MainActivity) getContext()).dp(((MainActivity) getContext()).mapDp);
                lp.gravity = Gravity.TOP | Gravity.START; lp.setMargins((int) ((MainActivity) getContext()).dp(14), (int) ((MainActivity) getContext()).dp(12), 0, 0);
                setElevation(((MainActivity) getContext()).dp(4)); setAlpha(0.96f);
            }
            setLayoutParams(lp); bringToFront();
        }
        MiniMapView(android.content.Context ctx) {
            super(ctx); setClickable(true);
            try { smallZoom = Math.max(0.45f, Math.min(4f, ((MainActivity) getContext()).sp.getFloat("map_small_zoom", 1f))); } catch (Throwable t) { }
            for (int i = 0; i < laneP.length; i++) laneP[i] = new Path();
            setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (moved) { moved = false; return; } if (big) { if (xHit()) closeMap(); else { int bt = btnHit(); if (bt > 0) mapBtn(bt); else pinTap(); } return; } zoom = 1f; panX = panZ = 0f; big = true; full = true; wide = true; applySize(); invalidate(); } });
            setOnLongClickListener(new View.OnLongClickListener() { public boolean onLongClick(View v) {   // v417: long-press on the OPEN map = drop a marker there; long-press on a marker = remove it
                if (!big || !loaded || moved) return false;
                final android.graphics.Matrix inv = new android.graphics.Matrix(); if (!m.invert(inv)) return false;
                final float[] w = {lastTx, lastTy}; inv.mapPoints(w);
                { int hit = pinAt(lastTx, lastTy); if (hit >= 0) { pinCard(hit); return true; } }
                if (marks.size() < 20) { float[] nm = new float[]{w[0], w[1]}; marks.add(nm); dropMark = nm; dropT = System.currentTimeMillis(); performHapticFeedback(android.view.HapticFeedbackConstants.LONG_PRESS); saveMarks(); } invalidate(); return true; } });
            p.setStrokeJoin(Paint.Join.ROUND); p.setStrokeCap(Paint.Cap.ROUND);
            gp.setShader(new RadialGradient(0, 0, 1f, new int[]{0xCCFFFFFF, 0x55FFC27A, 0x00FFC27A}, new float[]{0f, 0.45f, 1f}, Shader.TileMode.CLAMP));
        }
        @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
            float cx = w / 2f, cy = h / 2f, r = Math.min(w, h) / 2f - ((MainActivity) getContext()).dp(4);
            bgSh = new RadialGradient(cx, cy, r, new int[]{0xFF6E7A45, 0xFF5B6838, 0xFF3F4A28}, new float[]{0f, 0.7f, 1f}, Shader.TileMode.CLAMP);
            vigSh = new RadialGradient(cx, cy, r, new int[]{0x00000000, 0x00000000, 0x66000000}, new float[]{0f, 0.62f, 1f}, Shader.TileMode.CLAMP);
            glassSh = new LinearGradient(0, cy - r, 0, cy, 0x14FFFFFF, 0x00FFFFFF, Shader.TileMode.CLAMP);
            ringSh = new LinearGradient(0, 0, w, h, 0xFFF6F6F0, 0xFFD6D6CE, Shader.TileMode.CLAMP);
        }
        // ---- satellite picture, painted natively from the real world: a wide one (island + Greenland) and a sharper one of the middle ----
        volatile Bitmap satWide, satCore; boolean satStarted;
        final RectF wideR = new RectF(-3000f, -3000f, 6100f, 3000f), coreR = new RectF(-1600f, -1600f, 1600f, 1600f);
        final Paint satP = new Paint(Paint.FILTER_BITMAP_FLAG);
        Bitmap satellite(int w, int h, RectF a, boolean core) {
            int[] px = MainActivity.nMapSatellite(w, h, a.left, a.top, a.right, a.bottom);
            if (px == null) return null;
            Bitmap b = Bitmap.createBitmap(px, w, h, Bitmap.Config.ARGB_8888);
            if (!b.isMutable()) b = b.copy(Bitmap.Config.ARGB_8888, true);
            bakeRoads(b, a, core); return b;
        }
        // roads, dirt tracks and the Greenland bridge are painted INTO the picture (width in picture pixels), so the map is one plain image: zooming scales it like any photo
        void bakeRoads(Bitmap bmp, RectF a, boolean core) {
            Canvas cv = new Canvas(bmp); final float ppm = bmp.getWidth() / a.width();   // picture pixels per metre
            cv.scale(ppm, bmp.getHeight() / a.height()); cv.translate(-a.left, -a.top);
            Paint q = new Paint(Paint.ANTI_ALIAS_FLAG); q.setStyle(Paint.Style.STROKE); q.setStrokeJoin(Paint.Join.ROUND); q.setStrokeCap(Paint.Cap.ROUND);
            final float k = core ? 1f : 1.15f;   // the wide picture has fewer pixels per metre: slightly thicker lines keep the roads visible
            bk(cv, q, track, 3.4f * k, ppm, 0x77140C08); bk(cv, q, track, 1.6f * k, ppm, 0xFFB57A62);
            bk(cv, q, hill, 4.2f * k, ppm, 0x88100C06); bk(cv, q, hill, 2.2f * k, ppm, 0xFFE2B66E);
            bk(cv, q, roads, 4.4f * k, ppm, 0x77080A06); bk(cv, q, conn, 4.0f * k, ppm, 0x77080A06);
            for (int L = 1; L < 10; L++) bk(cv, q, laneP[L], (4.4f + 0.7f * L) * k, ppm, 0x77080A06);
            bk(cv, q, roads, 2.6f * k, ppm, 0xF2ECEBE4); bk(cv, q, conn, 2.4f * k, ppm, 0xE6DEDCD2);
            for (int L = 1; L < 10; L++) bk(cv, q, laneP[L], (2.6f + 0.5f * L) * k, ppm, 0xF2ECEBE4);
            for (int L = 4; L < 10; L++) bk(cv, q, laneP[L], 1.0f * k, ppm, 0xDDC99545);   // median of the wide highways
            Path br = new Path(); br.moveTo(1280f, 0f);
            for (int bx = 1560; bx <= 2860; bx += 20) { double u = (bx - 1560) / 1300.0, sn = Math.sin(Math.PI * u); br.lineTo(bx, (float) (100.0 * Math.sin(2 * Math.PI * u) * sn * sn)); }
            br.lineTo(4880f, 0f);
            bk(cv, q, br, 6f * k, ppm, 0x99100806); bk(cv, q, br, 3.4f * k, ppm, 0xFFD8553F);
        }
        void bk(Canvas cv, Paint q, Path pa, float px, float ppm, int col) { q.setColor(col); q.setStrokeWidth(px / ppm); cv.drawPath(pa, q); }
        void buildSatellite() {
            Thread t = new Thread(new Runnable() { public void run() {
                try { satWide = satellite(1820, 1200, wideR, false); postInvalidate(); satCore = satellite(1600, 1600, coreR, true); postInvalidate(); }
                catch (Throwable e) { android.util.Log.e("HD_MAP", "satellite map failed", e); }
            } }, "map-satellite");
            t.setPriority(Thread.MIN_PRIORITY + 1); t.start();
        }
        void saveMarks() {   // v566: pins are kept when the game is closed
            try { StringBuilder sb = new StringBuilder(); for (float[] k : marks) sb.append(k[0]).append(',').append(k[1]).append(';'); ((MainActivity) getContext()).sp.edit().putString("map_pins", sb.toString()).apply(); } catch (Throwable t) { }
        }
        void loadMarks() {
            try { String v = ((MainActivity) getContext()).sp.getString("map_pins", ""); for (String it : v.split(";")) { String[] q = it.split(","); if (q.length == 2 && marks.size() < 20) marks.add(new float[]{Float.parseFloat(q[0]), Float.parseFloat(q[1])}); } } catch (Throwable t) { }
        }
        void load() {
            float[] d = MainActivity.nMapData(); if (d == null) return;
            if (marks.isEmpty()) loadMarks();
            int i = 0;
            try { while (i + 1 < d.length) {
                int kind = (int) d[i], n = (int) d[i + 1]; i += 2;
                if (kind == 20) { pois = java.util.Arrays.copyOfRange(d, i, i + n * 3); i += n * 3; continue; }
                if (kind == 21) { mts = java.util.Arrays.copyOfRange(d, i, i + n * 4); i += n * 4; continue; }
                if (kind == 4) { lakeX = d[i]; lakeZ = d[i + 1]; lakeR = d[i + 2]; haveLake = true; i += 3; continue; }
                Path t = (kind >= 30 && kind < 40) ? laneP[kind - 30] : kind == 0 ? roads : kind == 1 ? conn : kind == 2 ? river : kind == 3 ? track : kind == 40 ? hill : kind == 7 ? bound : kind == 12 ? cable : null;
                float[] pts = (t == null) ? new float[n * 2] : null;
                for (int k = 0; k < n; k++) {
                    float x = d[i + k * 2], z = d[i + k * 2 + 1];
                    if (t != null) { if (k == 0) t.moveTo(x, z); else t.lineTo(x, z); } else { pts[k * 2] = x; pts[k * 2 + 1] = z; }
                }
                if (kind == 7) bound.close();
                if (kind == 5) huts.add(pts); else if (kind == 6) churches.add(pts); else if (kind == 13) pylons.add(pts); else if (kind == 14) cabSt.add(pts);
                i += n * 2;
            } } catch (Throwable ex) { android.util.Log.w("HD_MAP", "map data was cut short", ex); }
            loaded = true;
            if (!satStarted) { satStarted = true; buildSatellite(); }   // after the road paths are filled: they are painted into the picture
        }
        void tick() {
            if (!loaded) load();
            if (getVisibility() != View.VISIBLE) return;
            MainActivity.nCarPose(pose); invalidate();
        }
        @Override public boolean performClick() { return super.performClick(); }

        void line(Canvas c, Path path, float wMetres, float minPx, float s, int col) {
            p.setStyle(Paint.Style.STROKE); p.setColor(col); p.setStrokeWidth(Math.max(wMetres, ((MainActivity) getContext()).dp(minPx) / s)); c.drawPath(path, p);
        }
        void dots(Canvas c, java.util.ArrayList<float[]> list, float rPx, float s, int col) {
            p.setStyle(Paint.Style.FILL); p.setColor(col);
            for (float[] a : list) for (int k = 0; k + 1 < a.length; k += 2) c.drawCircle(a[k], a[k + 1], rPx / s, p);
        }
        // a text label beside a map point; dir -1 = above, +1 = below; skipped outside the disc, flipped to the left side when it would run off the edge
        void label(Canvas c, String t, float sx, float sy, float cx, float cy, float r, int dir, int col) {
            if (true) return;   // map names removed
            float dx = sx - cx, dy = sy - cy; if (dx * dx + dy * dy > (r - ((MainActivity) getContext()).dp(10)) * (r - ((MainActivity) getContext()).dp(10))) return;
            float tw = p.measureText(t), ox = ((MainActivity) getContext()).dp(8), oy = dir < 0 ? -((MainActivity) getContext()).dp(7) : ((MainActivity) getContext()).dp(14);
            boolean left = Math.hypot(dx + ox + tw, dy + oy) > r - ((MainActivity) getContext()).dp(3);
            float tx = left ? sx - ox - tw : sx + ox, ty = sy + oy; if (Math.hypot(tx - cx + (left ? 0 : tw), ty - cy) > r) return;
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(2.6f)); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(0xDD0E141A); c.drawText(t, tx, ty, p);
            p.setStyle(Paint.Style.FILL); p.setColor(col); c.drawText(t, tx, ty, p);
        }
        // legend (large map only): what each line means
        void legend(Canvas c, float cx, float cy, float r) {
            final String[] names = {"Road", "Cable car", "River", "Hill road", "Village", "Church", "Mountain", "Lake / pond", "Bridge", "Summit: food + fuel"};
            final int[] cols = {0xFFC9CED6, 0xFFFF4D9A, 0xFF3D9BE0, 0xFFB08A5A, 0xFFFFB866, 0xFFFFFFFF, 0xFFC9A15A, 0xFF2F8FD0, 0xFFE6E9EE, 0xFFE85D3A};
            float rowH = ((MainActivity) getContext()).dp(14), y0 = cy + r * 0.40f, yb = y0 + rowH * 5 + ((MainActivity) getContext()).dp(2);
            float half = (float) Math.sqrt(Math.max(r * r - (yb - cy) * (yb - cy), 0)), tot = Math.max(half * 2 - ((MainActivity) getContext()).dp(10), ((MainActivity) getContext()).dp(150)), colW = tot / 2f, x0 = cx - tot / 2f;
            p.setStyle(Paint.Style.FILL); p.setColor(0xE00B1118); c.drawRoundRect(new RectF(x0 - ((MainActivity) getContext()).dp(5), y0 - ((MainActivity) getContext()).dp(4), x0 + tot + ((MainActivity) getContext()).dp(5), yb), ((MainActivity) getContext()).dp(8), ((MainActivity) getContext()).dp(8), p); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(0.8f)); p.setColor(0x44FFFFFF); c.drawRoundRect(new RectF(x0 - ((MainActivity) getContext()).dp(5), y0 - ((MainActivity) getContext()).dp(4), x0 + tot + ((MainActivity) getContext()).dp(5), yb), ((MainActivity) getContext()).dp(8), ((MainActivity) getContext()).dp(8), p);
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(((MainActivity) getContext()).dp(9)); p.setTextAlign(Paint.Align.LEFT); p.setStrokeCap(Paint.Cap.BUTT);
            for (int k = 0; k < 10; k++) {
                float lx = x0 + (k % 2) * colW, ly = y0 + (k / 2) * rowH + ((MainActivity) getContext()).dp(6);
                p.setPathEffect(null);
                if (k <= 3) {
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(k == 0 ? 3f : 2.6f)); p.setColor(cols[k]);
                    if (k == 1) p.setPathEffect(new android.graphics.DashPathEffect(new float[]{((MainActivity) getContext()).dp(5), ((MainActivity) getContext()).dp(3)}, 0));
                    c.drawLine(lx, ly, lx + ((MainActivity) getContext()).dp(16), ly, p); p.setPathEffect(null);
                } else {
                    p.setStyle(Paint.Style.FILL); float mx = lx + ((MainActivity) getContext()).dp(8);
                    if (k == 8) { p.setColor(0xFF0E1216); c.drawRect(mx - ((MainActivity) getContext()).dp(4), ly - ((MainActivity) getContext()).dp(4), mx + ((MainActivity) getContext()).dp(4), ly + ((MainActivity) getContext()).dp(4), p); p.setColor(cols[k]); c.drawRect(mx - ((MainActivity) getContext()).dp(2.4f), ly - ((MainActivity) getContext()).dp(2.4f), mx + ((MainActivity) getContext()).dp(2.4f), ly + ((MainActivity) getContext()).dp(2.4f), p); }
                    else if (k == 6) { p.setColor(0xFF1B1409); c.drawCircle(mx, ly, ((MainActivity) getContext()).dp(5.5f), p); p.setColor(cols[k]); arrow.reset(); arrow.moveTo(mx, ly - ((MainActivity) getContext()).dp(4)); arrow.lineTo(mx + ((MainActivity) getContext()).dp(4.4f), ly + ((MainActivity) getContext()).dp(3)); arrow.lineTo(mx - ((MainActivity) getContext()).dp(4.4f), ly + ((MainActivity) getContext()).dp(3)); arrow.close(); c.drawPath(arrow, p); }
                    else if (k == 9) { p.setColor(0xFFFFFFFF); c.drawCircle(mx, ly, ((MainActivity) getContext()).dp(5), p); p.setColor(0xFFE85D3A); c.drawCircle(mx, ly, ((MainActivity) getContext()).dp(3.4f), p); }
                    else { p.setColor(0xFFFFFFFF); c.drawCircle(mx, ly, ((MainActivity) getContext()).dp(k == 5 ? 4.6f : 5f), p); p.setColor(cols[k]); c.drawCircle(mx, ly, ((MainActivity) getContext()).dp(3.4f), p); }
                }
                p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); c.drawText(names[k], lx + ((MainActivity) getContext()).dp(21), ly + ((MainActivity) getContext()).dp(3.3f), p);
            }
            p.setStrokeCap(Paint.Cap.ROUND);
        }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), cx = w / 2, cy = h / 2, r = Math.min(w, h) / 2 - ((MainActivity) getContext()).dp(4);
            // background disc
            final boolean sq = big; final float cr = ((MainActivity) getContext()).dp(18); sqR.set(cx - r, cy - r, cx + r, cy + r);          // opened (big) map = SQUARE with rounded corners; the small corner map stays round
            p.setStyle(Paint.Style.FILL); p.setShader(bgSh); if (sq) c.drawRoundRect(sqR, cr, cr, p); else c.drawCircle(cx, cy, r, p); p.setShader(null);   // deep glass background
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(0.8f)); p.setColor(0x16FFFFFF);               // faint radar range rings
            if (!sq) { c.drawCircle(cx, cy, r * 0.33f, p); c.drawCircle(cx, cy, r * 0.66f, p); }
            p.setStrokeWidth(((MainActivity) getContext()).dp(0.6f)); c.drawLine(cx - r, cy, cx + r, cy, p); c.drawLine(cx, cy - r, cx, cy + r, p);
            if (!loaded) return;
            final float R = wide ? 4300f / zoom : full ? FULL_R : ZOOM_R / smallZoom, s = r / R; curS = s; curR = R;
            final float hd = pose[2], sH = (float) Math.sin(hd), cH = (float) Math.cos(hd);
            float a, b, cc, d;                 // screen = M * (x, z)
            if (full) { a = -s; b = 0; cc = 0; d = -s; } else { a = -cH * s; b = sH * s; cc = -sH * s; d = -cH * s; }
            float cxW = wide ? 1350f + panX : full ? 0 : pose[0], czW = full ? (wide ? panZ : 0) : pose[1];   // wide view: centre between the island and Greenland (world x -2900 .. 5000)
            mv[0] = a; mv[1] = b; mv[2] = cx - (a * cxW + b * czW);
            mv[3] = cc; mv[4] = d; mv[5] = cy - (cc * cxW + d * czW);
            mv[6] = 0; mv[7] = 0; mv[8] = 1; m.setValues(mv);
            c.save(); clip.reset(); if (sq) clip.addRoundRect(sqR, cr, cr, Path.Direction.CW); else clip.addCircle(cx, cy, r, Path.Direction.CW); c.clipPath(clip);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFF122C3E); c.drawPaint(p);          // open sea beyond the pictures
            final Bitmap sw = satWide, sc = satCore;
            c.concat(m);   // world metres -> screen: the picture moves and turns with the car
            if (sw != null) c.drawBitmap(sw, null, wideR, satP);
            if (sc != null) c.drawBitmap(sc, null, coreR, satP);
            // roads, tracks and the Greenland bridge are part of the picture itself (painted into it once, see bakeRoads): nothing is redrawn as lines, so zooming only scales the image
            c.restore();
            if (wide) {   // v462: name tag on Greenland
                float gx = mv[0] * 4765f + mv[2], gy = Math.min(mv[3] * 4765f + mv[4] * -478f + mv[5], mv[3] * 4765f + mv[4] * 478f + mv[5]) - ((MainActivity) getContext()).dp(6);   // label just above the island, kept inside the map
                p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(((MainActivity) getContext()).dp(11));
                gx = Math.max(sqR.left + p.measureText("Greenland") / 2 + ((MainActivity) getContext()).dp(6), gx);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(2.6f)); p.setColor(0xDD0E141A); c.drawText("Greenland", gx, gy, p);
                p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); c.drawText("Greenland", gx, gy, p);
            }
            // frame + north mark
            // ---- premium finish: vignette, glass sheen, metal bezel, compass ticks ----
            if (sq) {   // square frame: glass sheen + metal bezel round the rounded square, no compass ring
                p.setStyle(Paint.Style.FILL); p.setShader(glassSh); c.drawRoundRect(sqR, cr, cr, p); p.setShader(null);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(3.6f)); p.setColor(0xAA000000); sqR.inset(-((MainActivity) getContext()).dp(1.2f), -((MainActivity) getContext()).dp(1.2f)); c.drawRoundRect(sqR, cr, cr, p);
                p.setStrokeWidth(((MainActivity) getContext()).dp(2.2f)); p.setShader(ringSh); c.drawRoundRect(sqR, cr, cr, p); p.setShader(null); sqR.inset(((MainActivity) getContext()).dp(1.7f), ((MainActivity) getContext()).dp(1.7f));
                p.setStrokeWidth(((MainActivity) getContext()).dp(1f)); p.setColor(0xAA000000); c.drawRoundRect(sqR, cr, cr, p);
            } else {
                p.setStyle(Paint.Style.FILL); p.setShader(vigSh); c.drawCircle(cx, cy, r, p);
                p.setShader(glassSh); c.drawCircle(cx, cy, r, p); p.setShader(null);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(3.6f)); p.setColor(0xAA000000); c.drawCircle(cx, cy, r + ((MainActivity) getContext()).dp(1.2f), p);
                p.setStrokeWidth(((MainActivity) getContext()).dp(2.2f)); p.setShader(ringSh); c.drawCircle(cx, cy, r + ((MainActivity) getContext()).dp(1.2f), p); p.setShader(null);
                p.setStrokeWidth(((MainActivity) getContext()).dp(1f)); p.setColor(0xAA000000); c.drawCircle(cx, cy, r - ((MainActivity) getContext()).dp(0.5f), p);
                {
                    float nAng = (float) Math.atan2(full ? 0f : sH, full ? 1f : cH);
                    int stepD = big ? 15 : 30; p.setStrokeCap(Paint.Cap.BUTT);
                    for (int dg = 0; dg < 0; dg += stepD) {
                        float ag = nAng + (float) Math.toRadians(dg), sa = (float) Math.sin(ag), ca = (float) Math.cos(ag);
                        boolean maj = dg % 90 == 0; float len = ((MainActivity) getContext()).dp(maj ? 6f : 3.5f), ro = r - ((MainActivity) getContext()).dp(1.5f);
                        p.setStrokeWidth(((MainActivity) getContext()).dp(maj ? 1.6f : 1f)); p.setColor(maj ? 0xE6FFFFFF : 0x77FFFFFF);
                        c.drawLine(cx + sa * ro, cy - ca * ro, cx + sa * (ro - len), cy - ca * (ro - len), p);
                    }
                    p.setStrokeCap(Paint.Cap.ROUND);
                }
            }
            float nx = full ? 0 : sH, ny = full ? -1 : -cH;               // screen direction of "north" (+Z)
            float nr = r - ((MainActivity) getContext()).dp(9);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFF0B1118); c.drawCircle(cx + nx * nr, cy + ny * nr, ((MainActivity) getContext()).dp(8f), p); p.setColor(0xFFE8532F); c.drawCircle(cx + nx * nr, cy + ny * nr, ((MainActivity) getContext()).dp(6.6f), p);
            p.setColor(0xFFFFFFFF); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(((MainActivity) getContext()).dp(9));
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            c.drawText("N", cx + nx * nr, cy + ny * nr - (p.ascent() + p.descent()) / 2f, p);
            // legend removed (no instruction box on the big map)
            if (((MainActivity) getContext()).sp.getInt("map_idx", 0) == 0) for (int k = 0; k < MainActivity.TRAPS.length + MainActivity.ZONES.length; k++) {   // activity icons
                final boolean trap = k < MainActivity.TRAPS.length; final float[] q = MainActivity.CP[trap ? MainActivity.TRAPS[k] : MainActivity.ZONES[k - MainActivity.TRAPS.length]];
                final float ix = mv[0] * q[0] + mv[1] * q[1] + mv[2], iy = mv[3] * q[0] + mv[4] * q[1] + mv[5];
                if (sq ? (ix < cx - r + ((MainActivity) getContext()).dp(8) || ix > cx + r - ((MainActivity) getContext()).dp(8) || iy < cy - r + ((MainActivity) getContext()).dp(8) || iy > cy + r - ((MainActivity) getContext()).dp(8)) : Math.hypot(ix - cx, iy - cy) > r - ((MainActivity) getContext()).dp(8)) continue;
                p.setStyle(Paint.Style.FILL); p.setColor(trap ? 0xFFE53935 : 0xFFFF9800); c.drawCircle(ix, iy, ((MainActivity) getContext()).dp(6.5f), p);
                p.setColor(0xFFFFFFFF); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(((MainActivity) getContext()).dp(9)); c.drawText(trap ? "S" : "D", ix, iy + ((MainActivity) getContext()).dp(3.2f), p);
            }
            for (int pi = 0; pi < marks.size(); pi++) {   // player markers: modern numbered pins (also on the small map, when inside it)
                float[] k = marks.get(pi);
                float mx = mv[0] * k[0] + mv[1] * k[1] + mv[2], my = mv[3] * k[0] + mv[4] * k[1] + mv[5];
                if (sq ? (mx < cx - r + ((MainActivity) getContext()).dp(8) || mx > cx + r - ((MainActivity) getContext()).dp(8) || my - ((MainActivity) getContext()).dp(34) < cy - r || my > cy + r - ((MainActivity) getContext()).dp(2)) : Math.hypot(mx - cx, my - cy) > r - ((MainActivity) getContext()).dp(4)) continue;
                float lift = 0f;
                if (k == dropMark) { float t = (System.currentTimeMillis() - dropT) / 500f; if (t < 1f) { lift = ((MainActivity) getContext()).dp(46) * (1f - t) * (1f - t); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.6f)); p.setColor((int) (150 * (1f - t)) << 24 | 0xFF3B30); c.drawCircle(mx, my, ((MainActivity) getContext()).dp(6) + ((MainActivity) getContext()).dp(26) * t, p); postInvalidateOnAnimation(); } else dropMark = null; }
                drawPin(c, mx, my, pi + 1, lift);
            }
            if (big) {   // + / - / find-car buttons, then the X (close) button
                for (int k = 0; k < 3; k++) roundBtn(c, xbX(), bbY(k), k);
                float bxX = xbX(), byX = xbY();
                p.setStyle(Paint.Style.FILL); p.setColor(0xCC10130E); c.drawCircle(bxX, byX, ((MainActivity) getContext()).dp(15), p);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.2f)); p.setColor(0xFFF2F2EC); c.drawCircle(bxX, byX, ((MainActivity) getContext()).dp(15), p);
                p.setStrokeWidth(((MainActivity) getContext()).dp(2.4f)); p.setStrokeCap(Paint.Cap.ROUND); float xo = ((MainActivity) getContext()).dp(5.5f);
                c.drawLine(bxX - xo, byX - xo, bxX + xo, byX + xo, p); c.drawLine(bxX - xo, byX + xo, bxX + xo, byX - xo, p);
            }
            final LanPlay net = ((MainActivity) getContext()).lan;
            if (net != null && net.inRoom()) for (LanPlay.Player fp : net.players()) {   // friends: coloured dot with the first letter (on the rim of the round map when they are out of range)
                if (fp.slot == net.mySlot || !fp.hasPose) continue;
                float fx = mv[0] * fp.x + mv[1] * fp.z + mv[2], fy = mv[3] * fp.x + mv[4] * fp.z + mv[5];
                final float lim = r - ((MainActivity) getContext()).dp(big ? 12 : 9), ddx = fx - cx, ddy = fy - cy; boolean edge = false;
                if (sq) { if (Math.abs(ddx) > lim || Math.abs(ddy) > lim) continue; }
                else { float dd = (float) Math.hypot(ddx, ddy); if (dd > lim) { fx = cx + ddx / dd * lim; fy = cy + ddy / dd * lim; edge = true; } }
                final float fr = ((MainActivity) getContext()).dp(big ? 8f : 6.5f) * (edge ? 0.8f : 1f); final int fc = 0xFF000000 | (fp.color & 0xFFFFFF);
                final float lum = (0.299f * ((fc >> 16) & 255) + 0.587f * ((fc >> 8) & 255) + 0.114f * (fc & 255)) / 255f;
                p.setStyle(Paint.Style.FILL); p.setColor(0x99000000); c.drawCircle(fx, fy, fr + ((MainActivity) getContext()).dp(2.4f), p);
                p.setColor(0xFFFFFFFF); c.drawCircle(fx, fy, fr + ((MainActivity) getContext()).dp(1.4f), p); p.setColor(fc); c.drawCircle(fx, fy, fr, p);
                if (fp.name.length() > 0) { p.setColor(lum > 0.6f ? 0xFF111111 : 0xFFFFFFFF); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(fr * 1.3f); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); c.drawText(LanPlay.initial(fp.name), fx, fy - (p.ascent() + p.descent()) / 2f, p); }
            }
            // the car: arrow (always up when zoomed; rotated by -heading on the whole map)
            float carX = cx, carY = cy;
            if (full) { carX = mv[0] * pose[0] + mv[1] * pose[1] + mv[2]; carY = mv[3] * pose[0] + mv[4] * pose[1] + mv[5]; }
            c.save(); c.translate(carX, carY); if (full) c.rotate((float) -Math.toDegrees(hd));
            float q = ((MainActivity) getContext()).dp(big ? 9 : 6.5f);
            float pulse = 0.5f + 0.5f * (float) Math.sin(System.currentTimeMillis() / 420.0);
            float cl = r * (big ? 0.30f : 0.50f), cw = cl * 0.55f;                      // view cone in front of the car
            cone.reset(); cone.moveTo(0, 0); cone.lineTo(-cw, -cl); cone.quadTo(0, -cl * 1.12f, cw, -cl); cone.close();
            p.setStyle(Paint.Style.FILL); p.setColor(0x33FFFFFF); c.drawPath(cone, p);
            float gr = q * (2.7f + 0.9f * pulse); gp.setAlpha((int) (200 - 90 * pulse));  // soft pulsing glow
            c.save(); c.scale(gr, gr); c.drawCircle(0, 0, 1f, gp); c.restore();
            arrow.reset(); arrow.moveTo(0, -q * 1.5f); arrow.lineTo(q * 0.9f, q); arrow.lineTo(0, q * 0.42f); arrow.lineTo(-q * 0.9f, q); arrow.close();
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(3.4f)); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(0xCC05080C); c.drawPath(arrow, p);   // dark outline for contrast
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); c.drawPath(arrow, p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.4f)); p.setColor(0xFFFF7A1A); c.drawPath(arrow, p);
            c.restore();
        }
    }
