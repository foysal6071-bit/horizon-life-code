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
import static com.sunny.car.MainActivity.*;

/** Home lobby (maps, profile, Play-with-Friends room, car / paint / wing pickers, garage). MainActivity extends this class. */
public abstract class LobbyBase extends Activity {
    // ---- state shared with MainActivity ----
    GLSurfaceView gl;
    SharedPreferences sp;
    FrameLayout rootView;
    boolean gameStarted = false, lobbyReady = false;
    final int[] cutPad = new int[4];
    FrameLayout lobbyUi;
    View loadingView, garageView, hudRoot;
    Handler loadH = new Handler();
    float gf(String k, float d) { return sp.getFloat(k, d); }
    int gi(String k, int d) { return sp.getInt(k, d); }
    boolean gb(String k, boolean d) { return sp.getBoolean(k, d); }
    void pf(String k, float v) { sp.edit().putFloat(k, v).apply(); }
    void pi(String k, int v) { sp.edit().putInt(k, v).apply(); }
    void pb(String k, boolean v) { sp.edit().putBoolean(k, v).apply(); }
    // ---- things the lobby needs from MainActivity ----
    abstract void makeGl();
    abstract void startGame(final FrameLayout outer);
    abstract void applyAll();
    abstract void openSettings();

    void popIn(View layer) {   // fade the whole layer in, and let its card grow from 90% to 100%
        layer.setAlpha(0f); layer.animate().alpha(1f).setDuration(180).start();
        if (layer instanceof android.view.ViewGroup) {
            android.view.ViewGroup vg = (android.view.ViewGroup) layer;
            for (int i = 0; i < vg.getChildCount(); i++) { View c = vg.getChildAt(i); c.setScaleX(0.9f); c.setScaleY(0.9f);
                c.animate().scaleX(1f).scaleY(1f).setDuration(230).setInterpolator(new android.view.animation.DecelerateInterpolator(1.6f)).start(); }
        }
    }
    void popOut(final FrameLayout g, final View layer) {   // shrink a little + fade, then remove (a second tap while closing does nothing)
        if (layer.getParent() != g || layer.getTag() != null) return;
        layer.setTag(Boolean.TRUE);
        if (layer instanceof android.view.ViewGroup) {
            android.view.ViewGroup vg = (android.view.ViewGroup) layer;
            for (int i = 0; i < vg.getChildCount(); i++) vg.getChildAt(i).animate().scaleX(0.94f).scaleY(0.94f).setDuration(130).start();
        }
        layer.animate().alpha(0f).setDuration(130).withEndAction(new Runnable() { public void run() { g.removeView(layer); } }).start();
    }
    void animateBar(final View bar, final float[] frac, final float to, long delay) {   // XP bar grows from empty to its value
        bar.postDelayed(new Runnable() { public void run() {
            android.animation.ValueAnimator va = android.animation.ValueAnimator.ofFloat(0f, to); va.setDuration(900);
            va.setInterpolator(new android.view.animation.DecelerateInterpolator(1.8f));
            va.addUpdateListener(new android.animation.ValueAnimator.AnimatorUpdateListener() { public void onAnimationUpdate(android.animation.ValueAnimator a) { frac[0] = (Float) a.getAnimatedValue(); bar.invalidate(); } });
            va.start(); } }, delay);
    }
    // simple 2D side view of the car in the chosen paint colour (lobby only)
    GradientDrawable lobbyPanel(float dn, int c1, int c2, float rad) {
        GradientDrawable d = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[]{c1, c2}); d.setCornerRadius(rad * dn); return d;
    }
    float lobbyScale = 1f;
    android.graphics.drawable.Drawable lobbyChip(float dn) {   // shared lobby button look: translucent dark, thin border, blue ripple
        GradientDrawable bg = lobbyPanel(dn, 0xD9181C25, 0xB3181C25, 8); bg.setStroke(Math.max(1, (int) dn), 0x26FFFFFF);
        return new android.graphics.drawable.RippleDrawable(android.content.res.ColorStateList.valueOf(0x446FD0FF), bg, null);
    }
    android.widget.ImageView lobbyIcon(int res) { android.widget.ImageView v = new android.widget.ImageView(this); v.setImageResource(res); return v; }
    static final String[] MAP_NAMES = {"Horizon Valley", "Straight Highway", "Alpine Pass", "Neon City", "Low Poly Racing"};
    TextView mapChip;   // lobby: shows the selected map above PLAY
    static int mapOk(int m) { return m == 4 ? 4 : Math.max(0, Math.min(1, m)); }   // maps that can be driven: 0, 1 and 4 (Low Poly Racing)
    String mapChipText() { return MAP_NAMES[mapOk(sp.getInt("map_idx", 0))]; }
    TextView lobbyText(String s, float sz, int col, boolean bold) {
        TextView t = new TextView(this); t.setText(s); t.setTextColor(col); t.setTextSize(sz * lobbyScale); t.setTypeface(Typeface.create("sans-serif-condensed", bold ? Typeface.BOLD : Typeface.NORMAL)); t.setShadowLayer(4, 0, 1, 0x99000000); return t;
    }
    void paintDot(View d, boolean on, float dn) {
        GradientDrawable gd = new GradientDrawable(); gd.setShape(GradientDrawable.OVAL); gd.setColor(0xFF000000 | ((Integer) d.getTag()).intValue());
        gd.setStroke((int) ((on ? 3 : 1.5f) * dn), on ? 0xFFFFFFFF : 0x99FFFFFF); d.setBackground(gd); d.setScaleX(on ? 1.15f : 1f); d.setScaleY(on ? 1.15f : 1f);
    }
    // ---- map selection (opened from the "Drive the Dream" banner) ----
    void lobbyMaps(final FrameLayout g, final float dn) {
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xEE0B0E14); layer.setClickable(true); layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        LinearLayout root = new LinearLayout(this); root.setOrientation(LinearLayout.VERTICAL); root.setPadding((int) (22 * dn), (int) (14 * dn), (int) (22 * dn), (int) (14 * dn));
        LinearLayout head = new LinearLayout(this); head.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout tt = new LinearLayout(this); tt.setOrientation(LinearLayout.VERTICAL);
        tt.addView(lobbyText("SELECT MAP", 22, Color.WHITE, true)); tt.addView(lobbyText("Choose where you want to drive", 12, 0xFF9AA3B2, false));
        head.addView(tt, new LinearLayout.LayoutParams(0, -2, 1f));
        FrameLayout x = new FrameLayout(this); x.setBackground(lobbyPanel(dn, 0xE62B2E36, 0xE61E2027, 12));
        TextView xt = lobbyText("\u2715", 16, Color.WHITE, true); xt.setGravity(Gravity.CENTER); x.addView(xt, new FrameLayout.LayoutParams(-1, -1));
        head.addView(x, new LinearLayout.LayoutParams((int) (44 * dn), (int) (44 * dn)));
        x.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } });
        root.addView(head);
        final String[] names = MAP_NAMES;
        final String[] info = {"Mountain roads, river, bridges and a village", "Endless winding road with solid guardrails", "Hairpins and tunnels in the snow", "Night streets, lights and traffic", "700 m low poly loop, super light for any phone"};
        final String[] tag = {"MIXED  \u00B7  12 km", "SPEED  \u00B7  endless", "DRIFT  \u00B7  9 km", "STREET  \u00B7  7 km", "ARCADE  \u00B7  700 m loop"};
        final int[][] col = {{0xFF2E7D5B, 0xFF123B2C}, {0xFF2D6FB3, 0xFF12304F}, {0xFF6B7FA0, 0xFF222B3D}, {0xFF8A3FC7, 0xFF241038}, {0xFFE8833A, 0xFF4A1F3D}};
        final int[] sel = {sp.getInt("map_idx", 0)};
        final LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL);
        final TextView[] btns = new TextView[5]; final FrameLayout[] cards = new FrameLayout[5];
        final Runnable[] refresh = new Runnable[1];
        for (int i = 0; i < 5; i++) {
            final int idx = i; final boolean open = i <= 1 || i == 4;
            FrameLayout c = new FrameLayout(this); cards[i] = c;
            LinearLayout col2 = new LinearLayout(this); col2.setOrientation(LinearLayout.VERTICAL);
            FrameLayout pic = new FrameLayout(this); pic.setBackground(new GradientDrawable(GradientDrawable.Orientation.TL_BR, col[i]));
            if (i <= 1 || i == 4) { android.widget.ImageView im = new android.widget.ImageView(this); im.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); im.setImageResource(i == 0 ? R.drawable.loading_bg : i == 1 ? R.drawable.map_highway : R.drawable.map_lowpoly); pic.addView(im, new FrameLayout.LayoutParams(-1, -1)); }
            TextView tg = lobbyText(tag[i], 13, Color.WHITE, true); tg.setPadding((int) (8 * dn), (int) (3 * dn), (int) (8 * dn), (int) (3 * dn)); tg.setBackground(lobbyPanel(dn, 0xCC000000, 0xCC000000, 8));
            FrameLayout.LayoutParams tgp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.START); tgp.setMargins((int) (8 * dn), (int) (8 * dn), 0, 0); pic.addView(tg, tgp);
            if (!open) { View dim = new View(this); dim.setBackgroundColor(0x88000000); pic.addView(dim, new FrameLayout.LayoutParams(-1, -1));
                TextView lk = lobbyText("\uD83D\uDD12", 44, Color.WHITE, false); lk.setGravity(Gravity.CENTER); pic.addView(lk, new FrameLayout.LayoutParams(-1, -1)); }
            col2.addView(pic, new LinearLayout.LayoutParams(-1, 0, 1f));
            LinearLayout tx = new LinearLayout(this); tx.setOrientation(LinearLayout.VERTICAL); tx.setPadding((int) (12 * dn), (int) (8 * dn), (int) (12 * dn), (int) (10 * dn));
            tx.addView(lobbyText(names[i], 24, Color.WHITE, true)); TextView d = lobbyText(info[i], 15, 0xFF9AA3B2, false); d.setMinLines(2); tx.addView(d);
            TextView b = lobbyText(open ? "SELECT" : "COMING SOON", 17, Color.WHITE, true); b.setGravity(Gravity.CENTER); btns[i] = b;
            LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, (int) (42 * dn)); bp.topMargin = (int) (8 * dn); tx.addView(b, bp);
            col2.addView(tx, new LinearLayout.LayoutParams(-1, -2));
            c.addView(col2, new FrameLayout.LayoutParams(-1, -1));
            if (open) c.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sel[0] = idx; sp.edit().putInt("map_idx", idx).apply(); refresh[0].run(); if (mapChip != null) mapChip.setText(mapChipText()); } });
            final android.util.DisplayMetrics dmm = getResources().getDisplayMetrics(); final float scrW = Math.max(dmm.widthPixels, dmm.heightPixels);
            LinearLayout.LayoutParams cp = new LinearLayout.LayoutParams((int) ((scrW - cutPad[0] - cutPad[2] - 44 * dn - 14 * dn) / 2f), -1); cp.rightMargin = (int) (14 * dn); row.addView(c, cp);   // 2 big maps per screen, swipe for the next 2
        }
        refresh[0] = new Runnable() { public void run() {
            for (int i = 0; i < 5; i++) {
                boolean on = sel[0] == i && (i <= 1 || i == 4);
                cards[i].setBackground(lobbyPanel(dn, on ? 0xFF2A3550 : 0xFF1E222B, on ? 0xFF1F2A44 : 0xFF171A21, 16));
                if (i <= 1 || i == 4) { btns[i].setText(on ? "\u2713  SELECTED" : "SELECT"); btns[i].setBackground(lobbyPanel(dn, on ? 0xFF2FA866 : 0xFF3A7BFF, on ? 0xFF1E7D4A : 0xFF2456C8, 12)); }
                else btns[i].setBackground(lobbyPanel(dn, 0xFF3A3F4B, 0xFF2D313B, 12));
            }
        } };
        refresh[0].run();
        android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(this); hs.setHorizontalScrollBarEnabled(false); hs.addView(row, new FrameLayout.LayoutParams(-2, -1));
        LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(-1, 0, 1f); hp.topMargin = (int) (12 * dn); root.addView(hs, hp);
        layer.addView(root, new FrameLayout.LayoutParams(-1, -1));
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }
    // ---- Play with Friends: local play over the same Wi-Fi / hotspot (no internet). Everyone in the lobby is listed; "+" sends an invitation ----
    boolean netIsBluetooth() {   // true when the only local link is Bluetooth tethering
        try { boolean bt = false; for (java.net.NetworkInterface ni : java.util.Collections.list(java.net.NetworkInterface.getNetworkInterfaces())) {
            if (!ni.isUp() || ni.isLoopback()) continue; String n = ni.getName();
            if (n.matches("(wlan|swlan|ap|softap|eth).*")) { for (java.net.InetAddress a : java.util.Collections.list(ni.getInetAddresses())) if (a instanceof java.net.Inet4Address && !a.isLoopbackAddress()) return false; }
            else if (n.matches("(bt-pan|bnep).*")) bt = true; }
            return bt; } catch (Throwable t) { return false; }
    }
    String localWifiIp() {
        try { for (java.net.NetworkInterface ni : java.util.Collections.list(java.net.NetworkInterface.getNetworkInterfaces())) {
            if (!ni.isUp() || ni.isLoopback() || !ni.getName().matches("(wlan|swlan|ap|softap|eth|bt-pan|bnep|rndis).*")) continue;   // Wi-Fi / hotspot / Bluetooth tethering / USB tethering, not mobile data
            for (java.net.InetAddress a : java.util.Collections.list(ni.getInetAddresses())) if (a instanceof java.net.Inet4Address && !a.isLoopbackAddress()) return a.getHostAddress();
        } } catch (Throwable t) { }
        return null;
    }
    // ---- profile picture: chosen from the gallery, cropped to a small square JPEG, saved, and sent to the other players (LanPlay) ----
    boolean avLoaded; Bitmap myAvatarBmp; byte[] myAvatarJpg;
    final java.util.HashMap<String, Bitmap> avBmp = new java.util.HashMap<>(); final java.util.HashMap<String, String> avBmpKey = new java.util.HashMap<>();
    android.widget.ImageView chipAv; View chipAvIcon; Runnable profRefresh; View profLayer;
    void ensureAvatarLoaded() {
        if (avLoaded) return; avLoaded = true;
        try { java.io.File f = new java.io.File(getFilesDir(), "avatar.jpg");
            if (f.exists()) { java.io.FileInputStream in = new java.io.FileInputStream(f); java.io.ByteArrayOutputStream bo = new java.io.ByteArrayOutputStream(); byte[] b = new byte[4096]; int n; while ((n = in.read(b)) > 0) bo.write(b, 0, n); in.close();
                myAvatarJpg = bo.toByteArray(); myAvatarBmp = BitmapFactory.decodeByteArray(myAvatarJpg, 0, myAvatarJpg.length); if (myAvatarBmp == null) myAvatarJpg = null; }
        } catch (Throwable t) { }
    }
    android.widget.ImageView circleImg(Bitmap b) {
        android.widget.ImageView v = new android.widget.ImageView(this); v.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); if (b != null) v.setImageBitmap(b);
        v.setOutlineProvider(new android.view.ViewOutlineProvider() { public void getOutline(View vw, android.graphics.Outline o) { o.setOval(0, 0, vw.getWidth(), vw.getHeight()); } }); v.setClipToOutline(true); return v;
    }
    /** another player's picture as a bitmap (null while it has not arrived or they have none) */
    Bitmap peerAvatar(String pid) {
        LanPlay p = lan; if (p == null || pid == null || pid.length() == 0) return null;
        if (pid.equals(p.id)) return myAvatarBmp;
        String k = p.avatarKey(pid); if (k == null) { avBmp.remove(pid); avBmpKey.remove(pid); return null; }
        if (!k.equals(avBmpKey.get(pid))) { byte[] b = p.avatarOf(pid); Bitmap bm = b == null ? null : BitmapFactory.decodeByteArray(b, 0, b.length); if (bm == null) return null; avBmp.put(pid, bm); avBmpKey.put(pid, k); }
        return avBmp.get(pid);
    }
    void pickAvatar() {
        try { android.content.Intent i = new android.content.Intent(android.content.Intent.ACTION_GET_CONTENT); i.setType("image/*"); i.addCategory(android.content.Intent.CATEGORY_OPENABLE);
            startActivityForResult(android.content.Intent.createChooser(i, "Choose profile picture"), 7101); } catch (Throwable t) { toast("No gallery app found"); }
    }
    @Override protected void onActivityResult(int rc, int res, android.content.Intent data) {
        super.onActivityResult(rc, res, data);
        if (rc == 7101 && res == RESULT_OK && data != null && data.getData() != null) setAvatarFrom(data.getData());
    }
    void setAvatarFrom(android.net.Uri uri) {
        try {
            BitmapFactory.Options o = new BitmapFactory.Options(); o.inJustDecodeBounds = true;
            java.io.InputStream in = getContentResolver().openInputStream(uri); BitmapFactory.decodeStream(in, null, o); in.close();
            int sample = 1; while (Math.min(o.outWidth, o.outHeight) / (sample * 2) >= 640) sample *= 2;
            o = new BitmapFactory.Options(); o.inSampleSize = sample;
            in = getContentResolver().openInputStream(uri); Bitmap src = BitmapFactory.decodeStream(in, null, o); in.close();
            if (src == null) { toast("Could not open that picture"); return; }
            int rot = 0; try { in = getContentResolver().openInputStream(uri); int ori = new android.media.ExifInterface(in).getAttributeInt(android.media.ExifInterface.TAG_ORIENTATION, 1); in.close(); rot = ori == 6 ? 90 : ori == 3 ? 180 : ori == 8 ? 270 : 0; } catch (Throwable t) { }
            if (rot != 0) { Matrix rm = new Matrix(); rm.setRotate(rot); src = Bitmap.createBitmap(src, 0, 0, src.getWidth(), src.getHeight(), rm, true); }
            showCropper(src);
        } catch (Throwable t) { toast("Could not use that picture"); }
    }
    // the round crop screen (like Facebook): drag and pinch the photo behind a circle, then Done
    void showCropper(final Bitmap full) {
        if (!(garageView instanceof FrameLayout)) { int side = Math.min(full.getWidth(), full.getHeight()); saveAvatar(Bitmap.createScaledBitmap(Bitmap.createBitmap(full, (full.getWidth() - side) / 2, (full.getHeight() - side) / 2, side, side), 96, 96, true)); return; }
        final FrameLayout g = (FrameLayout) garageView; final float dn = getResources().getDisplayMetrics().density * lobbyScale;
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xFF0B0E14); layer.setClickable(true); layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        final CropView cv = new CropView(this, full); layer.addView(cv, new FrameLayout.LayoutParams(-1, -1));
        final FrameLayout page = new FrameLayout(this); layer.addView(page, new FrameLayout.LayoutParams((int) (800 * dn), (int) (360 * dn), Gravity.CENTER));
        TextView t = lobbyText("ADJUST PHOTO", 15, Color.WHITE, true); t.setLetterSpacing(0.08f); t.setShadowLayer(0, 0, 0, 0); roomPut(page, t, dn, 40, 22, 300, 24);
        TextView h = lobbyText("Drag and pinch to fit it inside the circle", 11, 0xFFB8C2D2, false); h.setShadowLayer(0, 0, 0, 0); roomPut(page, h, dn, 40, 48, 320, 16);
        RoomBtn cancel = new RoomBtn(LobbyBase.this, dn, 14, R.drawable.ic_room_close, 18, "CANCEL", 15); cancel.styleChip(); roomPut(page, cancel, dn, 612, 196, 168, 54);
        RoomBtn done = new RoomBtn(LobbyBase.this, dn, 14, R.drawable.ic_room_check, 20, "DONE", 17); done.styleGreen(); roomPut(page, done, dn, 612, 258, 168, 54);
        cancel.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { g.removeView(layer); } });
        done.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { Bitmap out = cv.result(); g.removeView(layer); saveAvatar(out); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1));
    }
    void saveAvatar(Bitmap out) {
        try {
            java.io.ByteArrayOutputStream bo = new java.io.ByteArrayOutputStream(); int q = 85;
            do { bo.reset(); out.compress(Bitmap.CompressFormat.JPEG, q, bo); q -= 8; } while (bo.size() > 5000 && q > 30);   // small enough to send to friends in a few packets
            byte[] jpg = bo.toByteArray(); java.io.FileOutputStream fo = new java.io.FileOutputStream(new java.io.File(getFilesDir(), "avatar.jpg")); fo.write(jpg); fo.close();
            myAvatarJpg = jpg; myAvatarBmp = BitmapFactory.decodeByteArray(jpg, 0, jpg.length); avLoaded = true;
            if (lan != null) lan.setAvatar(jpg);
            refreshAvatars();
        } catch (Throwable t) { toast("Could not save the picture"); }
    }
    void clearAvatar() {
        try { new java.io.File(getFilesDir(), "avatar.jpg").delete(); } catch (Throwable t) { }
        myAvatarJpg = null; myAvatarBmp = null; if (lan != null) lan.setAvatar(null); refreshAvatars();
    }
    void refreshAvatars() {
        if (chipAv != null) { if (myAvatarBmp != null) chipAv.setImageBitmap(myAvatarBmp); chipAv.setVisibility(myAvatarBmp != null ? View.VISIBLE : View.GONE); if (chipAvIcon != null) chipAvIcon.setVisibility(myAvatarBmp != null ? View.GONE : View.VISIBLE); }
        if (profRefresh != null) profRefresh.run();
    }
    // ---- profile page (tap the profile at the top left of the lobby) ----
    void lobbyProfile(final FrameLayout g, final float dn) {
        if (profLayer != null && profLayer.getParent() == g) return;
        final FrameLayout layer = new FrameLayout(this); profLayer = layer; layer.setBackgroundColor(0xE60B0E14); layer.setClickable(true); layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        final int MUTED = 0xFF8D96A6;
        final FrameLayout page = new FrameLayout(this); layer.addView(page, new FrameLayout.LayoutParams((int) (800 * dn), (int) (360 * dn), Gravity.CENTER));
        GradientDrawable lb = lobbyPanel(dn, 0xF2191D26, 0xF2141820, 16); lb.setStroke(Math.max(1, (int) dn), 0x26FFFFFF); FrameLayout left = new FrameLayout(this); left.setBackground(lb); left.setClickable(true); roomPut(page, left, dn, 40, 22, 250, 316);
        GradientDrawable rb = lobbyPanel(dn, 0xF2191D26, 0xF2141820, 16); rb.setStroke(Math.max(1, (int) dn), 0x26FFFFFF); FrameLayout right = new FrameLayout(this); right.setBackground(rb); right.setClickable(true); roomPut(page, right, dn, 306, 22, 420, 316);
        // ---- left: picture, name, level ----
        final String nm = playerName();
        final FrameLayout avFl = new FrameLayout(this); avFl.setBackground(roomOval(dn, 0xFF4A8BFF, 0xFF2456C8, 0xCCFFFFFF, 3f, false));
        final TextView ini = lobbyText(LanPlay.initial(nm), 58, Color.WHITE, true); ini.setGravity(Gravity.CENTER); ini.setShadowLayer(0, 0, 0, 0); avFl.addView(ini, new FrameLayout.LayoutParams(-1, -1));
        final android.widget.ImageView pic = circleImg(null); FrameLayout.LayoutParams plp = new FrameLayout.LayoutParams(-1, -1); plp.setMargins((int) (3 * dn), (int) (3 * dn), (int) (3 * dn), (int) (3 * dn)); avFl.addView(pic, plp);
        roomPut(page, avFl, dn, 97, 44, 136, 136); avFl.setClickable(true);
        View.OnClickListener pick = new View.OnClickListener() { public void onClick(View v) { pickAvatar(); } };
        avFl.setOnClickListener(pick);
        RoomBtn pen = new RoomBtn(LobbyBase.this, dn, 18, R.drawable.ic_room_edit, 17, "", 12); pen.style(0xFF1E232D, 0xFF171B24, 0x55FFFFFF, Color.WHITE, 1f); roomPut(page, pen, dn, 196, 146, 36, 36); pen.setOnClickListener(pick);
        TextView name = lobbyText(nm, 22, Color.WHITE, true); name.setGravity(Gravity.CENTER); name.setShadowLayer(0, 0, 0, 0); name.setSingleLine(true); roomPut(page, name, dn, 50, 190, 230, 30);
        profName = name; profInitial = ini;
        View.OnClickListener rename = new View.OnClickListener() { public void onClick(View v) { askName(false); } };
        name.setClickable(true); name.setOnClickListener(rename);
        RoomBtn namePen = new RoomBtn(LobbyBase.this, dn, 14, R.drawable.ic_room_edit, 14, "", 12); namePen.styleChip(); roomPut(page, namePen, dn, 250, 30, 32, 30); namePen.setOnClickListener(rename);
        final int lvl = sp.getInt("player_lvl", 1), xp = Math.max(0, Math.min(100, sp.getInt("player_xp", 0)));
        TextView lv = lobbyText("LEVEL " + lvl, 11, MUTED, false); lv.setLetterSpacing(0.1f); lv.setGravity(Gravity.CENTER); lv.setShadowLayer(0, 0, 0, 0); roomPut(page, lv, dn, 40, 222, 250, 16);
        final float[] xpAnim = {0f}; final View bar = new View(this) { final Paint bp = new Paint(Paint.ANTI_ALIAS_FLAG);
            @Override protected void onDraw(Canvas c) { float w = getWidth(), h = getHeight(); bp.setColor(0x33FFFFFF); c.drawRoundRect(new RectF(0, 0, w, h), h / 2, h / 2, bp);
                bp.setShader(new LinearGradient(0, 0, w, 0, 0xFF4A8BFF, 0xFF6FD0FF, Shader.TileMode.CLAMP)); c.drawRoundRect(new RectF(0, 0, Math.max(h, w * xpAnim[0]), h), h / 2, h / 2, bp); bp.setShader(null); } };
        roomPut(page, bar, dn, 62, 246, 206, 8); animateBar(bar, xpAnim, Math.min(1f, xp / 100f), 250);
        TextView xl = lobbyText("XP", 10, MUTED, false); xl.setShadowLayer(0, 0, 0, 0); roomPut(page, xl, dn, 62, 258, 60, 14);
        TextView xr = lobbyText(xp + " / 100", 10, MUTED, false); xr.setShadowLayer(0, 0, 0, 0); xr.setGravity(Gravity.END); roomPut(page, xr, dn, 168, 258, 100, 14);
        final RoomBtn change = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_edit, 15, "CHANGE PHOTO", 12); change.styleChip(); roomPut(page, change, dn, 62, 290, 206, 34); change.setOnClickListener(pick);
        final RoomBtn remove = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_close, 14, "", 12); remove.styleChip(); roomPut(page, remove, dn, 230, 290, 38, 34); remove.setVisibility(View.GONE);
        remove.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { clearAvatar(); } });
        // ---- right: numbers + achievements ----
        TextView ph = lobbyText("PROFILE", 14, Color.WHITE, true); ph.setLetterSpacing(0.08f); ph.setShadowLayer(0, 0, 0, 0); ph.setGravity(Gravity.CENTER_VERTICAL); roomPut(page, ph, dn, 330, 36, 200, 24);
        final int best = sp.getInt("best_drift", 0);
        String[] sl = {"BEST DRIFT", "DISTANCE", "COINS", "GEMS"}, sv = {String.valueOf(best), sp.getInt("dist_km", 0) + " km", String.valueOf(sp.getInt("coins", 0)), String.valueOf(sp.getInt("gems", 0))}; int[] sc = {0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFC83A, 0xFF6FD0FF};
        for (int i = 0; i < 4; i++) {
            FrameLayout cell = new FrameLayout(this); cell.setBackground(lobbyPanel(dn, 0x14FFFFFF, 0x14FFFFFF, 12)); roomPut(page, cell, dn, 330 + i * 95, 66, 87, 58);
            TextView a = lobbyText(sl[i], 9.5f, MUTED, false); a.setLetterSpacing(0.06f); a.setShadowLayer(0, 0, 0, 0); a.setSingleLine(true); roomPut(cell, a, dn, 11, 9, 76, 14);
            TextView b = lobbyText(sv[i], 19, sc[i], true); b.setShadowLayer(0, 0, 0, 0); b.setSingleLine(true); b.setGravity(Gravity.CENTER_VERTICAL); roomPut(cell, b, dn, 11, 24, 76, 28);
        }
        TextView ah = lobbyText("ACHIEVEMENTS", 13, Color.WHITE, true); ah.setLetterSpacing(0.08f); ah.setShadowLayer(0, 0, 0, 0); roomPut(page, ah, dn, 330, 144, 200, 20);
        String[] an = {"Drift 500 points in one run", "Reach 200 km/h", "Complete a lap of the valley"}; boolean[] ad = {best >= 500, false, false}; int done = 0;
        for (int i = 0; i < 3; i++) {
            if (ad[i]) done++;
            FrameLayout row = new FrameLayout(this); row.setBackground(lobbyPanel(dn, 0x14FFFFFF, 0x14FFFFFF, 12)); roomPut(page, row, dn, 330, 170 + i * 44, 372, 38);
            android.widget.ImageView dot = new android.widget.ImageView(this); dot.setPadding((int) (5 * dn), (int) (5 * dn), (int) (5 * dn), (int) (5 * dn)); if (ad[i]) dot.setImageResource(R.drawable.ic_room_check);
            dot.setBackground(ad[i] ? roomOval(dn, 0xFF35B874, 0xFF1E7D4A, 0, 0, false) : roomOval(dn, 0x1AFFFFFF, 0x1AFFFFFF, 0, 0, false)); roomPut(row, dot, dn, 10, 6, 26, 26);
            TextView t = lobbyText(an[i], 12, ad[i] ? Color.WHITE : 0xFFD6D8DE, true); t.setShadowLayer(0, 0, 0, 0); t.setSingleLine(true); t.setGravity(Gravity.CENTER_VERTICAL); roomPut(row, t, dn, 46, 0, 230, 38);
            TextView s = lobbyText(ad[i] ? "DONE" : "LOCKED", 10, ad[i] ? 0xFF4ADE80 : MUTED, true); s.setLetterSpacing(0.08f); s.setShadowLayer(0, 0, 0, 0); s.setGravity(Gravity.CENTER_VERTICAL | Gravity.END); roomPut(row, s, dn, 282, 0, 80, 38);
        }
        TextView ac = lobbyText(done + " / 3", 11, MUTED, false); ac.setShadowLayer(0, 0, 0, 0); ac.setGravity(Gravity.END); roomPut(page, ac, dn, 630, 146, 72, 16);
        // ---- close ----
        RoomBtn x = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_close, 18, "", 12); x.styleChip(); roomPut(page, x, dn, 742, 10, 40, 40);
        x.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { profRefresh = null; popOut(g, layer); } });
        profRefresh = new Runnable() { public void run() {
            boolean has = myAvatarBmp != null; if (has) pic.setImageBitmap(myAvatarBmp); pic.setVisibility(has ? View.VISIBLE : View.GONE); ini.setVisibility(has ? View.GONE : View.VISIBLE);
            remove.setVisibility(has ? View.VISIBLE : View.GONE); change.setLayoutParams(sizeLp(dn, 62, 290, has ? 160 : 206, 34)); change.label.setText(has ? "CHANGE PHOTO" : "ADD PHOTO"); } };
        profRefresh.run();
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }
    FrameLayout.LayoutParams sizeLp(float dn, int x, int y, int w, int h) { FrameLayout.LayoutParams p = new FrameLayout.LayoutParams((int) (w * dn), (int) (h * dn)); p.leftMargin = (int) (x * dn); p.topMargin = (int) (y * dn); return p; }
    // layout on a 800 x 360 design screen: room card with 6 player seats (left), close button top right, Invite + Start / Ready (right); Invite slides in the list of players
    void roomPut(FrameLayout page, View v, float dn, int x, int y, int w, int h) { FrameLayout.LayoutParams p = new FrameLayout.LayoutParams((int) (w * dn), (int) (h * dn)); p.leftMargin = (int) (x * dn); p.topMargin = (int) (y * dn); page.addView(v, p); }
    // one button look for the whole room: rounded, thin border, ripple, small press-in, optional white icon + label
    // room panels slide in from the right and fade; the tag holds where a panel is heading (it stays VISIBLE while it slides out)
    boolean panelOpen(View v) { return v.getVisibility() == View.VISIBLE && !Boolean.FALSE.equals(v.getTag()); }
    void panelShow(final View v, boolean open, float dn) {
        if (panelOpen(v) == open) return; v.setTag(Boolean.valueOf(open)); v.animate().cancel();
        if (open) { if (v.getVisibility() != View.VISIBLE) { v.setAlpha(0f); v.setTranslationX(60f * dn); v.setVisibility(View.VISIBLE); }
            v.animate().alpha(1f).translationX(0f).setStartDelay(60).setDuration(300).setInterpolator(new android.view.animation.DecelerateInterpolator(2f)).withEndAction(null).start(); }
        else v.animate().alpha(0f).translationX(60f * dn).setStartDelay(0).setDuration(220).setInterpolator(new android.view.animation.AccelerateInterpolator(1.4f)).withEndAction(new Runnable() { public void run() { if (Boolean.FALSE.equals(v.getTag())) v.setVisibility(View.GONE); } }).start();
    }
    void roomSide(View box, View side, float dn, boolean open) { if (panelOpen(side) == open) return; panelShow(side, open, dn); if (open) { try { ((android.view.inputmethod.InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE)).hideSoftInputFromWindow(side.getWindowToken(), 0); } catch (Throwable t) { } } }   // player list opens beside the card
    GradientDrawable roomOval(float dn, int top, int bottom, int stroke, float strokeDp, boolean dashed) {
        GradientDrawable d = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{top, bottom}); d.setShape(GradientDrawable.OVAL);
        if (stroke != 0) { if (dashed) d.setStroke((int) (strokeDp * dn), stroke, 5 * dn, 4 * dn); else d.setStroke((int) (strokeDp * dn), stroke); }
        return d;
    }
    void lobbyRoom(final FrameLayout g, final float dn) {
        if (roomLayer != null && roomLayer.getParent() == g) return;
        goOnline(); getWindow().setSoftInputMode(android.view.WindowManager.LayoutParams.SOFT_INPUT_ADJUST_PAN);   // the keyboard pans the screen instead of squeezing the card
        final FrameLayout layer = new FrameLayout(this); roomLayer = layer; layer.setBackgroundColor(0xE60B0E14); layer.setClickable(true); layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        final int MUTED = 0xFF8D96A6, GREEN = 0xFF4ADE80;
        final FrameLayout page = new FrameLayout(this); layer.addView(page, new FrameLayout.LayoutParams((int) (800 * dn), (int) (360 * dn), Gravity.CENTER));
        // ---- room card ----
        final FrameLayout box = new FrameLayout(this); GradientDrawable bb = lobbyPanel(dn, 0xF2191D26, 0xF2141820, 18); bb.setStroke(Math.max(1, (int) dn), 0x26FFFFFF); box.setBackground(bb); box.setClickable(true);
        roomPut(page, box, dn, 55, 22, 430, 318);   // card on the left; the player list opens beside it
        TextView title = lobbyText("PLAY WITH FRIENDS", 15, Color.WHITE, true); title.setLetterSpacing(0.08f); title.setShadowLayer(0, 0, 0, 0); title.setSingleLine(true); title.setGravity(Gravity.CENTER_VERTICAL); roomPut(box, title, dn, 22, 14, 260, 24);
        final TextView count = lobbyText("", 12, 0xFFD6D8DE, true); count.setGravity(Gravity.CENTER); count.setShadowLayer(0, 0, 0, 0); count.setBackground(lobbyPanel(dn, 0x22FFFFFF, 0x22FFFFFF, 12)); roomPut(box, count, dn, 346, 14, 62, 24);
        final TextView chip = lobbyText("", 11, MUTED, false); chip.setShadowLayer(0, 0, 0, 0); chip.setSingleLine(true); chip.setGravity(Gravity.CENTER_VERTICAL); chip.setCompoundDrawablePadding((int) (6 * dn)); roomPut(box, chip, dn, 22, 40, 240, 16);
        final TextView mapTv = lobbyText("", 11, MUTED, false); mapTv.setShadowLayer(0, 0, 0, 0); mapTv.setSingleLine(true); mapTv.setGravity(Gravity.CENTER_VERTICAL | Gravity.END); roomPut(box, mapTv, dn, 240, 40, 168, 16);
        View div = new View(this); div.setBackgroundColor(0x1AFFFFFF); roomPut(box, div, dn, 22, 64, 386, 1);
        final FrameLayout[] seat = new FrameLayout[LanPlay.MAX]; final TextView[] seatInit = new TextView[LanPlay.MAX], seatName = new TextView[LanPlay.MAX];
        final android.widget.ImageView[] seatAdd = new android.widget.ImageView[LanPlay.MAX], seatOk = new android.widget.ImageView[LanPlay.MAX]; final int[] seatKey = new int[LanPlay.MAX]; final android.widget.ImageView[] seatImg = new android.widget.ImageView[LanPlay.MAX]; final Bitmap[] seatBm = new Bitmap[LanPlay.MAX];
        for (int i = 0; i < LanPlay.MAX; i++) {
            int cx = 42 + (i % 3) * 143, cy = 74 + (i / 3) * 86;
            FrameLayout s = new FrameLayout(this); seat[i] = s;
            TextView in = lobbyText("", 22, Color.WHITE, true); in.setGravity(Gravity.CENTER); in.setShadowLayer(0, 0, 0, 0); seatInit[i] = in; s.addView(in, new FrameLayout.LayoutParams(-1, -1));
            android.widget.ImageView im = circleImg(null); im.setVisibility(View.GONE); seatImg[i] = im; FrameLayout.LayoutParams ilp = new FrameLayout.LayoutParams(-1, -1); ilp.setMargins((int) (3 * dn), (int) (3 * dn), (int) (3 * dn), (int) (3 * dn)); s.addView(im, ilp);
            android.widget.ImageView ad = new android.widget.ImageView(this); ad.setImageResource(R.drawable.ic_room_invite); ad.setAlpha(0.5f); seatAdd[i] = ad; s.addView(ad, new FrameLayout.LayoutParams((int) (24 * dn), (int) (24 * dn), Gravity.CENTER));
            android.widget.ImageView ok = new android.widget.ImageView(this); ok.setImageResource(R.drawable.ic_room_check); ok.setPadding((int) (3 * dn), (int) (3 * dn), (int) (3 * dn), (int) (3 * dn)); ok.setBackground(roomOval(dn, 0xFF35B874, 0xFF1E7D4A, 0xFF171B23, 2f, false)); ok.setVisibility(View.GONE); seatOk[i] = ok;
            s.addView(ok, new FrameLayout.LayoutParams((int) (22 * dn), (int) (22 * dn), Gravity.BOTTOM | Gravity.END));
            roomPut(box, s, dn, cx, cy, 60, 60);
            TextView nm = lobbyText("", 12, MUTED, false); nm.setGravity(Gravity.CENTER); nm.setSingleLine(true); nm.setShadowLayer(0, 0, 0, 0); nm.setEllipsize(android.text.TextUtils.TruncateAt.END); seatName[i] = nm; roomPut(box, nm, dn, cx - 35, cy + 66, 130, 18);
        }
        final TextView note = lobbyText("", 11, MUTED, false); note.setGravity(Gravity.CENTER); note.setShadowLayer(0, 0, 0, 0); roomPut(box, note, dn, 0, 246, 430, 16);
        // ---- close ----
        RoomBtn x = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_close, 18, "", 12); x.styleChip(); roomPut(page, x, dn, 742, 27, 38, 38);   // right edge lines up with the chat panel, centred on the title row
        x.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (lan != null) lan.leave(); popOut(g, layer); } });
        // ---- invite + start / ready ----
        final RoomBtn plus = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_invite, 20, "INVITE", 15); plus.stylePrimary(); roomPut(box, plus, dn, 22, 270, 187, 38);   // Invite bottom left, Start bottom right, inside the card
        final RoomBtn go = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_play, 18, "START", 15); roomPut(box, go, dn, 221, 270, 187, 38);
        // ---- room chat (right of the card; the player list slides over it) ----
        final FrameLayout chatBox = new FrameLayout(this); GradientDrawable cbg = lobbyPanel(dn, 0xFA1E232D, 0xFA171B24, 18); cbg.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); chatBox.setBackground(cbg); chatBox.setClickable(true); roomPut(page, chatBox, dn, 500, 66, 280, 274); chatBox.setVisibility(View.GONE);   // closed until the chat button is tapped
        TextView cth = lobbyText("ROOM CHAT", 13, Color.WHITE, true); cth.setLetterSpacing(0.08f); cth.setShadowLayer(0, 0, 0, 0); cth.setGravity(Gravity.CENTER_VERTICAL); roomPut(chatBox, cth, dn, 18, 12, 150, 32);
        View cdiv = new View(this); cdiv.setBackgroundColor(0x1AFFFFFF); roomPut(chatBox, cdiv, dn, 14, 54, 252, 1);
        final RoomBtn chatX = new RoomBtn(LobbyBase.this, dn, 10, R.drawable.ic_room_close, 14, "", 12); chatX.styleChip(); roomPut(chatBox, chatX, dn, 234, 12, 32, 32);
        final ScrollView chatSc = new ScrollView(this); chatSc.setVerticalScrollBarEnabled(false); chatSc.setOverScrollMode(View.OVER_SCROLL_NEVER); final LinearLayout chatList = new LinearLayout(this); chatList.setOrientation(LinearLayout.VERTICAL); chatList.setPadding((int) (4 * dn), (int) (4 * dn), (int) (4 * dn), 0); chatSc.addView(chatList); roomPut(chatBox, chatSc, dn, 10, 62, 260, 164);
        final android.widget.EditText chatIn = new android.widget.EditText(this); chatIn.setHint("Message"); chatIn.setHintTextColor(MUTED); chatIn.setTextColor(Color.WHITE); chatIn.setTextSize(12f * lobbyScale); chatIn.setTypeface(Typeface.create("sans-serif-condensed", Typeface.NORMAL)); chatIn.setSingleLine(true);
        chatIn.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(120)}); chatIn.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_SEND | android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        chatIn.setBackground(lobbyPanel(dn, 0x14FFFFFF, 0x14FFFFFF, 12)); chatIn.setPadding((int) (12 * dn), 0, (int) (12 * dn), 0); roomPut(chatBox, chatIn, dn, 10, 232, 204, 34);
        final RoomBtn chatSend = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_send, 18, "", 12); chatSend.stylePrimary(); roomPut(chatBox, chatSend, dn, 220, 232, 50, 34);
        final Runnable sendChat = new Runnable() { public void run() { String t = chatIn.getText().toString().trim(); if (t.length() == 0 || lan == null) return; if (!lan.inRoom()) { toast("Invite a friend first"); return; } lan.say(t); chatIn.setText(""); } };
        chatSend.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sendChat.run(); } });
        chatIn.setOnEditorActionListener(new TextView.OnEditorActionListener() { public boolean onEditorAction(TextView v, int a, KeyEvent e) { if (a == android.view.inputmethod.EditorInfo.IME_ACTION_SEND) { sendChat.run(); return true; } return false; } });
        final String[] chatKey = {""};
        // ---- player list (opens from Invite) ----
        final FrameLayout side = new FrameLayout(this); GradientDrawable sb = lobbyPanel(dn, 0xFA1E232D, 0xFA171B24, 18); sb.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); side.setBackground(sb); side.setClickable(true); side.setVisibility(View.GONE);
        roomPut(page, side, dn, 500, 66, 280, 274);
        TextView ph = lobbyText("NEARBY PLAYERS", 13, Color.WHITE, true); ph.setLetterSpacing(0.08f); ph.setShadowLayer(0, 0, 0, 0); ph.setGravity(Gravity.CENTER_VERTICAL); roomPut(side, ph, dn, 18, 12, 150, 32);
        RoomBtn sx = new RoomBtn(LobbyBase.this, dn, 10, R.drawable.ic_room_close, 14, "", 12); sx.styleChip(); roomPut(side, sx, dn, 234, 12, 32, 32);
        View sdiv = new View(this); sdiv.setBackgroundColor(0x1AFFFFFF); roomPut(side, sdiv, dn, 14, 54, 252, 1);
        ScrollView sc = new ScrollView(this); sc.setVerticalScrollBarEnabled(false); sc.setOverScrollMode(View.OVER_SCROLL_NEVER); final LinearLayout list = new LinearLayout(this); list.setOrientation(LinearLayout.VERTICAL); sc.addView(list); roomPut(side, sc, dn, 10, 62, 260, 204);
        // ---- chat button (top right, left of close): opens / closes the chat; red dot = unread message ----
        final RoomBtn chatBtn = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_chat, 18, "", 12); chatBtn.styleChip(); roomPut(page, chatBtn, dn, 696, 27, 38, 38);
        final RoomBtn micBtn = new RoomBtn(LobbyBase.this, dn, 12, 0, 0, "\uD83C\uDFA4", 15); micBtn.styleMuted(); roomPut(page, micBtn, dn, 652, 27, 38, 38);       // voice chat: microphone
        final RoomBtn spkBtn = new RoomBtn(LobbyBase.this, dn, 12, 0, 0, "\uD83D\uDD0A", 15); spkBtn.styleChip(); roomPut(page, spkBtn, dn, 608, 27, 38, 38);       // voice chat: hear / mute the friends
        micBtn.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { toggleMic(); } });
        spkBtn.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { toggleSpk(); } });
        final View chatDot = new View(this); GradientDrawable cdd = new GradientDrawable(); cdd.setShape(GradientDrawable.OVAL); cdd.setColor(0xFFEF4444); cdd.setStroke(Math.max(1, (int) (1.5f * dn)), 0xFF171B23); chatDot.setBackground(cdd); chatDot.setVisibility(View.GONE); roomPut(page, chatDot, dn, 724, 24, 12, 12);
        final int[] seen = {0};
        chatX.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { chatBtn.performClick(); } });
        // the card sits in the middle while chat and player list are closed, and slides left when one of them opens
        final float[] cur = {130f * dn}; box.setTranslationX(cur[0]);
        final Runnable fit = new Runnable() { public void run() { float t = (panelOpen(chatBox) || panelOpen(side)) ? 0f : 130f * dn; if (cur[0] != t) { cur[0] = t; box.animate().translationX(t).setDuration(320).setInterpolator(new android.view.animation.DecelerateInterpolator(2f)).start(); } } };
        chatBtn.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            if (!panelOpen(chatBox)) {
                roomSide(box, side, dn, false); panelShow(chatBox, true, dn); chatBtn.stylePrimary(); chatDot.setVisibility(View.GONE); if (lan != null) seen[0] = lan.chatLog().size();
                chatSc.post(new Runnable() { public void run() { chatSc.fullScroll(View.FOCUS_DOWN); } });
            } else {
                panelShow(chatBox, false, dn); chatBtn.styleChip();
                try { ((android.view.inputmethod.InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE)).hideSoftInputFromWindow(chatIn.getWindowToken(), 0); } catch (Throwable t) { }
            }
            fit.run(); } });
        sx.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { roomSide(box, side, dn, false); fit.run(); } });
        layer.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { roomSide(box, side, dn, false); fit.run(); } });
        final View.OnClickListener openList = new View.OnClickListener() { public void onClick(View v) { if (lan != null && (!lan.inRoom() || lan.hosting)) { roomSide(box, side, dn, true); fit.run(); } } };
        plus.setOnClickListener(openList);
        go.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (lan == null) return; if (!lan.inRoom()) toast("Tap Invite to add a friend"); else if (!lan.hosting) lan.setReady(!lan.isReady()); else if (lan.canStart()) lan.start(); else toast(lan.players().size() < 2 ? "Wait for a friend to join first" : "Everyone must be ready to start"); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
        loadH.post(new Runnable() { String shown = null; public void run() {
            if (layer.getParent() != g || garageView != g) return;
            String ip = localWifiIp(); chip.setText(ip != null ? (netIsBluetooth() ? "Bluetooth connected" : "Network connected") + "  \u00B7  " + ip : "Connect to Wi-Fi, hotspot or Bluetooth tethering");
            { GradientDrawable dot = new GradientDrawable(); dot.setShape(GradientDrawable.OVAL); dot.setColor(ip != null ? GREEN : 0xFFF59E0B); dot.setSize((int) (7 * dn), (int) (7 * dn)); chip.setCompoundDrawablesWithIntrinsicBounds(dot, null, null, null); }
            chip.setTextColor(ip != null ? 0xFFB8C2D2 : 0xFFF5B54A);
            final LanPlay p = lan;
            if (p != null) {
                java.util.List<LanPlay.Player> all = p.players(); boolean in = p.inRoom(), guest = in && !p.hosting;
                count.setText(Math.max(1, all.size()) + " / " + LanPlay.MAX); voiceBtns(micBtn, spkBtn); mapTv.setText(MAP_NAMES[mapOk(in ? p.map : sp.getInt("map_idx", 0))]);
                for (int i = 0; i < LanPlay.MAX; i++) {
                    LanPlay.Player q = null; for (LanPlay.Player o : all) if (o.slot == i) q = o;
                    boolean meOnly = !in && i == 0, filled = q != null || meOnly, me = meOnly || (q != null && q.slot == p.mySlot);
                    boolean rd = q != null && q.slot > 0 && (q.slot == p.mySlot ? p.isReady() : q.ready);
                    String nm = me ? "You" : (q != null ? q.name : "");
                    if (filled && (meOnly || i == 0)) nm += "  ·  Host";
                    seatInit[i].setText(meOnly ? LanPlay.initial(p.myName) : (q != null ? LanPlay.initial(q.name) : ""));
                    int key = (filled ? 1 : 0) | (rd ? 2 : 0) | (me ? 4 : 0);
                    if (key != seatKey[i]) { seatKey[i] = key;
                        if (!filled) seat[i].setBackground(roomOval(dn, 0x0DFFFFFF, 0x0DFFFFFF, 0x55FFFFFF, 1.6f, true));
                        else seat[i].setBackground(roomOval(dn, me ? 0xFF4A8BFF : 0xFF3F4A63, me ? 0xFF2456C8 : 0xFF2E3650, rd ? GREEN : (me ? 0xCCFFFFFF : 0x55FFFFFF), rd ? 3f : 2f, false));
                    }
                    Bitmap sb2 = !filled ? null : (me ? myAvatarBmp : peerAvatar(q != null ? q.id : null));   // profile pictures: mine from the gallery, the others as they arrive over the network
                    if (sb2 != seatBm[i]) { seatBm[i] = sb2; if (sb2 != null) seatImg[i].setImageBitmap(sb2); seatImg[i].setVisibility(sb2 != null ? View.VISIBLE : View.GONE); seatInit[i].setVisibility(sb2 != null ? View.GONE : View.VISIBLE); }
                    seatAdd[i].setVisibility(filled ? View.GONE : View.VISIBLE); seatOk[i].setVisibility(rd ? View.VISIBLE : View.GONE);
                    seat[i].setOnClickListener(filled ? null : openList); seat[i].setClickable(!filled);
                    seatName[i].setText(filled ? ((voice != null && (me ? voice.selfSpeaking() : voice.speaking(i)) ? "\uD83C\uDFA4 " : "") + nm) : "Open"); seatName[i].setTextColor(!filled ? 0xFF5B6475 : (rd ? GREEN : (me ? Color.WHITE : 0xFFD6D8DE)));
                }
                boolean can = p.canStart(), meReady = p.isReady(); int guests = 0, ok = 0; for (LanPlay.Player o : all) if (o.slot > 0) { guests++; if (o.slot == p.mySlot ? meReady : o.ready) ok++; }
                if (guest) { go.label.setText(meReady ? "READY" : "READY UP"); go.icon.setImageResource(R.drawable.ic_room_check); if (meReady) go.styleGreen(); else go.stylePrimary(); }
                else { go.label.setText("START"); go.icon.setImageResource(R.drawable.ic_room_play); if (can) go.styleGreen(); else go.styleMuted(); }   // green when everyone is ready; muted while it cannot be pressed yet
                note.setTextColor((!guest && can) || (guest && meReady) ? GREEN : MUTED); note.setText(guest ? (meReady ? "Waiting for the host to start" : "Tap Ready when you are set") : (can ? "Everyone is ready — press Start" : (guests > 0 ? "Ready: " + ok + " / " + guests : "Tap Invite to add a friend")));
                { java.util.List<LanPlay.Chat> cl = p.chatLog(); String ck = cl.size() + ":" + p.inRoom() + ":" + p.mySlot; chatIn.setEnabled(p.inRoom()); chatIn.setAlpha(p.inRoom() ? 1f : 0.5f);
                  if (!ck.equals(chatKey[0])) { chatKey[0] = ck; chatList.removeAllViews();
                    if (cl.isEmpty()) { TextView e = lobbyText(p.inRoom() ? "No messages yet.\nSay hi to your friends!" : "Invite a friend to start chatting.", 11, MUTED, false); e.setGravity(Gravity.CENTER); e.setShadowLayer(0, 0, 0, 0); e.setPadding(0, (int) (50 * dn), 0, 0); chatList.addView(e, new LinearLayout.LayoutParams(-1, -2)); }
                    for (LanPlay.Chat c : cl) { boolean mine = c.slot == p.mySlot; LinearLayout col = new LinearLayout(LobbyBase.this); col.setOrientation(LinearLayout.VERTICAL);
                        if (!mine) { TextView n = lobbyText(c.name, 9.5f, MUTED, true); n.setShadowLayer(0, 0, 0, 0); n.setPadding((int) (4 * dn), 0, 0, (int) (2 * dn)); col.addView(n); }
                        TextView b = lobbyText(c.text, 12, Color.WHITE, false); b.setShadowLayer(0, 0, 0, 0); b.setMaxWidth((int) (190 * dn)); b.setPadding((int) (10 * dn), (int) (6 * dn), (int) (10 * dn), (int) (6 * dn)); b.setBackground(mine ? lobbyPanel(dn, 0xFF4A8BFF, 0xFF2456C8, 12) : lobbyPanel(dn, 0x24FFFFFF, 0x24FFFFFF, 12)); col.addView(b);
                        LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(-2, -2); clp.gravity = mine ? Gravity.END : Gravity.START; clp.bottomMargin = (int) (6 * dn); chatList.addView(col, clp); }
                    chatSc.post(new Runnable() { public void run() { chatSc.fullScroll(View.FOCUS_DOWN); } }); } }
                plus.setVisibility(guest ? View.GONE : View.VISIBLE); if (guest) roomSide(box, side, dn, false);
                { int chatN = p.chatLog().size(); if (chatN < seen[0]) seen[0] = chatN; if (panelOpen(chatBox) && !panelOpen(side)) seen[0] = chatN; chatDot.setVisibility(chatN > seen[0] ? View.VISIBLE : View.GONE); fit.run(); }   // red dot while a message is waiting
                { FrameLayout.LayoutParams goLp = (FrameLayout.LayoutParams) go.getLayoutParams(); int wantW = (int) ((guest ? 386 : 187) * dn), wantL = (int) ((guest ? 22 : 221) * dn); if (goLp.width != wantW || goLp.leftMargin != wantL) { goLp.width = wantW; goLp.leftMargin = wantL; go.setLayoutParams(goLp); } }   // guest: Ready spans the whole row
                java.util.List<LanPlay.Near> near = p.nearby(); StringBuilder key = new StringBuilder();
                for (LanPlay.Near q : near) key.append('|').append(q.id).append(q.name).append(q.busy).append(q.invited).append(p.avatarKey(q.id));
                if (!key.toString().equals(shown)) { shown = key.toString(); list.removeAllViews();
                    if (near.isEmpty()) { TextView e = lobbyText("Searching for players…\nAsk your friends to open the lobby.", 11, MUTED, false); e.setShadowLayer(0, 0, 0, 0); e.setGravity(Gravity.CENTER); e.setPadding((int) (10 * dn), (int) (30 * dn), (int) (10 * dn), 0); list.addView(e, new LinearLayout.LayoutParams(-1, -2)); }
                    for (final LanPlay.Near q : near) {
                        LinearLayout row = new LinearLayout(LobbyBase.this); row.setGravity(Gravity.CENTER_VERTICAL); row.setBackground(lobbyPanel(dn, 0x12FFFFFF, 0x12FFFFFF, 12)); row.setPadding((int) (8 * dn), (int) (7 * dn), (int) (8 * dn), (int) (7 * dn));
                        TextView dot = lobbyText(LanPlay.initial(q.name), 14, Color.WHITE, true); dot.setGravity(Gravity.CENTER); dot.setShadowLayer(0, 0, 0, 0); dot.setBackground(roomOval(dn, 0xFF3F4A63, 0xFF2E3650, 0x44FFFFFF, 1.5f, false)); row.addView(dot, new LinearLayout.LayoutParams((int) (36 * dn), (int) (36 * dn)));
                        Bitmap pb = peerAvatar(q.id); if (pb != null) { android.widget.ImageView pi = circleImg(pb); row.removeView(dot); row.addView(pi, 0, new LinearLayout.LayoutParams((int) (36 * dn), (int) (36 * dn))); }
                        TextView name = lobbyText(q.name, 12, Color.WHITE, true); name.setShadowLayer(0, 0, 0, 0); name.setSingleLine(true); name.setPadding((int) (9 * dn), 0, (int) (4 * dn), 0); row.addView(name, new LinearLayout.LayoutParams(0, -2, 1f));
                        boolean free = !q.busy && !q.invited;
                        if (free) { RoomBtn add = new RoomBtn(LobbyBase.this, dn, 17, R.drawable.ic_room_invite, 18, "", 12); add.stylePrimary(); row.addView(add, new LinearLayout.LayoutParams((int) (34 * dn), (int) (34 * dn)));
                            add.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { inviteFriend(q); } }); }
                        else { TextView st = lobbyText(q.busy ? "In a room" : "Invited", 10, q.busy ? MUTED : GREEN, true); st.setShadowLayer(0, 0, 0, 0); st.setGravity(Gravity.CENTER); st.setPadding((int) (9 * dn), (int) (5 * dn), (int) (9 * dn), (int) (5 * dn)); st.setBackground(lobbyPanel(dn, 0x1AFFFFFF, 0x1AFFFFFF, 10)); row.addView(st, new LinearLayout.LayoutParams(-2, -2)); }
                        LinearLayout.LayoutParams rp = new LinearLayout.LayoutParams(-1, -2); rp.bottomMargin = (int) (8 * dn); list.addView(row, rp);
                    }
                }
            }
            loadH.postDelayed(this, 400);
        } });
    }
    // ---- local Wi-Fi / hotspot session ----
    LanPlay lan; android.net.wifi.WifiManager.WifiLock wifiLock; android.net.wifi.WifiManager.MulticastLock netLock; TextView netTv; TextView raceTv, raceRes; boolean raceWas, raceDismissed; final float[] raceOut = new float[32]; String[] netNames = new String[LanPlay.MAX];
    final float[] netPose = new float[6];
    void toast(String s) { android.widget.Toast.makeText(this, s, android.widget.Toast.LENGTH_SHORT).show(); }
    // ---- voice chat (squad voice like PUBG / Free Fire): mic button + speaker button, in the room and while driving ----
    VoiceChat voice;
    void voiceInit() { if (lan != null && voice == null) { voice = new VoiceChat(lan); lan.voiceSink = voice; } }
    void toggleMic() {
        if (lan == null) return; if (!lan.inRoom()) { toast("Invite a friend first"); return; }
        voiceInit();
        if (voice.micOn) { voice.setMic(false); return; }
        if (android.os.Build.VERSION.SDK_INT >= 23 && checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) != android.content.pm.PackageManager.PERMISSION_GRANTED) { requestPermissions(new String[]{android.Manifest.permission.RECORD_AUDIO}, 7701); return; }
        if (!voice.setMic(true)) toast(voice.error != null ? voice.error : "Microphone not available");
    }
    void toggleSpk() { if (lan == null) return; voiceInit(); voice.spkOn = !voice.spkOn; toast(voice.spkOn ? "Friends' voice on" : "Friends' voice muted"); }
    @Override public void onRequestPermissionsResult(int rc, String[] perms, int[] res) {
        super.onRequestPermissionsResult(rc, perms, res);
        if (rc == 7701) { if (res.length > 0 && res[0] == android.content.pm.PackageManager.PERMISSION_GRANTED) toggleMic(); else toast("Allow the microphone to talk with your friends"); }
    }
    /** refresh the look of the room buttons only when the state changed */
    void voiceBtns(RoomBtn mic, RoomBtn spk) {
        final boolean mo = voice != null && voice.micOn, so = voice == null || voice.spkOn;
        final int mk = mo ? 1 : 0, sk = so ? 1 : 0;
        if (!Integer.valueOf(mk).equals(mic.getTag())) { mic.setTag(mk); if (mo) mic.styleGreen(); else mic.styleMuted(); }
        if (!Integer.valueOf(sk).equals(spk.getTag())) { spk.setTag(sk); spk.label.setText(so ? "\uD83D\uDD0A" : "\uD83D\uDD07"); if (so) spk.styleChip(); else spk.styleMuted(); }
    }
    TextView hudVoiceBtn(String emoji) {
        TextView t = new TextView(this); t.setText(emoji); t.setTextSize(20); t.setGravity(Gravity.CENTER); t.setIncludeFontPadding(false); t.setClickable(true);
        GradientDrawable g = new GradientDrawable(); g.setShape(GradientDrawable.OVAL); g.setColor(0x99000000); t.setBackground(g); return t;
    }
    void hudVoice(TextView mic, TextView spk) {
        final boolean mo = voice != null && voice.micOn, so = voice == null || voice.spkOn, talk = voice != null && voice.selfSpeaking();
        final int mk = mo ? (talk ? 2 : 1) : 0, sk = so ? 1 : 0;
        if (!Integer.valueOf(mk).equals(mic.getTag())) { mic.setTag(mk); ((GradientDrawable) mic.getBackground()).setColor(mk == 2 ? 0xDD22C55E : mk == 1 ? 0xCC15803D : 0x99000000); mic.setAlpha(mo ? 1f : 0.65f); }
        if (!Integer.valueOf(sk).equals(spk.getTag())) { spk.setTag(sk); spk.setText(so ? "\uD83D\uDD0A" : "\uD83D\uDD07"); ((GradientDrawable) spk.getBackground()).setColor(so ? 0x99000000 : 0xCCB91C1C); spk.setAlpha(so ? 1f : 0.85f); }
    }
    String playerName() { String n = sp.getString("player_name", ""); return n.length() == 0 || n.equals("Player") ? android.os.Build.MODEL : n; }
    View roomLayer; android.app.Dialog inviteBox; boolean watching;
    // ---- player name: asked on the first start, changed from the profile page, at most LanPlay.NAME_MAX characters ----
    TextView chipName, profName, profInitial; android.app.Dialog nameBox;
    void askName(final boolean first) {
        if (isFinishing() || (nameBox != null && nameBox.isShowing())) return;
        final float dn = getResources().getDisplayMetrics().density * Math.min(1.2f, lobbyScale);
        final int MUTED = 0xFF8E97A8, RED = 0xFFFF6B6B;
        final android.app.Dialog d = new android.app.Dialog(this, android.R.style.Theme_Translucent_NoTitleBar); nameBox = d;
        FrameLayout shade = new FrameLayout(this); shade.setBackgroundColor(0xB306080D);
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setPadding((int) (22 * dn), (int) (14 * dn), (int) (22 * dn), (int) (14 * dn));
        GradientDrawable bg = lobbyPanel(dn, 0xFF222835, 0xFF131720, 20); bg.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); card.setBackground(bg);
        TextView kicker = lobbyText("DRIVER PROFILE", 10, 0xFF5A9BFF, true); kicker.setLetterSpacing(0.18f); card.addView(kicker);
        card.addView(lobbyText(first ? "Choose your name" : "Change your name", 20, Color.WHITE, true));
        card.addView(lobbyText("Other players will see this name + emoji", 11.5f, MUTED, false));
        final android.widget.EditText in = new android.widget.EditText(this); in.setSingleLine(true); in.setHint("Enter your name (emoji allowed)");
        in.setTextColor(Color.WHITE); in.setHintTextColor(0xFF667085); in.setTextSize(16); in.setPadding((int) (14 * dn), 0, (int) (14 * dn), 0);
        final GradientDrawable box = lobbyPanel(dn, 0xFF0E1118, 0xFF0E1118, 12); in.setBackground(box);
        in.setImeOptions(android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI | android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
        LinearLayout.LayoutParams ip = new LinearLayout.LayoutParams(-1, (int) (44 * dn)); ip.topMargin = (int) (10 * dn); card.addView(in, ip);
        {   // emoji quick picks: tap to add one to the name (any emoji from the keyboard works too)
            android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(this); hs.setHorizontalScrollBarEnabled(false);
            LinearLayout er = new LinearLayout(this); er.setOrientation(LinearLayout.HORIZONTAL);
            final String[] emo = {"\uD83D\uDE0E", "\uD83D\uDD25", "\uD83C\uDFC1", "\uD83D\uDCA8", "\u26A1", "\uD83E\uDD81", "\uD83D\uDC2F", "\uD83D\uDC3A", "\uD83D\uDC51", "\uD83D\uDC80", "\uD83D\uDE80", "\uD83D\uDE08", "\uD83E\uDD29", "\uD83E\uDD76", "\uD83D\uDC09", "\uD83C\uDFAF"};
            for (final String e : emo) {
                TextView b = lobbyText(e, 20, Color.WHITE, false); b.setGravity(Gravity.CENTER); b.setShadowLayer(0, 0, 0, 0);
                LinearLayout.LayoutParams bp2 = new LinearLayout.LayoutParams((int) (40 * dn), (int) (38 * dn)); er.addView(b, bp2);
                b.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { int at = Math.max(0, in.getSelectionStart()); in.getText().insert(at, e); } });
            }
            hs.addView(er); LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(-1, -2); hp.topMargin = (int) (6 * dn); card.addView(hs, hp);
        }
        LinearLayout info = new LinearLayout(this);
        final TextView err = lobbyText("", 11, RED, false), count = lobbyText("", 11, MUTED, true); count.setGravity(Gravity.END);
        info.addView(err, new LinearLayout.LayoutParams(0, -2, 1f)); info.addView(count);
        LinearLayout.LayoutParams fp = new LinearLayout.LayoutParams(-1, -2); fp.topMargin = (int) (4 * dn); card.addView(info, fp);
        LinearLayout btns = new LinearLayout(this); btns.setGravity(Gravity.END);
        if (!first) {
            TextView cancel = lobbyText("CANCEL", 12.5f, 0xFFD6D8DE, true); cancel.setGravity(Gravity.CENTER); cancel.setBackground(lobbyPanel(dn, 0x1FFFFFFF, 0x1FFFFFFF, 12));
            LinearLayout.LayoutParams cp = new LinearLayout.LayoutParams(0, (int) (40 * dn), 1f); cp.rightMargin = (int) (10 * dn); btns.addView(cancel, cp);
            cancel.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { d.dismiss(); } });
        }
        final TextView save = lobbyText("SAVE", 12.5f, Color.WHITE, true); save.setGravity(Gravity.CENTER); save.setBackground(lobbyPanel(dn, 0xFF4A8BFF, 0xFF2B5FD6, 12));
        btns.addView(save, new LinearLayout.LayoutParams(0, (int) (40 * dn), 1f));
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, -2); bp.topMargin = (int) (8 * dn); card.addView(btns, bp);
        final Runnable check = new Runnable() { public void run() {
            int len = LanPlay.nameLen(cleanName(in.getText().toString())); boolean over = len > LanPlay.NAME_MAX, ok = len > 0 && !over;
            count.setText(len + " / " + LanPlay.NAME_MAX); count.setTextColor(over ? RED : MUTED);
            err.setText(over ? "Maximum " + LanPlay.NAME_MAX + " characters allowed" : "");
            box.setStroke(Math.max(1, (int) (1.5f * dn)), over ? RED : 0xFF3A7BFF);
            save.setEnabled(ok); save.setAlpha(ok ? 1f : 0.4f);
        } };
        in.addTextChangedListener(new android.text.TextWatcher() {
            public void beforeTextChanged(CharSequence c, int a, int b, int n) { }
            public void onTextChanged(CharSequence c, int a, int b, int n) { }
            public void afterTextChanged(android.text.Editable e) { check.run(); } });
        if (!first) { in.setText(sp.getString("player_name", "")); in.setSelection(in.getText().length()); }
        check.run();
        save.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            String n = cleanName(in.getText().toString());
            if (n.length() == 0 || LanPlay.nameLen(n) > LanPlay.NAME_MAX) return;
            sp.edit().putString("player_name", n).apply();
            if (lan != null) lan.setName(n);
            if (chipName != null) chipName.setText(n);
            if (profName != null) profName.setText(n);
            if (profInitial != null) profInitial.setText(LanPlay.initial(n));
            d.dismiss();
        } });
        int w = (int) Math.min(getResources().getDisplayMetrics().widthPixels * 0.92f, 420 * dn);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(w, -2, Gravity.TOP | Gravity.CENTER_HORIZONTAL); lp.topMargin = (int) (12 * dn); shade.addView(card, lp);   // near the top, clear of the keyboard
        d.setContentView(shade); d.setCancelable(!first);
        d.getWindow().setLayout(-1, -1);
        d.getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_FULLSCREEN);
        d.show(); popIn(shade);
    }
    static String cleanName(String s) { return s.replaceAll("[|,\\n\\r]", " ").trim(); }
    void goOnline() {
        if (lan != null) return;
        try {
            if (netLock == null) { netLock = ((android.net.wifi.WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE)).createMulticastLock("hd_lan"); netLock.setReferenceCounted(false); }
            netLock.acquire();   // some phones drop broadcast packets without it
            try { if (wifiLock == null) { wifiLock = ((android.net.wifi.WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE)).createWifiLock(android.os.Build.VERSION.SDK_INT >= 29 ? 4 : 3, "hd_lan_fast"); wifiLock.setReferenceCounted(false); } wifiLock.acquire(); } catch (Throwable t) { }   // Wi-Fi low-latency mode (no power-save sleeping between packets)
            ensureAvatarLoaded(); lan = LanPlay.open(playerName(), sp.getInt("car_color", 0xE8E9EC)); lan.setAvatar(myAvatarJpg); voiceInit();
            lan.poseSource = new LanPlay.PoseSource() { public void get(float[] o) { nNetPose(o); } };   // the network thread reads my car right when it sends
            bindLanNet();
        } catch (Throwable t) { android.util.Log.w("HD_LAN", "network start failed", t); final String why = String.valueOf(t.getMessage()); runOnUiThread(new Runnable() { public void run() { toast("Could not start local play: " + why); } }); }
    }
    // v-new: Android sends a socket's packets over the DEFAULT network (often mobile data when the Wi-Fi / hotspot has no internet), so the local Wi-Fi packets never reached the friend.
    // Fix: bind the game's socket to the Wi-Fi (or Ethernet) network itself, now and whenever a Wi-Fi network appears. The phone that IS the hotspot has no such network: it keeps working as before.
    android.net.ConnectivityManager.NetworkCallback netCb;
    void bindSock(final android.net.Network n) {   // off the UI thread (it used to freeze the lobby while the receive thread held the socket), through the file descriptor
        final LanPlay l = lan; if (l == null) return;
        new Thread(new Runnable() { public void run() {
            try {
                if (android.os.Build.VERSION.SDK_INT >= 26) { android.os.ParcelFileDescriptor pfd = android.os.ParcelFileDescriptor.fromDatagramSocket(l.socket()); try { n.bindSocket(pfd.getFileDescriptor()); } finally { pfd.close(); } }
                else n.bindSocket(l.socket());
            } catch (Throwable t) { android.util.Log.w("HD_LAN", "bind socket", t); }
        } }, "lan-bind").start();
    }
    void lanHints() {   // read the Wi-Fi / hotspot addresses from Android itself and give them to the LAN code
        try {
            final android.net.ConnectivityManager cm = (android.net.ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE);
            java.util.ArrayList<String> l = new java.util.ArrayList<>();
            for (android.net.Network n : cm.getAllNetworks()) {
                android.net.NetworkCapabilities c = cm.getNetworkCapabilities(n);
                if (c == null || c.hasTransport(android.net.NetworkCapabilities.TRANSPORT_CELLULAR) || c.hasTransport(android.net.NetworkCapabilities.TRANSPORT_VPN)) continue;
                android.net.LinkProperties lp = cm.getLinkProperties(n); if (lp == null) continue;
                for (android.net.LinkAddress la : lp.getLinkAddresses()) if (la.getAddress() instanceof java.net.Inet4Address) l.add(la.getAddress().getHostAddress() + "/" + la.getPrefixLength());
            }
            try { android.net.DhcpInfo di = ((android.net.wifi.WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE)).getDhcpInfo();
                if (di != null && di.ipAddress != 0) { int ip = di.ipAddress; l.add((ip & 255) + "." + ((ip >> 8) & 255) + "." + ((ip >> 16) & 255) + "." + ((ip >> 24) & 255) + "/24"); } } catch (Throwable t) { }
            if (lan != null) lan.hints = l;
        } catch (Throwable t) { android.util.Log.w("HD_LAN", "lanHints", t); }
    }
    void bindLanNet() {
        lanHints();
        try {
            final android.net.ConnectivityManager cm = (android.net.ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE);
            for (android.net.Network n : cm.getAllNetworks()) {
                android.net.NetworkCapabilities c = cm.getNetworkCapabilities(n);
                if (c != null && (c.hasTransport(android.net.NetworkCapabilities.TRANSPORT_WIFI) || c.hasTransport(android.net.NetworkCapabilities.TRANSPORT_ETHERNET))) { if (lan != null) bindSock(n); break; }
            }
            if (netCb == null) {
                netCb = new android.net.ConnectivityManager.NetworkCallback() {
                    @Override public void onLinkPropertiesChanged(android.net.Network n, android.net.LinkProperties lp) { lanHints(); }
                    @Override public void onAvailable(android.net.Network n) { lanHints(); try { if (lan != null) bindSock(n); } catch (Throwable t) { android.util.Log.w("HD_LAN", "bind socket", t); } }
                };
                cm.registerNetworkCallback(new android.net.NetworkRequest.Builder().addTransportType(android.net.NetworkCapabilities.TRANSPORT_WIFI).addTransportType(android.net.NetworkCapabilities.TRANSPORT_ETHERNET).build(), netCb);
            }
        } catch (Throwable t) { android.util.Log.w("HD_LAN", "bindLanNet", t); }
    }
    void goOffline() { if (voice != null) { voice.release(); voice = null; } try { if (netCb != null) { ((android.net.ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE)).unregisterNetworkCallback(netCb); netCb = null; } } catch (Throwable t) { } if (lan != null) { lan.close(); lan = null; } if (netLock != null && netLock.isHeld()) netLock.release(); if (wifiLock != null && wifiLock.isHeld()) wifiLock.release(); }
    // modern game-invite card: slides in from the top, avatar with pulsing ring, big Join button
    android.app.Dialog showInviteCard(final FrameLayout g, final LanPlay p, final LanPlay.Invite in) {
        final float dn = getResources().getDisplayMetrics().density * lobbyScale;
        final int MUTED = 0xFF8D96A6, GREEN = 0xFF4ADE80;
        final android.app.Dialog dlg = new android.app.Dialog(this, android.R.style.Theme_Translucent_NoTitleBar);
        dlg.setCancelable(false); dlg.setCanceledOnTouchOutside(false);
        final FrameLayout root = new FrameLayout(this);
        final FrameLayout card = new FrameLayout(this);
        GradientDrawable cb = lobbyPanel(dn, 0xF51D222D, 0xF5141820, 20); cb.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); card.setBackground(cb); card.setClickable(true); card.setElevation(16 * dn);
        // accent bar on top
        View accent = new View(this); GradientDrawable ab = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[]{0xFF4A8BFF, 0xFF35B874}); ab.setCornerRadii(new float[]{20 * dn, 20 * dn, 20 * dn, 20 * dn, 0, 0, 0, 0}); accent.setBackground(ab);
        FrameLayout.LayoutParams alp = new FrameLayout.LayoutParams(-1, (int) (4 * dn)); card.addView(accent, alp);
        // avatar + pulsing ring
        final View ring = new View(this); ring.setBackground(roomOval(dn, 0, 0, 0xFF4A8BFF, 2f, false));
        FrameLayout.LayoutParams rlp = new FrameLayout.LayoutParams((int) (60 * dn), (int) (60 * dn)); rlp.leftMargin = (int) (18 * dn); rlp.topMargin = (int) (24 * dn); card.addView(ring, rlp);
        Bitmap pb = peerAvatar(in.id); View av;
        if (pb != null) av = circleImg(pb);
        else { TextView ini = lobbyText(LanPlay.initial(in.name), 22, Color.WHITE, true); ini.setGravity(Gravity.CENTER); ini.setShadowLayer(0, 0, 0, 0); ini.setBackground(roomOval(dn, 0xFF4A5775, 0xFF2E3650, 0x44FFFFFF, 1.5f, false)); av = ini; }
        FrameLayout.LayoutParams vlp = new FrameLayout.LayoutParams((int) (52 * dn), (int) (52 * dn)); vlp.leftMargin = (int) (22 * dn); vlp.topMargin = (int) (28 * dn); card.addView(av, vlp);
        final android.animation.ObjectAnimator ps = android.animation.ObjectAnimator.ofFloat(ring, View.SCALE_X, 1f, 1.18f); ps.setRepeatCount(android.animation.ValueAnimator.INFINITE); ps.setRepeatMode(android.animation.ValueAnimator.REVERSE); ps.setDuration(900);
        final android.animation.ObjectAnimator ps2 = android.animation.ObjectAnimator.ofFloat(ring, View.SCALE_Y, 1f, 1.18f); ps2.setRepeatCount(android.animation.ValueAnimator.INFINITE); ps2.setRepeatMode(android.animation.ValueAnimator.REVERSE); ps2.setDuration(900);
        final android.animation.ObjectAnimator pa = android.animation.ObjectAnimator.ofFloat(ring, View.ALPHA, 1f, 0.15f); pa.setRepeatCount(android.animation.ValueAnimator.INFINITE); pa.setRepeatMode(android.animation.ValueAnimator.REVERSE); pa.setDuration(900);
        ps.start(); ps2.start(); pa.start();
        dlg.setOnDismissListener(new android.content.DialogInterface.OnDismissListener() { public void onDismiss(android.content.DialogInterface d) { ps.cancel(); ps2.cancel(); pa.cancel(); } });
        // texts
        LinearLayout col = new LinearLayout(this); col.setOrientation(LinearLayout.VERTICAL);
        TextView tag = lobbyText("GAME INVITE", 10, 0xFF6FA0FF, true); tag.setShadowLayer(0, 0, 0, 0); tag.setLetterSpacing(0.18f); col.addView(tag);
        TextView nm = lobbyText(in.name, 17, Color.WHITE, true); nm.setShadowLayer(0, 0, 0, 0); nm.setSingleLine(true); nm.setEllipsize(android.text.TextUtils.TruncateAt.END); col.addView(nm);
        TextView sub = lobbyText("invited you to race together", 11, MUTED, false); sub.setShadowLayer(0, 0, 0, 0); col.addView(sub);
        FrameLayout.LayoutParams clp = new FrameLayout.LayoutParams(-1, -2); clp.leftMargin = (int) (90 * dn); clp.rightMargin = (int) (16 * dn); clp.topMargin = (int) (22 * dn); card.addView(col, clp);
        // buttons
        RoomBtn decline = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_close, 14, "DECLINE", 12); decline.styleChip();
        RoomBtn join = new RoomBtn(LobbyBase.this, dn, 12, R.drawable.ic_room_check, 16, "JOIN", 13); join.styleGreen();
        FrameLayout.LayoutParams dlp = new FrameLayout.LayoutParams((int) (118 * dn), (int) (38 * dn)); dlp.leftMargin = (int) (18 * dn); dlp.topMargin = (int) (96 * dn); card.addView(decline, dlp);
        FrameLayout.LayoutParams jlp = new FrameLayout.LayoutParams((int) (150 * dn), (int) (38 * dn)); jlp.leftMargin = (int) (146 * dn); jlp.topMargin = (int) (96 * dn); card.addView(join, jlp);
        decline.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { inviteBox = null; dlg.dismiss(); p.decline(in); } });
        join.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { inviteBox = null; dlg.dismiss(); if (garageView == g && !gameStarted) { p.accept(in); lobbyRoom(g, getResources().getDisplayMetrics().density * lobbyScale); } } });
        FrameLayout.LayoutParams cardLp = new FrameLayout.LayoutParams((int) (314 * dn), (int) (148 * dn), Gravity.TOP | Gravity.CENTER_HORIZONTAL); cardLp.topMargin = (int) (18 * dn);
        root.addView(card, cardLp);
        dlg.setContentView(root, new android.view.ViewGroup.LayoutParams(-1, -1));
        android.view.Window w = dlg.getWindow();
        if (w != null) {
            w.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(0x66000000)); w.setLayout(-1, -1);
            w.setFlags(android.view.WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE, android.view.WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
            w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
        card.setTranslationY(-170 * dn); card.setAlpha(0f);
        dlg.show();
        if (w != null) w.clearFlags(android.view.WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
        card.animate().translationY(0).alpha(1f).setDuration(280).setInterpolator(new android.view.animation.DecelerateInterpolator(1.6f)).start();
        return dlg;
    }
    void inviteFriend(LanPlay.Near q) {
        if (lan == null) return;
        if (lan.players().size() >= LanPlay.MAX) { toast("Room full (6/6)"); return; }
        lan.invite(q.id, sp.getInt("map_idx", 0)); toast("Invitation sent to " + q.name);
    }
    // runs while the lobby is open: I am visible to others, invitations pop up here, and the game starts when the host presses Start
    static final boolean PRELOAD_IN_ROOM = true;   // false = build the world only after PLAY (old behaviour)
    boolean preloading;
    void watchLobby() {
        goOnline();
        if (sp.getString("player_name", "").length() == 0) askName(true);   // first start: a name is required
        if (watching) return; watching = true;
        loadH.post(new Runnable() { public void run() {
            final FrameLayout g = (FrameLayout) garageView;
            if (g == null || gameStarted) { watching = false; return; }
            final LanPlay p = lan;
            if (p != null) {
                p.color = sp.getInt("car_color", 0xE8E9EC);
                if (p.error != null) { toast(p.error); p.error = null; }
                final LanPlay.Invite in = p.pendingInvite();
                if (in != null && inviteBox == null && !isFinishing()) {
                    inviteBox = showInviteCard(g, p, in);
                } else if (in == null && inviteBox != null) { inviteBox.dismiss(); inviteBox = null; }
                if (PRELOAD_IN_ROOM && p.inRoom() && !preloading && gl != null && nLoadProgress() >= 26 && nLoadProgress() < 100) { preloading = true; final int pm = p.hosting ? sp.getInt("map_idx", 0) : p.map; final android.content.res.AssetManager amg = getAssets();
                    gl.queueEvent(new Runnable() { public void run() { nRally(sp.getBoolean("road_rally", false)); nDense(sp.getBoolean("road_dense", false)); nShore(sp.getBoolean("nat_shore", false)); nSnowIsle(sp.getBoolean("isle_snow", true)); nSkip(skipMask); nPreMap(pm); nInit(amg); } }); }   // build the world NOW, while the friends chat in the room: PLAY then starts at once
                if (p.started && p.inRoom()) { watching = false; sp.edit().putInt("map_idx", p.map).apply(); if (roomLayer != null) g.removeView(roomLayer); startGame(rootView); return; }
            }
            loadH.postDelayed(this, 400);
        } });
    }
    // car picker card (lobby > Car): the choice is saved and the showroom car is swapped on the GL thread
    void lobbyCar(final FrameLayout g, final float dn) {
        // v132: modern car picker - big photo of the chosen car, a list with a picture per car, tap = select and apply
        final android.util.DisplayMetrics dm = getResources().getDisplayMetrics();
        final boolean wide = dm.widthPixels > dm.heightPixels;
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xCC06080D); layer.setClickable(true);
        final String[] names = {"Audi R8", "Jaguar XKR GT2", "Nissan GT-R Nismo"};
        final String[] subs = {"AUDI  \u00B7  V10  \u00B7  COUPE", "JAGUAR  \u00B7  GT2  \u00B7  RACE CAR", "NISSAN  \u00B7  NISMO 2022  \u00B7  COUPE"};
        final String[] cams = {"All camera views", "Chase camera views", "Chase camera views"};
        final int[] pics = {R.drawable.car_r8, R.drawable.car_jag, R.drawable.car_gtr};
        final int ACC = 0xFF3A7BFF;
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setClickable(true);
        card.setPadding((int) (22 * dn), (int) (16 * dn), (int) (22 * dn), (int) (16 * dn));
        GradientDrawable cbg = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{0xFF1D222D, 0xFF12151C}); cbg.setCornerRadius(20 * dn); cbg.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); card.setBackground(cbg);
        // header: title + close
        LinearLayout head = new LinearLayout(this); head.setOrientation(LinearLayout.HORIZONTAL); head.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout tt = new LinearLayout(this); tt.setOrientation(LinearLayout.VERTICAL);
        tt.addView(lobbyText("SELECT YOUR CAR", 19, Color.WHITE, true));
        tt.addView(lobbyText("Tap a car to drive it", 11.5f, 0xFF8E97A8, false));
        head.addView(tt, new LinearLayout.LayoutParams(0, -2, 1f));
        TextView x = lobbyText("\u2715", 16, Color.WHITE, true); x.setGravity(Gravity.CENTER); x.setBackground(lobbyChip(dn));
        head.addView(x, new LinearLayout.LayoutParams((int) (36 * dn), (int) (36 * dn)));
        card.addView(head, new LinearLayout.LayoutParams(-1, -2));
        // body: big preview + list
        LinearLayout body = new LinearLayout(this); body.setOrientation(wide ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, -2); bp.topMargin = (int) (12 * dn); card.addView(body, bp);
        FrameLayout stage = new FrameLayout(this);
        GradientDrawable sbg = new GradientDrawable(); sbg.setShape(GradientDrawable.RECTANGLE); sbg.setCornerRadius(16 * dn);
        sbg.setGradientType(GradientDrawable.RADIAL_GRADIENT); sbg.setGradientRadius(300 * dn); sbg.setColors(new int[]{0xFF2E3A52, 0xFF171B25});
        sbg.setStroke(Math.max(1, (int) dn), 0x22FFFFFF); stage.setBackground(sbg);
        final android.widget.ImageView big = new android.widget.ImageView(this); big.setScaleType(android.widget.ImageView.ScaleType.FIT_CENTER);
        big.setPadding((int) (8 * dn), (int) (8 * dn), (int) (8 * dn), (int) (46 * dn));
        stage.addView(big, new FrameLayout.LayoutParams(-1, -1));
        LinearLayout cap = new LinearLayout(this); cap.setOrientation(LinearLayout.VERTICAL); cap.setPadding((int) (14 * dn), 0, (int) (14 * dn), (int) (10 * dn));
        final TextView bigName = lobbyText("", 20, Color.WHITE, true), bigSub = lobbyText("", 10.5f, 0xFF9FB4D8, false), bigCam = lobbyText("", 10.5f, 0xFF8E97A8, false);
        cap.addView(bigName); cap.addView(bigSub); stage.addView(cap, new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM | Gravity.START));
        bigCam.setGravity(Gravity.END); bigCam.setPadding(0, 0, (int) (12 * dn), (int) (12 * dn)); stage.addView(bigCam, new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.END));
        final int stageH = (int) Math.min(210 * dn, (wide ? dm.heightPixels * 0.50f : dm.heightPixels * 0.28f));
        LinearLayout.LayoutParams sp1 = wide ? new LinearLayout.LayoutParams(0, stageH, 1.15f) : new LinearLayout.LayoutParams(-1, stageH);
        body.addView(stage, sp1);
        final LinearLayout list = new LinearLayout(this); list.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams lp1 = wide ? new LinearLayout.LayoutParams(0, -2, 1f) : new LinearLayout.LayoutParams(-1, -2);
        if (wide) lp1.leftMargin = (int) (14 * dn); else lp1.topMargin = (int) (12 * dn);
        body.addView(list, lp1);
        final View[] rows = new View[3]; final TextView[] rowName = new TextView[3], rowTick = new TextView[3];
        final Runnable mark = new Runnable() { public void run() {
            final int cur = sp.getInt("car_model", 0);
            big.setAlpha(0f); big.setImageResource(pics[cur]); big.animate().alpha(1f).setDuration(240).start();
            bigName.setText(names[cur]); bigSub.setText(subs[cur]); bigCam.setText("\u25CF  " + cams[cur]);
            for (int i = 0; i < 3; i++) {
                GradientDrawable rb = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, cur == i ? new int[]{0xFF223A6E, 0xFF1A2A4F} : new int[]{0xFF222733, 0xFF1B1F29});
                rb.setCornerRadius(12 * dn); rb.setStroke((int) ((cur == i ? 2f : 1f) * dn), cur == i ? ACC : 0x22FFFFFF); rows[i].setBackground(rb);
                rowTick[i].setVisibility(cur == i ? View.VISIBLE : View.INVISIBLE);
            }
        } };
        for (int i = 0; i < 3; i++) {
            final int idx = i;
            LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL); row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding((int) (8 * dn), (int) (6 * dn), (int) (12 * dn), (int) (6 * dn)); row.setClickable(true); rows[i] = row;
            android.widget.ImageView th = new android.widget.ImageView(this); th.setImageResource(pics[i]); th.setScaleType(android.widget.ImageView.ScaleType.FIT_CENTER);
            row.addView(th, new LinearLayout.LayoutParams((int) (92 * dn), (int) (48 * dn)));
            LinearLayout tx = new LinearLayout(this); tx.setOrientation(LinearLayout.VERTICAL); tx.setPadding((int) (10 * dn), 0, 0, 0);
            rowName[i] = lobbyText(names[i], 14.5f, Color.WHITE, true); tx.addView(rowName[i]);
            tx.addView(lobbyText(cams[i], 10.5f, 0xFF8E97A8, false));
            row.addView(tx, new LinearLayout.LayoutParams(0, -2, 1f));
            TextView tick = lobbyText("\u2713", 18, ACC, true); rowTick[i] = tick; row.addView(tick);
            LinearLayout.LayoutParams rl = new LinearLayout.LayoutParams(-1, -2); if (i > 0) rl.topMargin = (int) (8 * dn); list.addView(row, rl);
            row.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                if (sp.getInt("car_model", 0) == idx) return;
                sp.edit().putInt("car_model", idx).apply(); nCarModel(idx);
                if (idx == 1) { sp.edit().putInt("car_color", 0xC8101A).apply(); nCarColor(0xC8101A); }   // Jaguar: showroom red by default (change it in Colour)
                if (idx == 2) { sp.edit().putInt("car_color", 0xD9D5CF).apply(); nCarColor(0xD9D5CF); }   // GT-R: the pearl white of the HTML model
                if (idx != 0 && nCamGetMode() > 1) { nCamMode(1); pi("cam_mode", 1); }   // cockpit / bonnet / dashboard views exist for the R8 only
                mark.run(); } });
        }
        mark.run();
        TextView ok = lobbyText("DONE", 15, Color.WHITE, true); ok.setGravity(Gravity.CENTER);
        GradientDrawable okb = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[]{0xFF4A8BFF, 0xFF2B5FD6}); okb.setCornerRadius(14 * dn); ok.setBackground(okb);
        LinearLayout.LayoutParams olp = new LinearLayout.LayoutParams(-1, (int) (42 * dn)); olp.topMargin = (int) (14 * dn); card.addView(ok, olp);
        final int cardW = (int) Math.min(dm.widthPixels * 0.94f, (wide ? 760 : 460) * dn);
        ScrollView sv = new ScrollView(this); sv.setFillViewport(false); sv.setVerticalScrollBarEnabled(false); sv.addView(card, new FrameLayout.LayoutParams(-1, -2));
        layer.addView(sv, new FrameLayout.LayoutParams(cardW, -2, Gravity.CENTER));
        View.OnClickListener close = new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } };
        x.setOnClickListener(close); ok.setOnClickListener(close); layer.setOnClickListener(close);
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }
    void lobbyInfo(final FrameLayout g, String title, String[] lines) {   // small info card for Garage / Stats / Achievements / Shop
        final float dn = getResources().getDisplayMetrics().density * lobbyScale;
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xAA000000); layer.setClickable(true);
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setPadding((int) (24 * dn), (int) (18 * dn), (int) (24 * dn), (int) (18 * dn));
        card.setBackground(lobbyPanel(dn, 0xF0262A33, 0xF01B1E26, 18));
        card.addView(lobbyText(title.toUpperCase(), 20, Color.WHITE, true));
        for (String l : lines) { TextView t = lobbyText(l, 14, 0xFFD6D8DE, false); LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2); lp.topMargin = (int) (8 * dn); card.addView(t, lp); }
        TextView ok = lobbyText("CLOSE", 14, Color.WHITE, true); ok.setGravity(Gravity.CENTER); ok.setBackground(lobbyPanel(dn, 0xFF3A7BFF, 0xFF2456C8, 14));
        LinearLayout.LayoutParams olp = new LinearLayout.LayoutParams((int) (130 * dn), (int) (40 * dn)); olp.topMargin = (int) (16 * dn); olp.gravity = Gravity.CENTER_HORIZONTAL; card.addView(ok, olp);
        layer.addView(card, new FrameLayout.LayoutParams((int) (360 * dn), -2, Gravity.CENTER));
        ok.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } });
        layer.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }
    // paint picker card (opened from Garage): the chosen colour is used on the car when the game starts
    // paint studio: a bottom sheet under the car; a tap previews on the car at once, APPLY keeps it, cancel / outside tap restores
    void lobbyPaint(final FrameLayout g, final float dn) {
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0x11000000); layer.setClickable(true);
        final int[] cols = {0x101012, 0xE8E9EC, 0xD9D5CF, 0xA7ABB2, 0xC1121F, 0xC8101A, 0xF26A0F, 0xF2C200, 0x1E7B45, 0x1F4FD8, 0x6A2BC4};
        final String[] names = {"Obsidian Black", "Arctic White", "Pearl White", "Liquid Silver", "Racing Red", "Showroom Red", "Sunset Orange", "Solar Yellow", "Emerald Green", "Cobalt Blue", "Royal Purple"};
        final int old = sp.getInt("car_color", 0xE8E9EC); final int[] sel = {old};
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setClickable(true);
        card.setPadding((int) (18 * dn), (int) (12 * dn), (int) (18 * dn), (int) (12 * dn));
        GradientDrawable bg = lobbyPanel(dn, 0xEE1D222D, 0xF212151C, 20); bg.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); card.setBackground(bg);
        LinearLayout head = new LinearLayout(this); head.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout tt = new LinearLayout(this); tt.setOrientation(LinearLayout.VERTICAL);
        TextView kicker = lobbyText("PAINT STUDIO", 10, 0xFF8E97A8, true); kicker.setLetterSpacing(0.18f); tt.addView(kicker);
        final TextView name = lobbyText("", 18, Color.WHITE, true); tt.addView(name);
        head.addView(tt, new LinearLayout.LayoutParams(0, -2, 1f));
        TextView cancel = lobbyText("CANCEL", 12, 0xFFD6D8DE, true); cancel.setGravity(Gravity.CENTER); cancel.setBackground(lobbyPanel(dn, 0x1FFFFFFF, 0x1FFFFFFF, 12));
        head.addView(cancel, new LinearLayout.LayoutParams((int) (84 * dn), (int) (36 * dn)));
        TextView ok = lobbyText("APPLY", 12, Color.WHITE, true); ok.setGravity(Gravity.CENTER); ok.setBackground(lobbyPanel(dn, 0xFF4A8BFF, 0xFF2B5FD6, 12));
        LinearLayout.LayoutParams op = new LinearLayout.LayoutParams((int) (96 * dn), (int) (36 * dn)); op.leftMargin = (int) (8 * dn); head.addView(ok, op);
        card.addView(head, new LinearLayout.LayoutParams(-1, -2));
        LinearLayout row = new LinearLayout(this);
        final View[] sw = new View[cols.length];
        final Runnable mark = new Runnable() { public void run() {
            name.setText("Custom");
            for (int i = 0; i < cols.length; i++) { boolean on = cols[i] == sel[0]; if (on) name.setText(names[i]);
                sw[i].setSelected(on); sw[i].invalidate(); sw[i].animate().scaleX(on ? 1.08f : 1f).scaleY(on ? 1.08f : 1f).setDuration(140).start(); }
        } };
        for (int i = 0; i < cols.length; i++) {
            final int cc = cols[i];
            View d = new View(this) { final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
                @Override protected void onDraw(Canvas c) {
                    float cx = getWidth() / 2f, cy = getHeight() / 2f, r = Math.min(cx, cy) - 7 * dn;
                    p.setStyle(Paint.Style.FILL); p.setShader(new LinearGradient(cx - r, cy - r, cx + r, cy + r, new int[]{mix(cc, 0xFFFFFF, 0.45f), 0xFF000000 | cc, mix(cc, 0x000000, 0.45f)}, null, Shader.TileMode.CLAMP));
                    c.drawCircle(cx, cy, r, p); p.setShader(null);
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dn); p.setColor(0x55FFFFFF); c.drawCircle(cx, cy, r, p);
                    if (isSelected()) { p.setStrokeWidth(2.5f * dn); p.setColor(0xFF5A9BFF); c.drawCircle(cx, cy, r + 4.5f * dn, p);
                        boolean light = Color.red(cc) * 3 + Color.green(cc) * 6 + Color.blue(cc) > 1500;
                        p.setStrokeWidth(2.5f * dn); p.setStrokeCap(Paint.Cap.ROUND); p.setColor(light ? 0xFF111111 : Color.WHITE);
                        c.drawLine(cx - r * 0.36f, cy, cx - r * 0.08f, cy + r * 0.28f, p); c.drawLine(cx - r * 0.08f, cy + r * 0.28f, cx + r * 0.40f, cy - r * 0.26f, p); }
                }
                int mix(int a, int b, float t) { return Color.rgb((int) (Color.red(a) * (1 - t) + Color.red(b) * t), (int) (Color.green(a) * (1 - t) + Color.green(b) * t), (int) (Color.blue(a) * (1 - t) + Color.blue(b) * t)); }
            };
            sw[i] = d; d.setContentDescription(names[i]); row.addView(d, new LinearLayout.LayoutParams((int) (54 * dn), (int) (54 * dn)));
            d.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sel[0] = cc; nCarColor(cc); mark.run(); } });
        }
        android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(this); hs.setHorizontalScrollBarEnabled(false); hs.addView(row);
        LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(-2, -2); hp.topMargin = (int) (8 * dn); hp.gravity = Gravity.CENTER_HORIZONTAL; card.addView(hs, hp);
        mark.run();
        int cardW = (int) Math.min(getResources().getDisplayMetrics().widthPixels * 0.94f, 630 * dn);
        FrameLayout.LayoutParams low = new FrameLayout.LayoutParams(cardW, -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL); low.bottomMargin = (int) (8 * dn); layer.addView(card, low);
        View.OnClickListener revert = new View.OnClickListener() { public void onClick(View v) { nCarColor(old); popOut(g, layer); } };
        cancel.setOnClickListener(revert); layer.setOnClickListener(revert);
        ok.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sp.edit().putInt("car_color", sel[0]).apply(); popOut(g, layer); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }

    // rear wing picker: the change shows on the car at once
    void lobbyWing(final FrameLayout g, final float dn) {
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0x22000000); layer.setClickable(true);
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setPadding((int) (18 * dn), (int) (14 * dn), (int) (18 * dn), (int) (14 * dn));
        card.setBackground(lobbyPanel(dn, 0xF0181C25, 0xF0181C25, 12));
        card.addView(lobbyText("REAR WING", 16, Color.WHITE, true));
        final String[] names = {"Standard", "Carbon", "Body colour", "No wing"};
        LinearLayout row = new LinearLayout(this); final TextView[] opts = new TextView[4];
        final Runnable mark = new Runnable() { public void run() {
            int cur = sp.getInt("car_wing", 0);
            for (int i = 0; i < 4; i++) { GradientDrawable d = lobbyPanel(dn, cur == i ? 0xFF2456C8 : 0xFF2A303C, cur == i ? 0xFF2456C8 : 0xFF2A303C, 8); opts[i].setBackground(d); }
        } };
        for (int i = 0; i < 4; i++) {
            final int idx = i; TextView t = lobbyText(names[i], 12, Color.WHITE, true); t.setGravity(Gravity.CENTER); opts[i] = t;
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams((int) (92 * dn), (int) (36 * dn)); if (i > 0) lp.leftMargin = (int) (8 * dn); row.addView(t, lp);
            t.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sp.edit().putInt("car_wing", idx).apply(); nWing(idx); mark.run(); } });
        }
        mark.run();
        LinearLayout.LayoutParams rl = new LinearLayout.LayoutParams(-2, -2); rl.topMargin = (int) (10 * dn); card.addView(row, rl);
        FrameLayout.LayoutParams low = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL); low.bottomMargin = (int) (8 * dn); layer.addView(card, low);
        card.setClickable(true);
        layer.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }

    // yellow PLAY button (triangle + text)

    void showGarage(final FrameLayout outer) {
        final android.util.DisplayMetrics dmx = getResources().getDisplayMetrics();
        final float pxW = Math.max(dmx.widthPixels, dmx.heightPixels), pxH = Math.min(dmx.widthPixels, dmx.heightPixels);
        // lobby scale: designed for 800 x 360 dp; every size (buttons, icons, text, gaps) follows the real screen
        lobbyScale = Math.max(0.7f, Math.min(1.6f, Math.min(pxW / dmx.density / 800f, pxH / dmx.density / 360f)));
        final float dn = dmx.density * lobbyScale;                                 // 1 "design dp" in pixels
        if (hudRoot != null) hudRoot.setVisibility(View.GONE);      // no driving controls in the lobby
        final FrameLayout g = new FrameLayout(this); g.setClickable(true); g.setBackgroundColor(0); garageView = g;   // plain 2D lobby: the game world is not loaded here
        final FrameLayout ui = new FrameLayout(this); ui.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]); lobbyUi = ui;
        android.widget.ImageView lbg = new android.widget.ImageView(this); lbg.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); lbg.setImageResource(R.drawable.lobby_bg);   // showroom picture: car on the turntable
        g.addView(lbg, new FrameLayout.LayoutParams(-1, -1));   // same picture covers the screen until the 3D view is ready, then fades out
        // 3D car behind the lobby: swipe to turn it. Starts loading now; the picture fades out when ready
        loadH.postDelayed(new Runnable() { public void run() {   // the 3D view starts AFTER the lobby picture + buttons are on screen: a slow / stuck 3D start can no longer leave a black screen
            if (gl == null && garageView == g) { try { makeGl(); outer.addView(gl, 0, new FrameLayout.LayoutParams(-1, -1)); applyAll(); } catch (Throwable t) { android.util.Log.e("HD_GL", "3D view failed", t); } }
        } }, 700);
        try { android.graphics.BitmapFactory.Options bo = new android.graphics.BitmapFactory.Options(); bo.inSampleSize = 2;
            android.graphics.Bitmap bm = android.graphics.BitmapFactory.decodeResource(getResources(), R.drawable.lobby_bg, bo);
            if (bm != null) { ByteBuffer bb = ByteBuffer.allocateDirect(bm.getWidth() * bm.getHeight() * 4); bm.copyPixelsToBuffer(bb); bb.rewind(); nLobbyBg(bm.getWidth(), bm.getHeight(), bb); bm.recycle(); } } catch (Throwable t) { }
        nLobby(1); nCarColor(sp.getInt("car_color", 0xE8E9EC)); nWing(sp.getInt("car_wing", 0));
        final android.widget.ImageView lbgF = lbg;
        loadH.post(new Runnable() { public void run() {
            if (gameStarted || garageView != g) return;
            int p = nLoadProgress();
            if (p >= 26) { lobbyReady = true; g.setBackgroundColor(0); lbgF.animate().alpha(0f).setDuration(500).start(); return; }
            if (p >= 0) loadH.postDelayed(this, 250);
        } });
        g.setOnTouchListener(new View.OnTouchListener() {
            float lx, ly;
            public boolean onTouch(View v, MotionEvent e) {
                if (!lobbyReady) return true;
                switch (e.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN: lx = e.getX(); ly = e.getY(); return true;
                    case MotionEvent.ACTION_MOVE: nCamDrag(e.getX() - lx, e.getY() - ly); lx = e.getX(); ly = e.getY(); return true;
                    case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL: nCamRelease(); return true;
                }
                return true;
            }
        });
        g.addView(new LobbyFx(this, dmx.density * lobbyScale), new FrameLayout.LayoutParams(-1, -1));   // dust + light streaks over the showroom
        g.addView(ui, new FrameLayout.LayoutParams(-1, -1));
        final int M = (int) (16 * dn), TOP = (int) (12 * dn), COL = (int) (148 * dn), PLAYW = (int) (168 * dn);   // one grid for the whole lobby
        // ================= TOP-LEFT: profile =================
        LinearLayout prof = new LinearLayout(this); prof.setOrientation(LinearLayout.HORIZONTAL); prof.setGravity(Gravity.CENTER_VERTICAL);
        prof.setPadding((int) (6 * dn), 0, (int) (16 * dn), 0); prof.setBackground(lobbyPanel(dn, 0xE62B2E36, 0xCC1E2027, 12)); prof.setMinimumWidth(COL);
        FrameLayout av = new FrameLayout(this); GradientDrawable avb = new GradientDrawable(); avb.setShape(GradientDrawable.OVAL); avb.setColor(0xFF6B7080); av.setBackground(avb);
        ensureAvatarLoaded(); chipAvIcon = new LobbyIcon(this, 5); av.addView(chipAvIcon, new FrameLayout.LayoutParams(-1, -1)); chipAv = circleImg(myAvatarBmp); av.addView(chipAv, new FrameLayout.LayoutParams(-1, -1)); refreshAvatars(); prof.addView(av, new LinearLayout.LayoutParams((int) (38 * dn), (int) (38 * dn)));
        LinearLayout pt = new LinearLayout(this); pt.setOrientation(LinearLayout.VERTICAL); pt.setPadding((int) (14 * dn), 0, 0, 0);
        chipName = lobbyText(sp.getString("player_name", "Player"), 16, Color.WHITE, true); pt.addView(chipName);
        final int lvl = sp.getInt("player_lvl", 1), xp = sp.getInt("player_xp", 0);
        LinearLayout lr = new LinearLayout(this); lr.setOrientation(LinearLayout.HORIZONTAL); lr.setGravity(Gravity.CENTER_VERTICAL);
        lr.addView(lobbyText("Lv. " + lvl, 11, 0xFFD6D8DE, false));
        final float[] xpAnim = {0f}; final View bar = new View(this) { final Paint bp = new Paint(Paint.ANTI_ALIAS_FLAG);
            @Override protected void onDraw(Canvas c) { float w = getWidth(), h = getHeight(); bp.setColor(0x99000000); c.drawRoundRect(new RectF(0, 0, w, h), h / 2, h / 2, bp);
                bp.setColor(0xFF47C2FF); c.drawRoundRect(new RectF(0, 0, Math.max(h, w * xpAnim[0]), h), h / 2, h / 2, bp); } };
        LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams((int) (92 * dn), (int) (4 * dn)); blp.leftMargin = (int) (8 * dn); lr.addView(bar, blp);
        pt.addView(lr); prof.addView(pt); animateBar(bar, xpAnim, Math.min(1f, xp / 100f), 700);
        prof.setClickable(true); prof.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyProfile(g, dn); } });
        FrameLayout.LayoutParams plp0 = new FrameLayout.LayoutParams(-2, (int) (48 * dn), Gravity.TOP | Gravity.START); plp0.setMargins(M, TOP, 0, 0); ui.addView(prof, plp0);
        // ================= TOP-RIGHT: coins + gems + settings =================
        LinearLayout cur = new LinearLayout(this); cur.setOrientation(LinearLayout.HORIZONTAL);
        for (int k = 0; k < 2; k++) {
            LinearLayout cap = new LinearLayout(this); cap.setOrientation(LinearLayout.HORIZONTAL); cap.setGravity(Gravity.CENTER_VERTICAL);
            cap.setBackground(lobbyChip(dn)); cap.setPadding((int) (9 * dn), 0, (int) (2 * dn), 0);
            cap.addView(lobbyIcon(k == 0 ? R.drawable.ic_lobby_coin : R.drawable.ic_lobby_gem), new LinearLayout.LayoutParams((int) (17 * dn), (int) (17 * dn)));
            TextView val = lobbyText(String.valueOf(sp.getInt(k == 0 ? "coins" : "gems", 0)), 12f, 0xFFF2F5FA, true); val.setMinWidth((int) (38 * dn)); val.setPadding((int) (8 * dn), 0, (int) (4 * dn), 0); cap.addView(val);
            FrameLayout plus = new FrameLayout(this); plus.addView(lobbyIcon(R.drawable.ic_lobby_plus), new FrameLayout.LayoutParams((int) (14 * dn), (int) (14 * dn), Gravity.CENTER));
            cap.addView(plus, new LinearLayout.LayoutParams((int) (28 * dn), (int) (34 * dn)));
            final String nm = k == 0 ? "Coins" : "Gems";
            plus.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyInfo(g, nm, new String[]{"Earn " + nm.toLowerCase() + " by driving and drifting.", "The shop is coming in a later update."}); } });
            LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(-2, (int) (34 * dn)); if (k > 0) clp.leftMargin = (int) (6 * dn); cur.addView(cap, clp);
        }
        FrameLayout gear = new FrameLayout(this); gear.setBackground(lobbyChip(dn));
        gear.addView(lobbyIcon(R.drawable.ic_lobby_gear), new FrameLayout.LayoutParams((int) (18 * dn), (int) (18 * dn), Gravity.CENTER));
        LinearLayout.LayoutParams glp = new LinearLayout.LayoutParams((int) (34 * dn), (int) (34 * dn)); glp.leftMargin = (int) (6 * dn); cur.addView(gear, glp);
        gear.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { openSettings(); } });
        FrameLayout.LayoutParams curl = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.END); curl.setMargins(0, TOP, M, 0); ui.addView(cur, curl);
        // ================= LEFT MENU (same left edge and width as profile and banner) =================
        final String[] names = {"Stats", "Shop"}; final int[] icons = {R.drawable.ic_lobby_stats, R.drawable.ic_lobby_shop};
        LinearLayout menu = new LinearLayout(this); menu.setOrientation(LinearLayout.VERTICAL);
        for (int i = 0; i < names.length; i++) {
            LinearLayout b = new LinearLayout(this); b.setOrientation(LinearLayout.HORIZONTAL); b.setGravity(Gravity.CENTER_VERTICAL); b.setPadding((int) (12 * dn), 0, (int) (8 * dn), 0);
            GradientDrawable bg = lobbyPanel(dn, 0xD9181C25, 0xB3181C25, 8); bg.setStroke(Math.max(1, (int) dn), 0x26FFFFFF);
            b.setBackground(new android.graphics.drawable.RippleDrawable(android.content.res.ColorStateList.valueOf(0x446FD0FF), bg, null));
            android.widget.ImageView ic = new android.widget.ImageView(this); ic.setImageResource(icons[i]);
            b.addView(ic, new LinearLayout.LayoutParams((int) (18 * dn), (int) (18 * dn)));
            TextView t = lobbyText(names[i], 12f, 0xFFF2F5FA, true); t.setSingleLine(true); t.setPadding((int) (10 * dn), 0, 0, 0); b.addView(t);
            final int idx = i;
            b.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                if (idx == 0) lobbyInfo(g, "Stats", new String[]{"Best drift score: " + sp.getInt("best_drift", 0), "Distance driven: " + sp.getInt("dist_km", 0) + " km"});
                else lobbyInfo(g, "Shop", new String[]{"Paint, wheels and upgrades are coming soon."});
            } });
            LinearLayout.LayoutParams blp2 = new LinearLayout.LayoutParams(COL, (int) (36 * dn)); if (i > 0) blp2.topMargin = (int) (6 * dn); menu.addView(b, blp2);
        }
        FrameLayout.LayoutParams mlp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.START); mlp.setMargins(M, (int) (76 * dn), 0, 0); ui.addView(menu, mlp);
        // ================= BOTTOM-LEFT: banner (picture) =================
        FrameLayout ban = new FrameLayout(this); ban.setBackground(lobbyPanel(dn, 0xFFEFF3F8, 0xFFEFF3F8, 10)); ban.setPadding((int) (2 * dn), (int) (2 * dn), (int) (2 * dn), (int) (2 * dn));
        android.widget.ImageView im = new android.widget.ImageView(this); im.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); im.setImageResource(R.drawable.lobby_banner);
        final float bro = 8 * dn;
        if (android.os.Build.VERSION.SDK_INT >= 21) { im.setClipToOutline(true); im.setOutlineProvider(new android.view.ViewOutlineProvider() { public void getOutline(View v, android.graphics.Outline o) { o.setRoundRect(0, 0, v.getWidth(), v.getHeight(), bro); } }); }
        ban.addView(im, new FrameLayout.LayoutParams(-1, -1));
        ban.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyMaps(g, dn); } });
        FrameLayout.LayoutParams banl = new FrameLayout.LayoutParams(COL, (int) (64 * dn), Gravity.BOTTOM | Gravity.START); banl.setMargins(M, 0, 0, TOP); ui.addView(ban, banl);
        // ================= BOTTOM, next to the banner: wing / paint / car =================
        LinearLayout tune = new LinearLayout(this);
        final String[] tn = {"Wing", "Colour", "Car"}; final int[] ti = {R.drawable.ic_lobby_wing, R.drawable.ic_lobby_paint, R.drawable.ic_lobby_car};
        for (int i = 0; i < 3; i++) {
            final int idx = i; LinearLayout b = new LinearLayout(this); b.setOrientation(LinearLayout.VERTICAL); b.setGravity(Gravity.CENTER); b.setBackground(lobbyChip(dn));
            b.addView(lobbyIcon(ti[i]), new LinearLayout.LayoutParams((int) (22 * dn), (int) (22 * dn)));
            TextView t = lobbyText(tn[i], 11, 0xFFF2F5FA, true); t.setGravity(Gravity.CENTER); b.addView(t);
            b.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                if (idx == 0) lobbyWing(g, dn);
                else if (idx == 1) lobbyPaint(g, dn);
                else lobbyCar(g, dn);
            } });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams((int) (64 * dn), (int) (50 * dn)); if (i > 0) lp.leftMargin = (int) (6 * dn); tune.addView(b, lp);
        }
        FrameLayout.LayoutParams tul = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.START); tul.setMargins(M + COL + (int) (10 * dn), 0, 0, TOP + (int) (7 * dn)); ui.addView(tune, tul);
        // ================= BOTTOM-RIGHT, above the map: play with friends (no online mode yet) =================
        TextView fr = lobbyText("Play with Friends", 12f, 0xFFF2F5FA, true); fr.setGravity(Gravity.CENTER_VERTICAL); fr.setSingleLine(true); fr.setBackground(lobbyChip(dn));
        fr.setPadding((int) (12 * dn), 0, (int) (8 * dn), 0); fr.setCompoundDrawablePadding((int) (8 * dn));
        android.graphics.drawable.Drawable fri = getResources().getDrawable(R.drawable.ic_lobby_friends, getTheme()), frc = getResources().getDrawable(R.drawable.ic_lobby_chevron, getTheme());
        fri.setBounds(0, 0, (int) (17 * dn), (int) (17 * dn)); frc.setBounds(0, 0, (int) (14 * dn), (int) (14 * dn)); fr.setCompoundDrawables(fri, null, frc, null);
        FrameLayout.LayoutParams frl = new FrameLayout.LayoutParams(PLAYW, (int) (34 * dn), Gravity.BOTTOM | Gravity.END); frl.setMargins(0, 0, M, TOP + (int) (94 * dn)); ui.addView(fr, frl);
        fr.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyRoom(g, dn); } });
        // ================= BOTTOM-RIGHT: selected map + PLAY =================
        mapChip = lobbyText(mapChipText(), 12f, 0xFFF2F5FA, true); mapChip.setGravity(Gravity.CENTER_VERTICAL); mapChip.setSingleLine(true); mapChip.setBackground(lobbyChip(dn));
        mapChip.setPadding((int) (12 * dn), 0, (int) (8 * dn), 0); mapChip.setCompoundDrawablePadding((int) (8 * dn));
        android.graphics.drawable.Drawable pin = getResources().getDrawable(R.drawable.ic_lobby_pin, getTheme()), chev = getResources().getDrawable(R.drawable.ic_lobby_chevron, getTheme());
        pin.setBounds(0, 0, (int) (17 * dn), (int) (17 * dn)); chev.setBounds(0, 0, (int) (14 * dn), (int) (14 * dn)); mapChip.setCompoundDrawables(pin, null, chev, null);
        FrameLayout.LayoutParams chl = new FrameLayout.LayoutParams(PLAYW, (int) (34 * dn), Gravity.BOTTOM | Gravity.END); chl.setMargins(0, 0, M, TOP + (int) (54 * dn)); ui.addView(mapChip, chl);
        mapChip.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyMaps(g, dn); } });
        final PlayBtn play = new PlayBtn(this, dn);
        FrameLayout.LayoutParams plp = new FrameLayout.LayoutParams(PLAYW, (int) (46 * dn), Gravity.BOTTOM | Gravity.END); plp.setMargins(0, 0, M, TOP); ui.addView(play, plp);
        play.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            play.setClickable(false);
            if (lan != null && lan.players().size() < 2) goOffline();
            watching = true;   // solo start: no more invitations
            startGame(outer);       // loading screen appears on top of the lobby; the world is built now, then the lobby is removed and you can drive
        } });
        final TextView dbg = new TextView(this); dbg.setTextColor(0xFFFFFF00); dbg.setTextSize(10); dbg.setBackgroundColor(0x99000000); dbg.setPadding(8, 2, 8, 2);
        ui.addView(dbg, new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.START));
        loadH.post(new Runnable() { public void run() {
            if (garageView != g) return; LanPlay q = lan;
            dbg.setText(q == null ? "LAN: off" : "LAN tx " + q.dbgTx + " err " + q.dbgTxErr + " rx " + q.dbgRx + " from " + q.dbgFrom + " near " + q.nearby().size() + " hints " + q.hints + "\nerr: " + q.dbgErr);
            loadH.postDelayed(this, 1000);
        } });
        g.setAlpha(0f); outer.addView(g, new FrameLayout.LayoutParams(-1, -1)); g.animate().alpha(1f).setDuration(350).withEndAction(new Runnable() { public void run() { bootDone = true; } }).start();
        watchLobby();
    }
}
